/* SPDX-License-Identifier: MIT */
/*
 * RBAMDFramebufferHDMI.cpp - Stage 7A: DCN 3.1.2 External HDMI-A (Pipe 1)
 * video signal engine (DPG1 hardware test pattern & HUBP1/MPCC1 live mirror).
 *
 * Implements Linux v6.6 DCN 3.1.2 HDMI bring-up on Rembrandt's HDMI_TYPE_A
 * port (VFCT DisplayObjectInfo path 1: UNIPHY_B / PHY1 / DIG1 / OTG1 / OPP1 /
 * VPG1 / DOMAIN1 / HPD1 / DDC2):
 *   1. Ungate DOMAIN1 via DMUB_CMD__VBIOS_DOMAIN_CONTROL (inst=1, gate=0)
 *   2. Program pixel clock via DMUB_CMD__VBIOS_SET_PIXEL_CLOCK (COMBOPHY_PLL1)
 *   3. Program OTG1 timing (rb_otgprog.h) + global sync + OPP1 + VTG1 + ODM1
 *   4. Configure DIG1 FE/BE/HDMI engine + DMUB DIGX_ENCODER_CONTROL + AVI InfoFrame
 *   5. Optionally write HDMI 2.0 SCDC (I2C 0x54 reg 0x20 = 0x03) for >=340 MHz
 *   6. Feed pixels via DPG1 hardware color bars (test mode) OR HUBP1+MPCC1 mirror
 *   7. Enable UNIPHY_B transmitter via DMUB_CMD__VBIOS_DIG1_TRANSMITTER_CONTROL
 *
 * Safety invariants:
 *   - Strictly opt-in via `-rbgpufbhdmi` AND explicit runtime `RBFBExtHdmiMode`.
 *   - NEVER touches Pipe 0 (OTG0, HUBP0, PHY0, DIG0, DOMAIN0, PANEL_DIGON).
 *   - Every MMIO range is bounds-checked against `blMap->getLength()`.
 *   - Bounded waits only; never runs on the VBL hot path.
 */
#include "RBAMDFramebuffer.hpp"
#include "rb_hdmi.h"
#include "rb_hpd.h"
#include <IOKit/IOLib.h>
#include <IOKit/pci/IOPCIDevice.h>

static uint32_t hdmiPciPropU32(IOPCIDevice *pci, const char *key, uint32_t dflt)
{
    if (!pci || !key) { return dflt; }
    OSNumber *n = OSDynamicCast(OSNumber, pci->getProperty(key));
    return n ? n->unsigned32BitValue() : dflt;
}

static inline void hdmiWriteRmw(volatile uint32_t *regs, uint32_t dw,
                                uint32_t mask, uint32_t val)
{
    uint32_t cur = regs[dw];
    regs[dw] = (cur & ~mask) | (val & mask);
}

/* Bounded VBIOSSMC mailbox send (MP1_SMN_C2PMSG_67/83/91 inside 512 KB BAR5). */
static uint32_t hdmiVbiosSmcSend(volatile uint32_t *regs, uint64_t mapLen,
                                 uint32_t msg, uint32_t param)
{
    if (!regs || ((uint64_t)(RB_DW_VBIOSSMC_RESP + 1u) * 4ull) > mapLen) {
        return 0u;
    }
    for (unsigned t = 0; t < 1000u && regs[RB_DW_VBIOSSMC_RESP] == 0u; t++) {
        IODelay(10);
    }
    regs[RB_DW_VBIOSSMC_RESP] = 0u;
    regs[RB_DW_VBIOSSMC_ARG]  = param;
    regs[RB_DW_VBIOSSMC_MSG]  = msg;
    uint32_t r = 0u;
    for (unsigned t = 0; t < 10000u && (r = regs[RB_DW_VBIOSSMC_RESP]) == 0u; t++) {
        IODelay(10);
    }
    return r;
}

void RBAMDFramebuffer::hdmiReset(void)
{
    hdmiArmed       = false;
    hdmiActive      = false;
    hdmiMirrorOn    = false;
    hdmiRunMode     = RB_HDMI_RUN_OFF;
    hdmiRefuse      = RB_HDMI_OK;
    hdmiStep        = 0;
    hdmiOtgBefore      = 0;
    hdmiOtgAfter       = 0;
    hdmiOtg100ms       = 0;
    hdmiDomPg          = 0;
    hdmiOtgPclkCtl     = 0;
    hdmiPllResync      = 0;
    hdmiPhySymClk      = 0;
    hdmiDioLink        = 0;
    hdmiDigFeCtl       = 0;
    hdmiDigBeCtl       = 0;
    hdmiDigBeAfterDmub = 0;
    hdmiDigBeEn        = 0;
    hdmiOtgHTot        = 0;
    hdmiOtgVTot        = 0;
    hdmiScdcOk         = 0;
    hdmiActiveW     = 0;
    hdmiActiveH     = 0;
    hdmiActiveHz    = 0;
    hdmiPixKhz      = 0;
    for (unsigned i = 0; i < 16u; i++) { hdmiMirrorDiag[i] = 0; hdmiPipe0Diag[i] = 0; }
    hdmiCalls       = 0;
    hdmiMirrorFlips = 0;
}

uint32_t RBAMDFramebuffer::hdmiDmubSend(const uint8_t *cmd)
{
    const uint32_t rc = dmubPush(cmd);
    if (rc != 0u) {
        return rc;
    }
    /* PLL / PHY VBIOS commands can take several milliseconds on DMCUB;
     * dmubPush waited 1 ms, extend up to 25 ms so RPTR catches up cleanly. */
    const uint32_t want = dmubSendWptr;
    for (unsigned spin = 0; spin < 2500u; spin++) {
        if (blRegs[RB_HDMI_SEG2_BASE + RB_DMUB_DW_INBOX1_RPTR] == want) {
            return 0u;
        }
        IODelay(10);
    }
    return 99u;
}

void RBAMDFramebuffer::hdmiWriteAviInfoframe(volatile uint32_t *regs, uint8_t vic)
{
    uint32_t avi[9];
    if (rb_hdmi_build_avi_infoframe(vic, avi) != RB_HDMI_OK) { return; }

    /* Matching enc3_stream_encoder_update_hdmi_info_packets + vpg3_update_generic_info_packet. */
    hdmiWriteRmw(regs, RB_HDMI_SEG2_BASE + RB_DW_DIG1_HDMI_DB_CONTROL,
                 RB_HDMI_DB_DISABLE_BIT, RB_HDMI_DB_DISABLE_BIT);
    hdmiWriteRmw(regs, RB_HDMI_SEG2_BASE + RB_DW_DIG1_AFMT_CNTL,
                 RB_AFMT_AUDIO_CLK_EN_BIT, RB_AFMT_AUDIO_CLK_EN_BIT);

    /* Power on VPG1 GSP SRAM (dcn30_vpg.c:vpg3_poweron) before writing packet bytes. */
    hdmiWriteRmw(regs, RB_HDMI_SEG2_BASE + RB_DW_VPG1_MEM_PWR,
                 RB_VPG_MEM_PWR_LS_DIS_BIT | RB_VPG_MEM_PWR_LS_FORCE_BIT,
                 RB_VPG_MEM_PWR_LS_DIS_BIT);

    /* Clear any stale GSP conflict (bit 4: VPG_GENERIC_CONFLICT_CLR) and select slot 0. */
    regs[RB_HDMI_SEG2_BASE + RB_DW_VPG1_GENERIC_STATUS] = RB_VPG_STATUS_CONFLICT_CLR_BIT;
    regs[RB_HDMI_SEG2_BASE + RB_DW_VPG1_ACCESS_CTRL] = 0u;
    for (uint32_t i = 0; i < 9u; i++) {
        regs[RB_HDMI_SEG2_BASE + RB_DW_VPG1_PACKET_DATA] = avi[i];
    }
    /* Trigger immediate update of Generic Packet 0 and transmit every frame at line 2. */
    regs[RB_HDMI_SEG2_BASE + RB_DW_VPG1_IMMED_UPDATE_CTRL] = 1u;
    hdmiWriteRmw(regs, RB_HDMI_SEG2_BASE + RB_DW_DIG1_HDMI_GENERIC_CNTL0,
                 RB_HDMI_GEN0_SEND_BIT | RB_HDMI_GEN0_CONT_BIT,
                 RB_HDMI_GEN0_SEND_BIT | RB_HDMI_GEN0_CONT_BIT);
    hdmiWriteRmw(regs, RB_HDMI_SEG2_BASE + RB_DW_DIG1_HDMI_GENERIC_CNTL1,
                 0x0000FFFFu, 2u);
}

uint32_t RBAMDFramebuffer::hdmiDisable(void)
{
    hdmiCalls++;
    hdmiStep = 100;
    if (!blRegs || !blMap) {
        hdmiActive = false;
        hdmiRunMode = RB_HDMI_RUN_OFF;
        return hdmiRefuse = RB_HDMI_E_NO_REGS;
    }
    const uint32_t hdmiPhy    = hdmiPciPropU32(pci, "RBGPUHdmiPhy",    RB_HDMI_DEFAULT_PHY);
    const uint32_t hdmiHpdSel = hdmiPciPropU32(pci, "RBGPUHdmiHpdSel", RB_HDMI_DEFAULT_HPD_SEL);
    const uint32_t beStride   = (hdmiPhy >= 1u && hdmiPhy <= 4u) ? ((hdmiPhy - 1u) * 0x100u) : 0u;
    const uint32_t seg2Max    = RB_HDMI_SEG2_BASE + RB_DW_DIG1_TMDS_CNTL + beStride;
    if (((uint64_t)(seg2Max + 1u) * 4ull) > (uint64_t)blMap->getLength()) {
        return hdmiRefuse = RB_HDMI_E_NO_REGS;
    }

    /* 1. Disable DPG1 test pattern, stop AVI/GC packets, blank HUBP1 & detach MPCC1. */
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_DPG1_CONTROL] = 0u;
    hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_DIG1_HDMI_GENERIC_CNTL0,
                 RB_HDMI_GEN0_SEND_BIT | RB_HDMI_GEN0_CONT_BIT, 0u);
    hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_DIG1_HDMI_VBI_PKT_CNTL,
                 RB_HDMI_VBI_NULL_SEND_BIT | RB_HDMI_VBI_GC_SEND_BIT | RB_HDMI_VBI_GC_CONT_BIT, 0u);
    if (hdmiMirrorOn) {
        hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_HUBP1_DCHUBP_CNTL,
                     RB_HUBP_CNTL_BLANK_EN_BIT, RB_HUBP_CNTL_BLANK_EN_BIT);
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG1_MASTER_UPDATE_LOCK] = 0u;
        const uint32_t seg3Max = RB_HDMI_SEG3_BASE + RB_DW3_MPC_OUT1_MUX;
        if (((uint64_t)(seg3Max + 1u) * 4ull) <= (uint64_t)blMap->getLength()) {
            blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_TOP_SEL]         = 0xFu;
            blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_BOT_SEL]         = 0xFu;
            blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_OPP_ID]          = 0xFu;
            blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_UPDATE_LOCK_SEL] = 0xFu;
            blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPC_OUT1_MUX]          = 0xFu;
        }
        hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_DCHUBBUB_DET1_CTRL, 0x7u, 0u);
    }

    /* Ensure DMUB writes target live INBOX1 aperture (REGION4 when INBOX1_BASE is outside R3). */
    if (dmubInboxInR3 == 0u && dmubWin != (int)RB_DMUB_WINSEL_REGION4 &&
        dmubCand[RB_DMUB_WINSEL_REGION4].refuse == RB_DMUB_LOC_OK &&
        dmubCand[RB_DMUB_WINSEL_REGION4].mem != nullptr) {
        (void)dmubSelect(RB_DMUB_WINSEL_REGION4);
    }

    /* 2. Disable board HDMI PHY transmitter via DMUB (never touches PHY0). */
    uint8_t cmd[RB_DMUB_CMD_SIZE];
    if (dmubLocRefuse == RB_DMUB_LOC_OK && hdmiArmed && hdmiPhy >= 1u && hdmiPhy <= 4u) {
        if (rb_hdmi_build_transmitter(cmd, hdmiPhy,
                                      RB_ATOM_TX_ACTION_DISABLE,
                                      hdmiHpdSel, 0u) == RB_HDMI_OK) {
            (void)hdmiDmubSend(cmd);
        }
    }

    /* 3. Disable DIG[hdmiPhy] back-end & OTG1/VTG1. */
    hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_DIG1_BE_EN_CNTL + beStride,
                 RB_DIG_BE_EN_BIT | RB_DIG_BE_SYMCLK_ON_BIT, 0u);
    hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_OTG1_CONTROL,
                 RB_OTGPROG_M_MASTER_EN, 0u);
    hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_VTG1_CONTROL,
                 RB_OTGPROG_M_VTG_ENABLE, 0u);
    hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_OPP_PIPE1_CONTROL,
                 RB_OPP_PIPE_CLK_EN_BIT, 0u);

    /* 4. Zero pixel clock on OTG1/PLL[hdmiPhy] and re-gate DOMAIN1. */
    if (dmubLocRefuse == RB_DMUB_LOC_OK && hdmiArmed && hdmiPhy >= 1u && hdmiPhy <= 4u) {
        const uint32_t pllId = (RB_ATOM_COMBOPHY_PLL1 - 1u) + hdmiPhy;
        if (rb_hdmi_build_set_pixel_clock(cmd, RB_ATOM_CRTC2, pllId,
                                          RB_ATOM_ENC_OBJ_INTERNAL_UNIPHY, 0u) == RB_HDMI_OK) {
            (void)hdmiDmubSend(cmd);
        }
        rb_dmub_build_domain_control(cmd, RB_HDMI_DEFAULT_PIPE, 1u);
        (void)hdmiDmubSend(cmd);
    }

    hdmiDigBeEn  = blRegs[RB_HDMI_SEG2_BASE + RB_DW_DIG1_BE_EN_CNTL + beStride];
    hdmiMirrorOn = false;
    hdmiActive   = false;
    hdmiRunMode  = RB_HDMI_RUN_OFF;
    hdmiActiveW  = 0;
    hdmiActiveH  = 0;
    hdmiActiveHz = 0;
    hdmiPixKhz   = 0;
    hdmiRefuse   = RB_HDMI_OK;
    return RB_HDMI_OK;
}

uint32_t RBAMDFramebuffer::hdmiEnable(uint32_t runMode)
{
    hdmiCalls++;
    hdmiStep           = 0;
    hdmiRefuse         = RB_HDMI_OK;
    hdmiOtgBefore      = 0;
    hdmiOtgAfter       = 0;
    hdmiOtg100ms       = 0;
    hdmiDomPg          = 0;
    hdmiOtgPclkCtl     = 0;
    hdmiPllResync      = 0;
    hdmiPhySymClk      = 0;
    hdmiDioLink        = 0;
    hdmiDigFeCtl       = 0;
    hdmiDigBeCtl       = 0;
    hdmiDigBeAfterDmub = 0;
    hdmiDigBeEn        = 0;
    hdmiOtgHTot        = 0;
    hdmiOtgVTot        = 0;
    hdmiScdcOk         = 0;

    if (runMode == RB_HDMI_RUN_OFF) {
        return hdmiDisable();
    }
    if (!hdmiArmed) {
        return hdmiRefuse = RB_HDMI_E_DISARMED;
    }
    if (!blRegs || !blMap) {
        return hdmiRefuse = RB_HDMI_E_NO_REGS;
    }
    /* Stage 7D: Resolve board's HDMI PHY / HPD / DDC dynamically from ATOMBIOS
     * properties published by RembrandtGPUPeer (fallback: IdeaPad path 1).
     * Panel PHY 0 is strictly refused by rb_hdmi_build_transmitter(). */
    const uint32_t hdmiPhy    = hdmiPciPropU32(pci, "RBGPUHdmiPhy",    RB_HDMI_DEFAULT_PHY);
    const uint32_t hdmiHpd    = hdmiPciPropU32(pci, "RBGPUHdmiHpd",    RB_HDMI_DEFAULT_HPD_INST);
    const uint32_t hdmiHpdSel = hdmiPciPropU32(pci, "RBGPUHdmiHpdSel", RB_HDMI_DEFAULT_HPD_SEL);
    const uint32_t hdmiDdc    = hdmiPciPropU32(pci, "RBGPUHdmiDdc",    RB_HDMI_DEFAULT_DDC_IDX);
    if (hdmiPhy == 0u || hdmiPhy > 4u || hdmiHpd == 0u || hdmiHpd > 5u) {
        return hdmiRefuse = RB_HDMI_E_PANEL;
    }

    const uint32_t beStride = (hdmiPhy - 1u) * 0x100u;
    const uint32_t seg2Max  = RB_HDMI_SEG2_BASE + RB_DW_DIG1_TMDS_CTL_BITS + beStride;
    if (((uint64_t)(seg2Max + 1u) * 4ull) > (uint64_t)blMap->getLength()) {
        return hdmiRefuse = RB_HDMI_E_NO_REGS;
    }
    /* Ensure DMUB writes target live INBOX1 aperture (REGION4 when INBOX1_BASE is outside R3). */
    if (dmubInboxInR3 == 0u && dmubWin != (int)RB_DMUB_WINSEL_REGION4 &&
        dmubCand[RB_DMUB_WINSEL_REGION4].refuse == RB_DMUB_LOC_OK &&
        dmubCand[RB_DMUB_WINSEL_REGION4].mem != nullptr) {
        (void)dmubSelect(RB_DMUB_WINSEL_REGION4);
    }
    if (dmubLocRefuse != RB_DMUB_LOC_OK || !dmubRing || dmubCap == 0u) {
        return hdmiRefuse = RB_HDMI_E_NO_DMUB;
    }

    /* Require live HDMI HPD sink before driving the wire. */
    hpdSample();
    if ((hpdSinkMask & (1u << hdmiHpd)) == 0u) {
        return hdmiRefuse = RB_HDMI_E_NO_HPD;
    }

    const bool mpccBgMode = (runMode == RB_HDMI_RUN_MPCC_BG);
    const bool mirrorMode = (runMode == RB_HDMI_RUN_MIRROR_1080 ||
                             runMode == RB_HDMI_RUN_MIRROR_4K30);
    if (mirrorMode || mpccBgMode) {
        const uint32_t seg3Max = RB_HDMI_SEG3_BASE + RB_DW3_MPC_OUT1_CSC_MODE;
        if (((uint64_t)(seg3Max + 1u) * 4ull) > (uint64_t)blMap->getLength()) {
            return hdmiRefuse = RB_HDMI_E_NO_SEG3;
        }
    }

    struct rb_hdmi_mode mode;
    switch (runMode) {
        case RB_HDMI_RUN_TEST_1080P:
        case RB_HDMI_RUN_MIRROR_1080:
        case RB_HDMI_RUN_MPCC_BG:
            rb_hdmi_mode_1080p60(&mode);
            break;
        case RB_HDMI_RUN_TEST_4K30:
        case RB_HDMI_RUN_MIRROR_4K30:
            rb_hdmi_mode_4k30(&mode);
            break;
        case RB_HDMI_RUN_TEST_4K60:
            rb_hdmi_mode_4k60(&mode);
            break;
        default:
            return hdmiRefuse = RB_HDMI_E_ARGS;
    }

    /* Build OTG1 timing plan + global sync BEFORE touching any register. */
    struct rb_otgprog_write ow[RB_OTGPROG_MAX_WRITES];
    uint32_t nw = 0;
    if (rb_otgprog_build(RB_HDMI_DEFAULT_PIPE, &mode.otg,
                         ow, RB_OTGPROG_MAX_WRITES, &nw) != RB_OTGPROG_OK) {
        return hdmiRefuse = RB_HDMI_E_OTG_PLAN;
    }
    struct rb_hdmi_global_sync gs;
    if (rb_hdmi_calc_global_sync(&mode.otg, &gs) != RB_HDMI_OK) {
        return hdmiRefuse = RB_HDMI_E_OTG_PLAN;
    }

    uint8_t cmd[RB_DMUB_CMD_SIZE];
    /* NOTE: NEVER read RDPCSTX1..4 (seg2 0x2a00..0x2d8e) from CPU on Rembrandt!
     * CPU reads in that range time out and wedge PHY B for DMUB (documented on
     * identical 1002:1681 silicon). Use only safe DCCG/DIO/DIG/OTG registers. */

    /* Step 1: Vote display/PHY clock floors via VBIOSSMC, power up DOMAIN1 via DMUB,
     * init TMDS_CTL0 and DIO PHY mux (never reading RDPCSTX1..4). */
    hdmiStep = 1;
    {
        const uint64_t barLen = (uint64_t)blMap->getLength();
        (void)hdmiVbiosSmcSend(blRegs, barLen, 0x16u, 0u);    /* DisallowZstatesEntry(0) */
        (void)hdmiVbiosSmcSend(blRegs, barLen, 0x12u, 0u);    /* SetDisplayIdleOptimizations(0) */
        (void)hdmiVbiosSmcSend(blRegs, barLen, 0x04u, 600u);  /* SetDispclkFreq(600 MHz) */
        (void)hdmiVbiosSmcSend(blRegs, barLen, 0x06u, 600u);  /* SetDppclkFreq(600 MHz) */
        (void)hdmiVbiosSmcSend(blRegs, barLen, 0x09u, 810u);  /* SetPhyclkVoltageByFreq(810 MHz) */
    }
    rb_dmub_build_domain_control(cmd, RB_HDMI_DEFAULT_PIPE, 0u);
    if (hdmiDmubSend(cmd) != 0u) {
        return hdmiRefuse = RB_HDMI_E_DMUB_FAIL;
    }
    IODelay(500);
    hdmiDomPg = blRegs[RB_HDMI_SEG2_BASE + RB_DW_DOMAIN1_PG_STATUS];

    /* enc31_hw_init + dcn31_link_encoder_set_dio_phy_mux(ENCODER_TYPE_DIG=0). */
    hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_DIG1_TMDS_CTL_BITS + beStride, 0x1u, 0x1u);
    hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_DIO_LINKA_CNTL + hdmiPhy, 0x3u, 0x0u);

    /* Step 2: Start OTG1 clock on DP_DTO1 FIRST so DMCUB SET_PIXEL_CLOCK sees a
     * running OTG1 clock and switches it cleanly onto PHYPLLB (verified Rembrandt quirk). */
    hdmiStep = 2;
    {
        const uint32_t otgClkDw = RB_HDMI_SEG2_BASE + RB_DW_OTG1_CLOCK_CONTROL;
        const uint32_t odmClkDw = RB_HDMI_SEG2_BASE + RB_DW_ODM1_INPUT_CLK_CNTL;
        const uint32_t rateDw   = RB_HDMI_SEG1_BASE + RB_DW1_OTG1_PIXEL_RATE_CNTL;
        const uint32_t before   = blRegs[otgClkDw];
        const uint32_t ratePre  = blRegs[rateDw];
        if (!((before & (1u << 8)) && (ratePre & 0x18u))) {
            if (before & 1u) {
                blRegs[otgClkDw] = before & ~1u;
                for (unsigned i = 0; i < 1000u && (blRegs[otgClkDw] & (1u << 8)); i++) {
                    IODelay(10);
                }
            }
            uint32_t hz = mode.pixclk_khz * 1000u;
            if (hz > RB_HDMI_DPREFCLK_HZ) { hz = RB_HDMI_DPREFCLK_HZ; }
            blRegs[RB_HDMI_SEG1_BASE + RB_DW1_DP_DTO1_PHASE]  = hz;
            blRegs[RB_HDMI_SEG1_BASE + RB_DW1_DP_DTO1_MODULO] = RB_HDMI_DPREFCLK_HZ;
            hdmiWriteRmw(blRegs, rateDw,
                         RB_OTG_PRATE_DTBCLK_EN_BIT | RB_OTG_PRATE_DP_DTO_EN_BIT |
                         RB_OTG_PRATE_DTO_SRC_MASK,
                         RB_OTG_PRATE_DP_DTO_EN_BIT);
            for (unsigned j = 0; j < 1000u && !(blRegs[rateDw] & RB_OTG_PRATE_DP_DTO_STAT_BIT); j++) {
                IODelay(10);
            }
            blRegs[odmClkDw] = blRegs[odmClkDw] | 0x3u;
            blRegs[otgClkDw] = blRegs[otgClkDw] | 0x3u;
            for (unsigned k = 0; k < 1000u && !(blRegs[otgClkDw] & (1u << 8)); k++) {
                IODelay(10);
            }
        }
    }

    /* Power-down reset COMBOPHY_PLL[hdmiPhy] (pixclk=0) as Linux cs_power_down does
     * before first HDMI enable, then program target pixel clock. */
    const uint32_t pllId = (RB_ATOM_COMBOPHY_PLL1 - 1u) + hdmiPhy; /* 20 + phy_id */
    if (rb_hdmi_build_set_pixel_clock(cmd, RB_ATOM_CRTC2, pllId,
                                      RB_ATOM_ENC_OBJ_INTERNAL_UNIPHY,
                                      0u) == RB_HDMI_OK) {
        (void)hdmiDmubSend(cmd);
        IODelay(2000);
    }
    if (rb_hdmi_build_set_pixel_clock(cmd, RB_ATOM_CRTC2, pllId,
                                      RB_ATOM_ENC_OBJ_INTERNAL_UNIPHY,
                                      mode.pixclk_khz) != RB_HDMI_OK ||
        hdmiDmubSend(cmd) != 0u) {
        return hdmiRefuse = RB_HDMI_E_DMUB_FAIL;
    }
    IODelay(2000);
    /* dce112_program_pixel_clk_resync(): 8bpc RGB -> deep_color=0, double_rate=0. */
    hdmiWriteRmw(blRegs, RB_HDMI_SEG1_BASE + RB_DW1_PHYPLLA_PIXCLK_RESYNC + hdmiPhy,
                 RB_PHYPLL_RESYNC_DEEPCOLOR_MASK | RB_PHYPLL_RESYNC_DBL_RATE_BIT, 0u);

    /* Step 3: Program OPP1, FMT1, ODM1, OTG1 global sync & timing, then enable OTG1. */
    hdmiStep = 3;
    hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_OPP_PIPE1_CONTROL,
                 RB_OPP_PIPE_CLK_EN_BIT, RB_OPP_PIPE_CLK_EN_BIT);
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_FMT1_BIT_DEPTH_CNTL] = 0u; /* clean 8bpc RGB */

    /* Clone live OTG0 global sync (VSTARTUP, VUPDATE, VREADY, VUPDATE_KEEPOUT) onto OTG1
     * so Pipe 1's prefetch window matches the cloned HUBPREQ0 DLG/VBLANK deadlines!
     * (Writing VUPDATE=1 / VREADY=2 pixels leaves only ~20 ns before VREADY -> underflow!) */
    const uint32_t vFp    = rb_otgprog_v_front_porch(&mode.otg);
    const uint32_t vInit  = mode.otg.v_total - vFp;
    const uint32_t vBlkE  = vInit - mode.otg.v_addressable;
    uint32_t vStart       = blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG0_VSTARTUP_PARAM] & 0x3FFu;
    if (vStart == 0u || vStart > vBlkE) {
        vStart = (vBlkE > 8u) ? (vBlkE / 2u) : gs.vstartup_start;
    }
    const uint32_t vFp2   = (vStart > (vBlkE + 1u)) ? (vStart - vBlkE - 1u) : 0u;
    const uint32_t vUpd0  = blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG0_VUPDATE_PARAM];
    const uint32_t vRdy0  = blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG0_VREADY_PARAM];

    blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG1_MASTER_UPDATE_MODE] = 0u;
    hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_OTG1_GLOBAL_CONTROL2,
                 (0x7u << 25) | (1u << 10),
                 (RB_HDMI_DEFAULT_PIPE << 25)); /* OTG_MASTER_UPDATE_LOCK_SEL = 1 */
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG1_VSTARTUP_PARAM] = vStart & 0x3FFu;
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG1_VUPDATE_PARAM] =
        vUpd0 ? vUpd0 : ((gs.vupdate_offset & 0xFFFFu) | ((gs.vupdate_width & 0x3FFu) << 16));
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG1_VREADY_PARAM] = vRdy0 ? vRdy0 : 1000u;
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG1_VUPDATE_KEEPOUT] =
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG0_VUPDATE_KEEPOUT];

    for (uint32_t i = 0; i < nw; i++) {
        const uint32_t dw = RB_HDMI_SEG2_BASE + ow[i].dw;
        uint32_t mask = ow[i].mask;
        uint32_t val  = ow[i].value;
        /* optc1_program_timing: HDMI uses OTG_START_POINT_CNTL=0 and OUT_MUX=0 (DIO),
         * whereas rb_otgprog_build defaults START_POINT=1 for DP/eDP. */
        if (ow[i].dw == RB_DW_OTG1_CONTROL && (mask & RB_OTGPROG_M_START_POINT)) {
            mask |= RB_OTG_CNTL_OUT_MUX_MASK;
            val  &= ~(RB_OTGPROG_M_START_POINT | RB_OTG_CNTL_OUT_MUX_MASK);
        }
        /* Program VTG1_VCOUNT_INIT & VTG1_FP2 together with VTG1_ENABLE=1. */
        if (ow[i].dw == RB_DW_VTG1_CONTROL && (val & RB_OTGPROG_M_VTG_ENABLE)) {
            mask = 0xFFFFFFFFu;
            val  = RB_OTGPROG_M_VTG_ENABLE |
                   ((vInit & 0x7FFFu) << 16) |
                   (vFp2 & 0x7FFFu);
        }
        if (ow[i].whole) {
            blRegs[dw] = val;
        } else {
            hdmiWriteRmw(blRegs, dw, mask, val);
        }
    }

    /* Verify OTG1 raster is ticking monotonically (never claim active without witness). */
    hdmiOtgBefore = blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG1_FRAME_COUNT];
    for (unsigned spin = 0; spin < 60u; spin++) {
        IODelay(1000); /* up to 60 ms covers >= 1 frame at 30 Hz and >= 3 frames at 60 Hz */
        hdmiOtgAfter = blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG1_FRAME_COUNT];
        if (hdmiOtgAfter != hdmiOtgBefore) { break; }
    }
    if (hdmiOtgAfter == hdmiOtgBefore) {
        return hdmiRefuse = RB_HDMI_E_OTG_STILL;
    }

    /* Step 4: Configure DIG1 Front-End (source=OTG1), Back-End (DIGB -> HDMI),
     * HDMI engine, DMUB DIGX_ENCODER_CONTROL, and CEA-861 AVI InfoFrame. */
    hdmiStep = 4;
    hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_DIG1_FE_CNTL,
                 RB_DIG_FE_SRC_SEL_MASK | RB_DIG_FE_SYMCLK_ON_BIT |
                 RB_DIG_FE_TMDS_ENC_MASK | RB_DIG_FE_TMDS_FMT_MASK,
                 (RB_HDMI_DEFAULT_PIPE & RB_DIG_FE_SRC_SEL_MASK) | RB_DIG_FE_SYMCLK_ON_BIT);
    hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_DIG1_BE_CNTL + beStride,
                 RB_DIG_BE_FE_SEL_MASK | RB_DIG_BE_MODE_MASK | RB_DIG_BE_HPD_MASK,
                 ((1u << RB_HDMI_DEFAULT_DIG) << RB_DIG_BE_FE_SEL_SHIFT) |
                 (RB_ATOM_ENC_MODE_HDMI << RB_DIG_BE_MODE_SHIFT) |
                 (hdmiHpd << RB_DIG_BE_HPD_SHIFT));
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_DIG1_CLOCK_PATTERN] = 0x1Fu;

    if (rb_hdmi_build_digx_encoder(cmd, RB_HDMI_DEFAULT_DIG,
                                   RB_ATOM_ENC_CMD_STREAM_SETUP,
                                   mode.pixclk_khz) != RB_HDMI_OK ||
        hdmiDmubSend(cmd) != 0u) {
        return hdmiRefuse = RB_HDMI_E_DMUB_FAIL;
    }

    /* Pulse DIG_START to reset DIG1 FIFO cleanly (dcn30_dio_stream_encoder.c:609). */
    hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_DIG1_FE_CNTL, RB_DIG_FE_START_BIT, RB_DIG_FE_START_BIT);
    IODelay(2);
    hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_DIG1_FE_CNTL, RB_DIG_FE_START_BIT, 0u);
    IODelay(2);

    blRegs[RB_HDMI_SEG2_BASE + RB_DW_DIG1_HDMI_CONTROL] = rb_hdmi_control_word(mode.pixclk_khz);
    /* Enable General Control + Null packets every frame (dcn30_dio_stream_encoder.c:689)
     * so HDMI sinks clear AVMUTE cleanly immediately upon signal lock. */
    hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_DIG1_HDMI_VBI_PKT_CNTL,
                 RB_HDMI_VBI_NULL_SEND_BIT | RB_HDMI_VBI_GC_SEND_BIT | RB_HDMI_VBI_GC_CONT_BIT,
                 RB_HDMI_VBI_NULL_SEND_BIT | RB_HDMI_VBI_GC_SEND_BIT | RB_HDMI_VBI_GC_CONT_BIT);
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_DIG1_HDMI_GC] = 0u; /* AVMUTE = 0 */
    hdmiWriteAviInfoframe(blRegs, mode.vic);

    /* Step 5: HDMI 2.0 SCDC scrambling enable over board DDC (I2C 0x54:0x20 = 0x03) if >= 340 MHz. */
    hdmiStep = 5;
    if (mode.scdc_required) {
        const uint8_t scdcVal = RB_HDMI_SCDC_SCRAMBLE_EN | RB_HDMI_SCDC_CLOCK_RATIO_40;
        hdmiScdcOk = ddcWriteByte(hdmiDdc, RB_HDMI_SCDC_I2C_ADDR_7BIT,
                                  RB_HDMI_SCDC_TMDS_CONFIG, scdcVal) ? 1u : 0u;
    }

    /* Step 6: Feed pixel stream (Mode 1/3/4: DPG1 color bars; Mode 2/5: HUBP1+MPCC1 mirror;
     * Mode 6: MPCC1 solid red BG diagnostic through MPC->OPPBUF1->FMT1->ODM1->OTG1). */
    hdmiStep = 6;
    if (!mirrorMode && !mpccBgMode) {
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_DPG1_DIMENSIONS] =
            rb_hdmi_dpg_dimensions_word(mode.otg.h_addressable, mode.otg.v_addressable);
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_DPG1_COLOUR_R_CR] = 0xFF000000u;
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_DPG1_COLOUR_G_Y]  = 0xFF000000u;
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_DPG1_COLOUR_B_CB] = 0xFF000000u;
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_DPG1_CONTROL]     = rb_hdmi_dpg_control_word(1);
    } else if (mpccBgMode) {
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_DPG1_CONTROL] = 0u;
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG1_MASTER_UPDATE_LOCK] = 1u;
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_MEM_PWR_CTRL]    = 0u;
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_TOP_SEL]         = 0xFu;
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_BOT_SEL]         = 0xFu;
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_OPP_ID]          = RB_HDMI_DEFAULT_PIPE;
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_UPDATE_LOCK_SEL] = RB_HDMI_DEFAULT_PIPE;
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_CONTROL]         = 0xFFFF0400u; /* BYPASS = BG only */
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_BG_R]            = 0x00003FFFu; /* bright red */
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_BG_G]            = 0u;
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_BG_B]            = 0u;
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPC_OUT1_MUX]          = RB_HDMI_DEFAULT_PIPE;
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPC_OUT1_DENORM_CNTL]    =
            blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPC_OUT0_DENORM_CNTL];
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPC_OUT1_DENORM_CLAMP_G] =
            blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPC_OUT0_DENORM_CLAMP_G];
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPC_OUT1_DENORM_CLAMP_B] =
            blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPC_OUT0_DENORM_CLAMP_B];
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC_OGAM1_CONTROL]      =
            blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC_OGAM0_CONTROL];
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPC_OUT1_CSC_MODE]       = 0u;
        {
            uint32_t ob = blRegs[RB_HDMI_SEG2_BASE + RB_DW_OPPBUF0_CONTROL];
            ob = (ob & ~0x00073FFFu) | (mode.otg.h_addressable & 0x3FFFu);
            if (((ob >> 24) & 0xFu) == 0u) { ob |= (1u << 24); }
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_OPPBUF1_CONTROL]  = ob;
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_OPPBUF1_CONTROL1] =
                blRegs[RB_HDMI_SEG2_BASE + RB_DW_OPPBUF0_CONTROL1];
            for (uint32_t dw = RB_DW_FMT0_CLAMP_R; dw <= RB_DW_FMT0_CLAMP_CNTL; dw++) {
                blRegs[RB_HDMI_SEG2_BASE + dw + RB_HDMI_FMT_STRIDE] = blRegs[RB_HDMI_SEG2_BASE + dw];
            }
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_FMT1_BIT_DEPTH_CNTL] = 0u;
        }
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG1_MASTER_UPDATE_LOCK] = 0u;
    } else {
        /* Disable DPG1 and clone live Pipe 0 (HUBP0 -> HUBP1, DPP0 -> DPP1, MPCC0 -> MPCC1,
         * CUR0 -> CUR1) so Pipe 1 fetches the same VRAM surface with valid VM aperture, L1 TLB,
         * RQ/DLG/TTU parameters, DET1 detile buffer, SRAM power, and VTG1 binding. */
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_DPG1_CONTROL] = 0u;

        /* Ensure DCHUBBUB_DET1_CTRL has detile buffer segments from DCN 3.1.2's
         * 18-segment (1152 KB) CRB pool (GOP leaves Pipe 1 at 0 -> underflow!).
         * If COMPBUF + DET0 already consume all 18 segments, trim COMPBUF first
         * (leaving DET0 untouched so eDP never glitches), wait for CURRENT, then
         * assign 3..6 segments (192..384 KB) to DET1. */
        if (((blRegs[RB_HDMI_SEG2_BASE + RB_DW_DCHUBBUB_DET1_CTRL] >> 8) & 0x7u) == 0u) {
            const uint32_t crbMax = 18u;
            uint32_t comp = blRegs[RB_HDMI_SEG2_BASE + RB_DW_DCHUBBUB_COMPBUF_CTRL] & 0x1Fu;
            const uint32_t d0 = blRegs[RB_HDMI_SEG2_BASE + RB_DW_DCHUBBUB_DET0_CTRL] & 0x7u;
            const uint32_t d2 = blRegs[RB_HDMI_SEG2_BASE + RB_DW_DCHUBBUB_DET0_CTRL + 2u] & 0x7u;
            const uint32_t d3 = blRegs[RB_HDMI_SEG2_BASE + RB_DW_DCHUBBUB_DET0_CTRL + 3u] & 0x7u;
            const uint32_t fixedUsed = d0 + d2 + d3;
            const uint32_t wantDet1 = 3u;
            if (comp + fixedUsed + wantDet1 > crbMax && comp > 1u) {
                const uint32_t need = (comp + fixedUsed + wantDet1) - crbMax;
                const uint32_t newComp = (comp > need + 1u) ? (comp - need) : 1u;
                hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_DCHUBBUB_COMPBUF_CTRL, 0x1Fu, newComp);
                for (unsigned w = 0; w < 200u; w++) {
                    if (((blRegs[RB_HDMI_SEG2_BASE + RB_DW_DCHUBBUB_COMPBUF_CTRL] >> 8) & 0x1Fu) == newComp) {
                        break;
                    }
                    IODelay(10);
                }
                comp = newComp;
            }
            const uint32_t usedNow = comp + fixedUsed;
            if (usedNow < crbMax) {
                uint32_t alloc = crbMax - usedNow;
                if (alloc > 6u) { alloc = 6u; }
                hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_DCHUBBUB_DET1_CTRL, 0x7u, alloc);
                for (unsigned w = 0; w < 200u; w++) {
                    if (((blRegs[RB_HDMI_SEG2_BASE + RB_DW_DCHUBBUB_DET1_CTRL] >> 8) & 0x7u) == alloc) {
                        break;
                    }
                    IODelay(10);
                }
            }
        }

        /* Run DPPCLK1 at full DISPCLK (bypass fractional DTO) so DPP1 never runs slower
         * than HDMI's 148.5/297/594 MHz pixel clock when eDP runs at 57.6 Hz (148.06 MHz)! */
        blRegs[RB_HDMI_SEG1_BASE + RB_DW1_DPPCLK1_DTO_PARAM] = 0x0000FFFFu;
        hdmiWriteRmw(blRegs, RB_HDMI_SEG1_BASE + RB_DW1_DPPCLK_DTO_CTRL, 0x30u, 0u);

        /* Lock OTG1 double-buffered updates while programming HUBP1/DPP1/MPCC1
         * so the entire Pipe 1 front-end latches atomically on the next VUPDATE. */
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG1_MASTER_UPDATE_LOCK] = 1u;

        /* Un-gate HUBP1 clocks, disable DV test mode (HUBPREQ_DEBUG_DB[8]=1), and
         * apply DEDCN21-133 ECO bit (HUBPREQ_DEBUG[26]=1, dcn30_hubp.c:hubp3_init). */
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP1_CLK_CNTL] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP0_CLK_CNTL] | 1u;
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP1_HUBPREQ_DEBUG_DB] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP0_HUBPREQ_DEBUG_DB] | (1u << 8);
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP1_HUBPREQ_DEBUG] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP0_HUBPREQ_DEBUG] | (1u << 26);

        /* Propagate DCHUBBUB watermarks to newly powered HUBP1 (force_wm_propagate_to_pipes). */
        hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_DCHUBBUB_WM_CHANGE_CNTL, 0x100u, 0u);
        hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_DCHUBBUB_WM_CHANGE_CNTL, 0x100u, 0x100u);
        IODelay(20);
        hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_DCHUBBUB_WM_CHANGE_CNTL, 0x100u, 0u);

        /* Surface geometry, request sizing, VMID, flip control, TTU, VM system aperture, L1 TLB. */
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP1_SURF_CONFIG] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP0_SURF_CONFIG];
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP1_ADDR_CONFIG] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP0_ADDR_CONFIG];
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP1_TILING_CONFIG] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP0_TILING_CONFIG];
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP0_REQ_SIZE_CFG + RB_HDMI_HUBP_STRIDE] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP0_REQ_SIZE_CFG];
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP0_REQ_SIZE_CFG_C + RB_HDMI_HUBP_STRIDE] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP0_REQ_SIZE_CFG_C];
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP0_VMPG_CONFIG + RB_HDMI_HUBP_STRIDE] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP0_VMPG_CONFIG];
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ0_VMID_SET0 + RB_HDMI_HUBP_STRIDE] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ0_VMID_SET0];
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ0_FLIP_CNTL + RB_HDMI_HUBP_STRIDE] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ0_FLIP_CNTL];
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ0_FLIP_CNTL2 + RB_HDMI_HUBP_STRIDE] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ0_FLIP_CNTL2];
        for (uint32_t dw = RB_DW_HUBPREQ0_TTU_QOS_WM - 1u; dw <= RB_DW_HUBPREQ0_VM_APT_HI; dw++) {
            blRegs[RB_HDMI_SEG2_BASE + dw + RB_HDMI_HUBP_STRIDE] = blRegs[RB_HDMI_SEG2_BASE + dw];
        }
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ0_VM_MX_L1_TLB + RB_HDMI_HUBP_STRIDE] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ0_VM_MX_L1_TLB];
        for (uint32_t dw = RB_DW_HUBPREQ0_PREFETCH_FIRST; dw <= RB_DW_HUBPREQ0_MEM_PWR_CTRL; dw++) {
            blRegs[RB_HDMI_SEG2_BASE + dw + RB_HDMI_HUBP_STRIDE] = blRegs[RB_HDMI_SEG2_BASE + dw];
        }
        for (uint32_t dw = RB_DW_HUBPREQ0_VBLANK5_FIRST; dw <= RB_DW_HUBPREQ0_FLIP6_LAST; dw++) {
            blRegs[RB_HDMI_SEG2_BASE + dw + RB_HDMI_HUBP_STRIDE] = blRegs[RB_HDMI_SEG2_BASE + dw];
        }
        /* Clone HUBPRET0 return-buffer crossbar + DET base + SRAM power to HUBPRET1,
         * plus primary DCC metadata addresses (0x0612..0x0615) if Pipe 0 ever uses DCC. */
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPRET1_CONTROL] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPRET0_CONTROL];
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPRET1_MEM_PWR_CTRL] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPRET0_MEM_PWR_CTRL];
        for (uint32_t dw = 0x0612u; dw <= 0x0615u; dw++) {
            blRegs[RB_HDMI_SEG2_BASE + dw + RB_HDMI_HUBP_STRIDE] = blRegs[RB_HDMI_SEG2_BASE + dw];
        }
        /* Ensure SURFACE_UPDATE_LOCK (bit 0) is clear on HUBPREQ1_FLIP_CNTL. */
        hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ1_FLIP_CNTL, 0x3u, 0u);

        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP1_PRI_VP_START] = 0u;
        uint32_t mw = mode.otg.h_addressable;
        uint32_t mh = mode.otg.v_addressable;
        {
            const uint32_t vp0 = blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP0_PRI_VP_DIM];
            const uint32_t w0  = vp0 & 0x3FFFu;
            const uint32_t h0  = (vp0 >> 16) & 0x3FFFu;
            if (w0 > 0u && w0 < mw) { mw = w0; }
            if (h0 > 0u && h0 < mh) { mh = h0; }
            const uint32_t dim = (mw & 0x3FFFu) | ((mh & 0x3FFFu) << 16);
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP1_PRI_VP_DIM] = dim;
        }
        /* Compute Pipe 1's own BLANK_OFFSET_0 (scaled REFCYC_H_BLANK_END + actual
         * HDMI DLG_V_BLANK_END = vBlkE instead of eDP's 26!), and clone DLG deadline
         * registers from HUBPREQ0 (DST_DIM = REFCYC_PER_HTOTAL, DST_AFTER_SCL = DLG). */
        {
            const uint32_t bo0   = blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ0_BLANK_OFF0];
            const uint32_t hRef0 = bo0 & 0x1FFFu;
            const uint32_t hBlk0 = (blRegs[RB_HDMI_SEG2_BASE + RB_OTGPROG_DW_H_BLANK(0)] >> 16) & 0x7FFFu;
            const uint32_t hBlk1 = (blRegs[RB_HDMI_SEG2_BASE + RB_OTGPROG_DW_H_BLANK(RB_HDMI_DEFAULT_PIPE)] >> 16) & 0x7FFFu;
            uint32_t hRef1 = hRef0;
            if (hBlk0 > 0u && hBlk1 > 0u) {
                hRef1 = (uint32_t)(((uint64_t)hRef0 * (uint64_t)hBlk1) / (uint64_t)hBlk0);
                if (hRef1 > 0x1FFFu) { hRef1 = 0x1FFFu; }
            }
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ1_BLANK_OFF0] =
                (hRef1 & 0x1FFFu) | ((vBlkE & 0x7FFFu) << 16);
        }
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ1_BLANK_OFF1] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ0_BLANK_OFF1];
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ1_DST_DIM] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ0_DST_DIM];
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ1_DST_AFTER_SCL] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ0_DST_AFTER_SCL];
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ1_SURF_PITCH] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ0_SURF_PITCH];
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ1_PRI_ADDR_HI] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ0_PRI_ADDR_HI];
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ1_PRI_ADDR_LO] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ0_PRI_ADDR_LO];
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ1_SURF_CNTL] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ0_SURF_CNTL];

        /* Bind HUBP1 strictly to VTG1 (HUBP_VTG_SEL = 1), preserving HUBP0's exact
         * VREADY_AT_OR_AFTER_VSYNC bit (0 on working Pipe 0), unblanked & out of soft reset! */
        {
            uint32_t hubpCtl = blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP0_DCHUBP_CNTL];
            hubpCtl &= ~(RB_HUBP_CNTL_BLANK_EN_BIT | RB_HUBP_CNTL_SOFT_RESET_BIT |
                         RB_HUBP_CNTL_VTG_SEL_MASK | (1u << 31));
            hubpCtl |= (RB_HDMI_DEFAULT_PIPE << RB_HUBP_CNTL_VTG_SEL_SHIFT);
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP1_DCHUBP_CNTL] = hubpCtl;
        }

        /* Clock & configure DPP1: clone CNVC1 pixel format + FP_BIAS/FP_SCALE from DPP0,
         * keep DSCL1 in full bypass, and force ALL CM1 LUTs/matrices to pure bypass (0)
         * with unity HDR_MULT_COEF (0x1F000) so uninitialized CM1 SRAM LUTs never tint colors! */
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_DPP_TOP1_CONTROL] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_DPP_TOP0_CONTROL] | 0x10u;
        for (uint32_t dw = RB_DW_CNVC_CFG0_PIX_FMT; dw <= RB_DW_CNVC_CFG0_FP_SCALE_B; dw++) {
            blRegs[RB_HDMI_SEG2_BASE + dw + RB_HDMI_DPP_STRIDE] = blRegs[RB_HDMI_SEG2_BASE + dw];
        }
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_CNVC_CFG1_PRE_DEALPHA] = 0u;
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_DSCL1_DSCL_AUTOCAL] = 0u;
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_DSCL1_SCL_MODE]     = RB_DSCL_MODE_BYPASS;
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_DSCL1_OTG_H_BLANK]  =
            blRegs[RB_HDMI_SEG2_BASE + RB_OTGPROG_DW_H_BLANK(RB_HDMI_DEFAULT_PIPE)];
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_DSCL1_OTG_V_BLANK]  =
            blRegs[RB_HDMI_SEG2_BASE + RB_OTGPROG_DW_V_BLANK(RB_HDMI_DEFAULT_PIPE)];
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_DSCL1_RECOUT_START] = 0u;
        {
            const uint32_t recSz = (mw & 0x3FFFu) | ((mh & 0x3FFFu) << 16);
            const uint32_t mpcSz = (mode.otg.h_addressable & 0x3FFFu) |
                                   ((mode.otg.v_addressable & 0x3FFFu) << 16);
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_DSCL1_RECOUT_SIZE] = recSz;
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_DSCL1_MPC_SIZE]    = mpcSz;
        }
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_DSCL1_LB_DATA_FMT] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_DSCL0_LB_DATA_FMT];
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_DSCL1_LB_MEMORY_CTRL] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_DSCL0_LB_MEMORY_CTRL];
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_DSCL1_MEM_PWR_CTRL] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_DSCL0_MEM_PWR_CTRL];
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_DSCL1_OBUF_CTRL] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_DSCL0_OBUF_CTRL];
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_DSCL1_OBUF_MEM_PWR] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_DSCL0_OBUF_MEM_PWR];
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_CM1_CONTROL]                            = 0u;
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_CM0_POST_CSC_CTRL + RB_HDMI_DPP_STRIDE] = 0u;
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_CM0_GAMUT_REMAP_CTRL + RB_HDMI_DPP_STRIDE] = 0u;
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_CM0_GAMCOR_CTRL + RB_HDMI_DPP_STRIDE]   = 0u;
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_CM0_HDR_MULT_COEF + RB_HDMI_DPP_STRIDE] = 0x1F000u; /* unity 1.0 */
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_CM0_MEM_PWR_CTRL + RB_HDMI_DPP_STRIDE]  = 0u;
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_CM0_DEALPHA + RB_HDMI_DPP_STRIDE]       = 0u;
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_CM0_SHAPER_CTRL + RB_HDMI_DPP_STRIDE]   = 0u;
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_CM0_3DLUT_MODE + RB_HDMI_DPP_STRIDE]    = 0u;

        /* Route DPP1/HUBP1 -> MPCC1 -> OPP1 via SEG3 (0x9000), inheriting MPCC0
         * mode/gain/SRAM (falling back to TOP_LAYER_ONLY=2 and GLOBAL_GAIN=0xFF). */
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_MEM_PWR_CTRL]    =
            blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC0_MEM_PWR_CTRL];
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_TOP_SEL]         = RB_HDMI_DEFAULT_PIPE;
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_BOT_SEL]         = 0xFu; /* no bottom layer */
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_OPP_ID]          = RB_HDMI_DEFAULT_PIPE;
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_UPDATE_LOCK_SEL] = RB_HDMI_DEFAULT_PIPE;
        {
            uint32_t mpccCtl = blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC0_CONTROL];
            if ((mpccCtl & 0x3u) == 0u) {
                mpccCtl = (mpccCtl & ~0x3u) | 2u; /* MPCC_BLEND_MODE_TOP_LAYER_ONLY */
            }
            if ((mpccCtl & 0xFF000000u) == 0u) {
                mpccCtl |= 0xFF000000u; /* MPCC_GLOBAL_GAIN = 0xFF (unity gain) */
            }
            blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_CONTROL] = mpccCtl;
        }
        {
            uint32_t topGain = blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC0_TOP_GAIN];
            blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_TOP_GAIN]      = topGain ? topGain : 0x1F000u;
        }
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_BOT_GAIN_IN]     =
            blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC0_BOT_GAIN_IN];
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_BOT_GAIN_OUT]    =
            blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC0_BOT_GAIN_OUT];
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_BG_R]            =
            blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC0_BG_R];
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_BG_G]            =
            blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC0_BG_G];
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_BG_B]            =
            blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC0_BG_B];
        /* Preserve upper flow/rate-control bits from MPC_OUT0_MUX while routing MPCC1 -> OPP1. */
        blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPC_OUT1_MUX] =
            (blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPC_OUT0_MUX] & ~0xFu) | RB_HDMI_DEFAULT_PIPE;

        /* Program MPC_OUT1 DENORM/CLAMP, OGAM1 & OUT1_CSC (cloned from working Pipe 0)! */
        {
            uint32_t denorm = blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPC_OUT0_DENORM_CNTL];
            uint32_t clampG = blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPC_OUT0_DENORM_CLAMP_G];
            uint32_t clampB = blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPC_OUT0_DENORM_CLAMP_B];
            if ((denorm & 0x00FFF000u) == 0u) {
                denorm = (2u << 24) | (0xFFFu << 12); /* 8bpc denorm, clamp [0..0xFFF] */
            }
            if ((clampG & 0x00FFF000u) == 0u) { clampG = 0xFFFu << 12; }
            if ((clampB & 0x00FFF000u) == 0u) { clampB = 0xFFFu << 12; }
            blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPC_OUT1_DENORM_CNTL]    = denorm;
            blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPC_OUT1_DENORM_CLAMP_G] = clampG;
            blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPC_OUT1_DENORM_CLAMP_B] = clampB;
            blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC_OGAM1_CONTROL]      = 0u; /* bypass (no OGAM1 LUT loaded) */
            blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPC_OUT1_CSC_MODE]       = 0u; /* bypass */
        }

        /* Program OPPBUF1_ACTIVE_WIDTH & clean 8bpc RGB bypass FMT1 (matching DPG1).
         * Keep ODM1 untouched in bypass mode (already configured by Step 2 & rb_otgprog). */
        hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_OPP_PIPE1_CONTROL,
                     RB_OPP_PIPE_CLK_EN_BIT, RB_OPP_PIPE_CLK_EN_BIT);
        {
            uint32_t ob = blRegs[RB_HDMI_SEG2_BASE + RB_DW_OPPBUF0_CONTROL];
            ob = (ob & ~0x00073FFFu) | (mode.otg.h_addressable & 0x3FFFu);
            if (((ob >> 24) & 0xFu) == 0u) { ob |= (1u << 24); } /* pixel_repetition = 1 */
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_OPPBUF1_CONTROL]      = ob;
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_OPPBUF1_CONTROL1]     =
                blRegs[RB_HDMI_SEG2_BASE + RB_DW_OPPBUF0_CONTROL1];
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_FMT1_DYNAMIC_EXP_CNTL] = 0u;
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_FMT1_CONTROL]          = 0u;
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_FMT1_BIT_DEPTH_CNTL]   = 0u; /* clean 8bpc RGB */
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_FMT1_CLAMP_CNTL]       = 0u;
        }

        /* Mirror active hardware cursor plane (CUR0 -> CUR1) immediately if present. */
        if (curReady && curImgW && curImgH && curImgPitch) {
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_CUR1_ADDR_HI]          = (uint32_t)(curMcAddr >> 32);
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_CUR1_ADDR_LO]          = (uint32_t)(curMcAddr & 0xFFFFFFFFu);
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_CUR1_SIZE]             = ((curImgW - 1u) << 16) | (curImgH - 1u);
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ1_CUR_SETTINGS] = 0x00000101u;
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_CUR1_CONTROL]          = curCtlLive;
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_CUR1_POSITION]         = curPosLive;
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_CNVC_CUR1_CONTROL]     = curCnvcCtlLive;
        }

        /* Release OTG1 master update lock and latch HUBP1 surface address on VSYNC. */
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG1_MASTER_UPDATE_LOCK] = 0u;
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ1_PRI_ADDR_HI] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ0_PRI_ADDR_HI];
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ1_PRI_ADDR_LO] =
            blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ0_PRI_ADDR_LO];
        IODelay(25000); /* wait ~1.5 frames for VSYNC VUPDATE latch */
    }

    /* Step 7: Enable board HDMI PHY transmitter via DMUB (never read RDPCSTX1..4!). */
    hdmiStep = 7;
    if (rb_hdmi_build_transmitter(cmd, hdmiPhy,
                                  RB_ATOM_TX_ACTION_ENABLE,
                                  hdmiHpdSel,
                                  mode.pixclk_khz) != RB_HDMI_OK ||
        hdmiDmubSend(cmd) != 0u) {
        return hdmiRefuse = RB_HDMI_E_DMUB_FAIL;
    }
    IODelay(10000); /* give PHY PLL + SERDES 10 ms to settle */
    hdmiDigBeAfterDmub = blRegs[RB_HDMI_SEG2_BASE + RB_DW_DIG1_BE_EN_CNTL + beStride];
    if ((hdmiDigBeAfterDmub & RB_DIG_BE_EN_BIT) == 0u) {
        hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_DIG1_BE_EN_CNTL + beStride,
                     RB_DIG_BE_EN_BIT | RB_DIG_BE_SYMCLK_ON_BIT,
                     RB_DIG_BE_EN_BIT | RB_DIG_BE_SYMCLK_ON_BIT);
        IODelay(2000);
    }

    /* Post-transmitter DIO stream connect (Linux dcn20_enable_stream +
     * dcn10_link_encoder_enable_tmds_output_with_clk_pattern_wa):
     * DIG1_TRANSMITTER_CONTROL carries digfe_sel=0 by design and clears
     * DIG_BE_CNTL.DIG_FE_SOURCE_SELECT back to 0! Re-connect DIG1_FE -> DIG1_BE,
     * set DIG_CLOCK_PATTERN=0x1F, wait for DIG_SYMCLK_FE_ON (bit 24) to assert,
     * pulse DIG_START to synchronize the DIG1 FIFO with OTG1, and re-arm HDMI
     * packet engine + AVI InfoFrame under the live symbol clock. */
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_DIG1_CLOCK_PATTERN] = 0x1Fu;
    hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_DIG1_BE_CNTL + beStride,
                 RB_DIG_BE_FE_SEL_MASK | RB_DIG_BE_MODE_MASK | RB_DIG_BE_HPD_MASK,
                 ((1u << RB_HDMI_DEFAULT_DIG) << RB_DIG_BE_FE_SEL_SHIFT) |
                 (RB_ATOM_ENC_MODE_HDMI << RB_DIG_BE_MODE_SHIFT) |
                 (hdmiHpd << RB_DIG_BE_HPD_SHIFT));
    for (unsigned w = 0; w < 500u; w++) {
        if (blRegs[RB_HDMI_SEG2_BASE + RB_DW_DIG1_FE_CNTL] & RB_DIG_FE_SYMCLK_ON_BIT) {
            break;
        }
        IODelay(10);
    }
    hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_DIG1_FE_CNTL,
                 RB_DIG_FE_SRC_SEL_MASK | RB_DIG_FE_TMDS_ENC_MASK | RB_DIG_FE_TMDS_FMT_MASK,
                 (RB_HDMI_DEFAULT_PIPE & RB_DIG_FE_SRC_SEL_MASK));
    hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_DIG1_FE_CNTL, RB_DIG_FE_START_BIT, RB_DIG_FE_START_BIT);
    IODelay(10);
    hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_DIG1_FE_CNTL, RB_DIG_FE_START_BIT, 0u);
    IODelay(10);
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_DIG1_HDMI_CONTROL] = rb_hdmi_control_word(mode.pixclk_khz);
    hdmiWriteRmw(blRegs, RB_HDMI_SEG2_BASE + RB_DW_DIG1_HDMI_VBI_PKT_CNTL,
                 RB_HDMI_VBI_NULL_SEND_BIT | RB_HDMI_VBI_GC_SEND_BIT | RB_HDMI_VBI_GC_CONT_BIT,
                 RB_HDMI_VBI_NULL_SEND_BIT | RB_HDMI_VBI_GC_SEND_BIT | RB_HDMI_VBI_GC_CONT_BIT);
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_DIG1_HDMI_GC] = 0u;
    hdmiWriteAviInfoframe(blRegs, mode.vic);

    /* Clear any transient bring-up underflow flag AFTER stream connect & 20 ms settle,
     * so HUBP1 status after the 100 ms OTG1 window reflects true steady-state scanout. */
    if (mirrorMode) {
        IODelay(20000);
        const uint32_t c = blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP1_DCHUBP_CNTL] & ~(1u << 31);
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP1_DCHUBP_CNTL] = c | (1u << 31);
        IODelay(10);
        blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP1_DCHUBP_CNTL] = c;
    }

    /* Sample safe DCCG/DIO/DIG/OTG witnesses + measure true OTG1 frames over 100 ms. */
    hdmiDigBeEn    = blRegs[RB_HDMI_SEG2_BASE + RB_DW_DIG1_BE_EN_CNTL + beStride];
    hdmiDigFeCtl   = blRegs[RB_HDMI_SEG2_BASE + RB_DW_DIG1_FE_CNTL];
    hdmiDigBeCtl   = blRegs[RB_HDMI_SEG2_BASE + RB_DW_DIG1_BE_CNTL + beStride];
    hdmiDioLink    = blRegs[RB_HDMI_SEG2_BASE + RB_DW_DIO_LINKA_CNTL + hdmiPhy];
    hdmiOtgPclkCtl = blRegs[RB_HDMI_SEG1_BASE + RB_DW1_OTG1_PIXEL_RATE_CNTL];
    hdmiPllResync  = blRegs[RB_HDMI_SEG1_BASE + RB_DW1_PHYPLLA_PIXCLK_RESYNC + hdmiPhy];
    hdmiPhySymClk  = blRegs[RB_HDMI_SEG2_BASE + RB_DW_PHYBSYMCLK_CLOCK_CNTL];
    hdmiOtgHTot    = blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG1_H_TOTAL];
    hdmiOtgVTot    = blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG1_V_TOTAL];
    {
        const uint32_t f0 = blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG1_FRAME_COUNT];
        for (unsigned ms = 0; ms < 100u; ms++) { IODelay(1000); }
        const uint32_t f1 = blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG1_FRAME_COUNT];
        hdmiOtg100ms = f1 - f0;
        hdmiOtgAfter = f1;
    }
    /* Capture live Pipe 1 front-end witness registers after >= 6 frames (~100 ms)
     * so VUPDATE has definitely latched HUBP1/DPP1/MPCC1. */
    hdmiMirrorDiag[0]  = blRegs[RB_HDMI_SEG2_BASE + RB_DW_DCHUBBUB_COMPBUF_CTRL];
    hdmiMirrorDiag[1]  = blRegs[RB_HDMI_SEG2_BASE + RB_DW_DCHUBBUB_DET0_CTRL];
    hdmiMirrorDiag[2]  = blRegs[RB_HDMI_SEG2_BASE + RB_DW_DCHUBBUB_DET1_CTRL];
    hdmiMirrorDiag[3]  = blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP1_DCHUBP_CNTL];
    hdmiMirrorDiag[4]  = blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP0_PRI_VP_DIM];
    hdmiMirrorDiag[5]  = blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP1_CLK_CNTL];
    hdmiMirrorDiag[6]  = blRegs[RB_HDMI_SEG2_BASE + RB_DW_DPP_TOP1_CONTROL];
    hdmiMirrorDiag[7]  = blRegs[RB_HDMI_SEG2_BASE + RB_DW_DSCL1_SCL_MODE];
    hdmiMirrorDiag[11] = blRegs[RB_HDMI_SEG2_BASE + RB_DW_VTG1_CONTROL];
    hdmiMirrorDiag[12] = blRegs[RB_HDMI_SEG2_BASE + RB_DW_OPPBUF1_CONTROL];
    hdmiMirrorDiag[14] = blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ1_FLIP_CNTL];
    hdmiMirrorDiag[15] = blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ1_SURF_INUSE];
    /* Snapshot Pipe 0 clock/color/DLG + OTG1 sync/pixel witnesses. */
    hdmiPipe0Diag[0]  = blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBP0_DCHUBP_CNTL];
    hdmiPipe0Diag[1]  = blRegs[RB_HDMI_SEG1_BASE + RB_DW1_DPPCLK_DTO_CTRL];
    hdmiPipe0Diag[2]  = blRegs[RB_HDMI_SEG1_BASE + RB_DW1_DPPCLK0_DTO_PARAM];
    hdmiPipe0Diag[3]  = blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG1_GLOBAL_SYNC_STATUS];
    hdmiPipe0Diag[4]  = blRegs[RB_HDMI_SEG2_BASE + RB_DW_DCN_VM_FAULT_STATUS];
    hdmiPipe0Diag[5]  = blRegs[RB_HDMI_SEG1_BASE + RB_DW1_DISPCLK_FREQ_CHANGE_CNTL];
    hdmiPipe0Diag[6]  = blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG1_STATUS];
    hdmiPipe0Diag[8]  = blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG0_PIXEL_DATA_READBACK0];
    hdmiPipe0Diag[9]  = blRegs[RB_HDMI_SEG2_BASE + RB_DW_OTG1_PIXEL_DATA_READBACK0];
    hdmiPipe0Diag[10] = blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ0_BLANK_OFF0];
    hdmiPipe0Diag[11] = blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ1_BLANK_OFF0];
    hdmiPipe0Diag[12] = blRegs[RB_HDMI_SEG2_BASE + RB_DW_CM0_GAMCOR_CTRL];
    hdmiPipe0Diag[13] = blRegs[RB_HDMI_SEG2_BASE + RB_DW_FMT0_CONTROL];
    hdmiPipe0Diag[14] = blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ0_DST_DIM];
    hdmiPipe0Diag[15] = blRegs[RB_HDMI_SEG2_BASE + RB_DW_CM0_GAMUT_REMAP_CTRL];
    if (((uint64_t)(RB_HDMI_SEG3_BASE + RB_DW3_MPC_OUT1_CSC_MODE + 1u) * 4ull) <=
        (uint64_t)blMap->getLength()) {
        hdmiMirrorDiag[8]  = blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_CONTROL];
        hdmiMirrorDiag[9]  = blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC1_STATUS];
        hdmiMirrorDiag[10] = blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPC_OUT1_MUX];
        hdmiMirrorDiag[13] = blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPC_OUT1_DENORM_CNTL];
        hdmiPipe0Diag[7]   = blRegs[RB_HDMI_SEG3_BASE + RB_DW3_MPCC_OGAM0_CONTROL];
    } else {
        hdmiMirrorDiag[8] = hdmiMirrorDiag[9] = hdmiMirrorDiag[10] = hdmiMirrorDiag[13] = 0u;
        hdmiPipe0Diag[7] = 0u;
    }
    hdmiActive   = true;
    hdmiMirrorOn = mirrorMode;
    hdmiRunMode  = runMode;
    hdmiActiveW  = mode.otg.h_addressable;
    hdmiActiveH  = mode.otg.v_addressable;
    hdmiActiveHz = mode.refresh_hz;
    hdmiPixKhz   = mode.pixclk_khz;
    hdmiStep     = 8;
    dmubPublish();
    return hdmiRefuse = RB_HDMI_OK;
}

/* Hot-path zero-allocation live WindowServer surface flip mirror (HUBP0 -> HUBP1). */
void RBAMDFramebuffer::hdmiMirrorFlip(uint64_t mcAddr)
{
    if (!hdmiMirrorOn || !blRegs) { return; }
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ1_PRI_ADDR_HI] = (uint32_t)(mcAddr >> 32);
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ1_PRI_ADDR_LO] = (uint32_t)(mcAddr & 0xFFFFFFFFu);
    hdmiMirrorFlips++;
}

void RBAMDFramebuffer::hdmiMirrorCursorAttrs(uint64_t mcAddr, uint32_t sizeReg,
                                             uint32_t settingsReg, uint32_t ctlReg,
                                             uint32_t cnvcReg)
{
    if (!hdmiMirrorOn || !blRegs) { return; }
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_CUR1_ADDR_HI]          = (uint32_t)(mcAddr >> 32);
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_CUR1_ADDR_LO]          = (uint32_t)(mcAddr & 0xFFFFFFFFu);
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_CUR1_SIZE]             = sizeReg;
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_HUBPREQ1_CUR_SETTINGS] = settingsReg;
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_CUR1_CONTROL]          = ctlReg;
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_CNVC_CUR1_CONTROL]     = cnvcReg;
}

void RBAMDFramebuffer::hdmiMirrorCursorPos(uint32_t ctlReg, uint32_t posReg,
                                           uint32_t hotReg, uint32_t dstOffReg,
                                           uint32_t cnvcReg)
{
    if (!hdmiMirrorOn || !blRegs) { return; }
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_CUR1_CONTROL]      = ctlReg;
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_CUR1_POSITION]     = posReg;
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_CUR1_HOT_SPOT]     = hotReg;
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_CUR1_DST_OFFSET]   = dstOffReg;
    blRegs[RB_HDMI_SEG2_BASE + RB_DW_CNVC_CUR1_CONTROL] = cnvcReg;
}

void RBAMDFramebuffer::hdmiPublish(void)
{
    setProperty("RBFBHdmiArmed",          hdmiArmed);
    setProperty("RBFBHdmiActive",         hdmiActive);
    setProperty("RBFBHdmiMirrorOn",       hdmiMirrorOn);
    setProperty("RBFBHdmiMirrorFlips",    hdmiMirrorFlips, 64);
    setProperty("RBFBHdmiMode",           (uint64_t)hdmiRunMode, 32);
    setProperty("RBFBHdmiRefuse",         (uint64_t)hdmiRefuse, 32);
    setProperty("RBFBHdmiStep",           (uint64_t)hdmiStep, 32);
    setProperty("RBFBHdmiOtgBefore",      (uint64_t)hdmiOtgBefore, 32);
    setProperty("RBFBHdmiOtgAfter",       (uint64_t)hdmiOtgAfter, 32);
    setProperty("RBFBHdmiOtg100ms",       (uint64_t)hdmiOtg100ms, 32);
    setProperty("RBFBHdmiDomPg",          (uint64_t)hdmiDomPg, 32);
    setProperty("RBFBHdmiOtgPclkCtl",     (uint64_t)hdmiOtgPclkCtl, 32);
    setProperty("RBFBHdmiPllResync",      (uint64_t)hdmiPllResync, 32);
    setProperty("RBFBHdmiPhySymClk",      (uint64_t)hdmiPhySymClk, 32);
    setProperty("RBFBHdmiDioLink",        (uint64_t)hdmiDioLink, 32);
    setProperty("RBFBHdmiDigFeCtl",       (uint64_t)hdmiDigFeCtl, 32);
    setProperty("RBFBHdmiDigBeCtl",       (uint64_t)hdmiDigBeCtl, 32);
    setProperty("RBFBHdmiDigBeAfterDmub", (uint64_t)hdmiDigBeAfterDmub, 32);
    setProperty("RBFBHdmiDigBeEn",        (uint64_t)hdmiDigBeEn, 32);
    setProperty("RBFBHdmiOtgHTot",        (uint64_t)hdmiOtgHTot, 32);
    setProperty("RBFBHdmiOtgVTot",        (uint64_t)hdmiOtgVTot, 32);
    setProperty("RBFBHdmiScdcOk",         (uint64_t)hdmiScdcOk, 32);
    setProperty("RBFBHdmiActiveWidth",    (uint64_t)hdmiActiveW, 32);
    setProperty("RBFBHdmiActiveHeight",   (uint64_t)hdmiActiveH, 32);
    setProperty("RBFBHdmiActiveHz",       (uint64_t)hdmiActiveHz, 32);
    setProperty("RBFBHdmiPixKhz",         (uint64_t)hdmiPixKhz, 32);
    setProperty("RBFBHdmiCalls",          hdmiCalls, 64);
    {
        OSData *md = OSData::withBytes(hdmiMirrorDiag, sizeof(hdmiMirrorDiag));
        if (md) {
            setProperty("RBFBHdmiMirrorDiag", md);
            md->release();
        }
        OSData *p0 = OSData::withBytes(hdmiPipe0Diag, sizeof(hdmiPipe0Diag));
        if (p0) {
            setProperty("RBFBHdmiPipe0Diag", p0);
            p0->release();
        }
    }
}
