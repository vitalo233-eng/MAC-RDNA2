/* SPDX-License-Identifier: MIT */
/* Stage 6B: DCN 3.1.2 HW I2C / DDC engine & external monitor detection.
 *
 * Implements Linux v6.6 dce_i2c_hw.c's hardware DDC transaction flow on DCN
 * 3.1.2 (DMU segment 2 = 0x34c0) to read 128-byte EDID blocks directly over
 * HDMI DDC (e.g. IdeaPad HDMI_TYPE_A on UNIPHY_B / PHY1 / HPD1 / DDC2, idx=1)
 * and combines it with HPD1 (HDMI) / HPD2 (USB-C DP) + AUX2 EDID detection.
 *
 * Safety invariants:
 *   - Respects DC_I2C_ARBITRATION: declines immediately if DMCUB owns I2C.
 *   - Releases DC_I2C_SW_DONE_USING_I2C_REG on EVERY exit path.
 *   - Bounded waits only; never runs in the VBL hot path.
 *   - Never touches OTG0, PANEL_DIGON, or the internal eDP pipe.
 */
#include "RBAMDFramebuffer.hpp"
#include "rb_ddc.h"
#include "rb_hpd.h"
#include <IOKit/IOLib.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <string.h>

static uint32_t ddcPciPropU32(IOPCIDevice *pci, const char *key, uint32_t dflt)
{
    if (!pci || !key) { return dflt; }
    OSNumber *n = OSDynamicCast(OSNumber, pci->getProperty(key));
    return n ? n->unsigned32BitValue() : dflt;
}

static const uint32_t kRbDmuSeg2Ddc = 0x34c0u;

#define RB_DDC_POLL_US        50u
#define RB_DDC_POLL_TRIES     400u   /* 20 ms max per 16-byte chunk */

void RBAMDFramebuffer::ddcReset(void)
{
    ddcArmed       = false;
    ddcAttempts    = 0;
    ddcOks         = 0;
    ddcRefuse      = 0;
    ddcLastStatus  = 0;
    ddcLastIdx     = 0;
    ddcEdidBytes   = 0;
    ddcEdidValid   = false;
    memset(ddcEdidData, 0, sizeof(ddcEdidData));
    extHpdMask     = 0;
    extLastHpdMask = 0;
    extPortType    = 0;
    extPrefW       = 0;
    extPrefH       = 0;
    extPrefHzMilli = 0;
    extPixKhz      = 0;
    extMfg[0]      = '\0';
    extName[0]     = '\0';
}

/* Perform one atomic HW I2C write(offset) + read(chunkLen <= 16) on ddcIdx
 * (0=DDC1 .. 4=DDC5) from 7-bit I2C slave `addr7` (0x50 for EDID). */
bool RBAMDFramebuffer::ddcReadChunk(uint32_t ddcIdx, uint8_t addr7,
                                    uint8_t regOff, uint8_t *dst,
                                    uint32_t chunkLen)
{
    if (ddcIdx >= RB_DDC_COUNT || !dst || chunkLen == 0u || chunkLen > 16u) {
        ddcRefuse = 2;
        return false;
    }
    volatile uint32_t *regs = hubpRegs ? hubpRegs : blRegs;
    IOMemoryMap *map = hubpRegs ? hubpMap : blMap;
    if (!regs || !map) {
        ddcRefuse = 3;
        return false;
    }
    const uint32_t maxDw = kRbDmuSeg2Ddc + RB_DDC_REG_DIO_MEM_PWR_CTRL;
    if (((uint64_t)(maxDw + 1u) * 4ull) > (uint64_t)map->getLength()) {
        ddcRefuse = 4;
        return false;
    }

    const uint32_t dwCtrl    = kRbDmuSeg2Ddc + RB_DDC_REG_CONTROL;
    const uint32_t dwArb     = kRbDmuSeg2Ddc + RB_DDC_REG_ARBITRATION;
    const uint32_t dwInt     = kRbDmuSeg2Ddc + RB_DDC_REG_INT_CONTROL;
    const uint32_t dwStat    = kRbDmuSeg2Ddc + RB_DDC_REG_SW_STATUS;
    const uint32_t dwSpeed   = kRbDmuSeg2Ddc + rb_ddc_speed_dw(ddcIdx);
    const uint32_t dwSetup   = kRbDmuSeg2Ddc + rb_ddc_setup_dw(ddcIdx);
    const uint32_t dwX0      = kRbDmuSeg2Ddc + RB_DDC_REG_TRANSACTION0;
    const uint32_t dwX1      = kRbDmuSeg2Ddc + RB_DDC_REG_TRANSACTION1;
    const uint32_t dwData    = kRbDmuSeg2Ddc + RB_DDC_REG_DATA;
    const uint32_t dwPwrStat = kRbDmuSeg2Ddc + RB_DDC_REG_DIO_MEM_PWR_STATUS;
    const uint32_t dwPwrCtrl = kRbDmuSeg2Ddc + RB_DDC_REG_DIO_MEM_PWR_CTRL;

    const uint32_t arb0 = regs[dwArb];
    if (!rb_ddc_may_acquire(arb0)) {
        ddcRefuse = 5;
        return false;
    }

    /* Wake I2C SRAM from light-sleep if forced (mirrors dce_i2c_hw.c setup_engine). */
    const uint32_t pwrCtrl0 = regs[dwPwrCtrl];
    if (pwrCtrl0 & RB_DDC_DIO_I2C_LIGHT_SLEEP_FRC) {
        regs[dwPwrCtrl] = pwrCtrl0 & ~RB_DDC_DIO_I2C_LIGHT_SLEEP_FRC;
        for (unsigned w = 0; w < 10u; w++) {
            if ((regs[dwPwrStat] & RB_DDC_DIO_I2C_MEM_PWR_STATE) == 0u) { break; }
            IODelay(5);
        }
    }

    /* Acquire shared DCN HW I2C engine for SW (mirrors dce_i2c_hw.c). */
    regs[dwArb] = arb0 | RB_DDC_ARB_SW_USE_REQ;
    IODelay(10);

    bool ok = false;
    do {
        /* 0. If a previous caller left the HW engine stuck in USED_BY_SW, soft-reset it. */
        if ((regs[dwStat] & RB_DDC_STAT_SW_STATUS_MASK) == RB_DDC_STAT_USED_BY_SW) {
            regs[dwCtrl] = rb_ddc_ctrl_word(ddcIdx, 1u, 0, 1) | RB_DDC_CTRL_SOFT_RESET;
            IODelay(10);
        }

        /* 1. Reset SW status and select DDC pin pair. */
        regs[dwCtrl] = rb_ddc_ctrl_word(ddcIdx, 1u, 0, 1);
        regs[dwInt]  = RB_DDC_INT_SW_DONE_ACK;

        /* 2. Configure 100 kHz standard DDC speed if prescale is uninitialized
         * (24 MHz refclk / 4 / 100 kHz = 60 -> prescale 0x3C) and enable DDC. */
        uint32_t spd = regs[dwSpeed];
        if ((spd & RB_DDC_SPEED_PRESCALE_MASK) == 0u) {
            spd = (60u << RB_DDC_SPEED_PRESCALE_SHIFT) | (2u << RB_DDC_SPEED_START_STOP_SHIFT) | 2u;
            regs[dwSpeed] = spd;
        }
        uint32_t setup = regs[dwSetup];
        setup &= ~(RB_DDC_SETUP_DATA_DRIVE_EN | RB_DDC_SETUP_CLK_DRIVE_EN |
                   RB_DDC_SETUP_DATA_DRIVE_SEL | RB_DDC_SETUP_TIME_LIMIT_MASK);
        setup |= RB_DDC_SETUP_ENABLE | (24u << RB_DDC_SETUP_TIME_LIMIT_SHIFT);
        regs[dwSetup] = setup;

        /* 3. Program 2 chained transactions (dce_i2c_hw.c process_transaction):
         *    DC_I2C_COUNT is payload bytes ONLY (slave address is implicit).
         *   X0: START + WRITE 1 byte (regOff), STOP=0 (repeated START)
         *   X1: START + READ chunkLen bytes, STOP=1 */
        regs[dwX0] = rb_ddc_xact_word(0, 1u, 1, 0, 1);
        regs[dwX1] = rb_ddc_xact_word(1, chunkLen, 1, 1, 1);

        /* 4. Load TX FIFO starting at index 0: [addr_w, regOff, addr_r]. */
        regs[dwData] = rb_ddc_data_write_word((uint8_t)((uint32_t)addr7 << 1), 1, 0u);
        regs[dwData] = rb_ddc_data_write_word(regOff, 0, 0u);
        regs[dwData] = rb_ddc_data_write_word((uint8_t)(((uint32_t)addr7 << 1) | 1u), 0, 0u);

        /* 5. Clear status, program transaction count (2 - 1 = 1) with GO=0,
         *    then rising edge GO=1 (matches dce_i2c_hw.c execute_transaction). */
        regs[dwCtrl] = rb_ddc_ctrl_word(ddcIdx, 2u, 0, 1);
        regs[dwCtrl] = rb_ddc_ctrl_word(ddcIdx, 2u, 0, 0);
        regs[dwCtrl] = rb_ddc_ctrl_word(ddcIdx, 2u, 1, 0);

        /* 6. Bounded poll for completion. */
        uint32_t st = 0;
        enum rb_ddc_status cls = RB_DDC_ST_BUSY;
        unsigned tries = RB_DDC_POLL_TRIES;
        while (tries--) {
            IODelay(RB_DDC_POLL_US);
            st = regs[dwStat];
            cls = rb_ddc_classify_status(st);
            if (cls != RB_DDC_ST_BUSY) {
                break;
            }
        }
        ddcLastStatus = st;
        if (cls != RB_DDC_ST_OK) {
            ddcRefuse = 10u + (uint32_t)cls;
            break;
        }

        /* 7. Read RX payload bytes from I2C data buffer starting at index 3
         * (immediately after the 3 TX bytes written above). */
        regs[dwData] = rb_ddc_data_read_setup_word(3u);
        for (uint32_t i = 0; i < chunkLen; i++) {
            dst[i] = rb_ddc_data_byte(regs[dwData]);
        }
        ok = true;
    } while (0);

    /* Release engine cleanly (mirrors dce_i2c_hw.c release_engine):
     * if HW is still marked USED_BY_SW, pulse SOFT_RESET so future reads
     * never wedge on a stale busy bit. */
    if ((regs[dwStat] & RB_DDC_STAT_SW_STATUS_MASK) == RB_DDC_STAT_USED_BY_SW) {
        regs[dwCtrl] = rb_ddc_ctrl_word(ddcIdx, 1u, 0, 1) | RB_DDC_CTRL_SOFT_RESET;
    } else {
        regs[dwCtrl] = rb_ddc_ctrl_word(ddcIdx, 1u, 0, 1);
    }
    regs[dwSetup] = regs[dwSetup] & ~RB_DDC_SETUP_ENABLE;

    uint32_t arbDone = regs[dwArb];
    arbDone &= ~RB_DDC_ARB_SW_USE_REQ;
    arbDone |= RB_DDC_ARB_SW_DONE_USING;
    regs[dwArb] = arbDone;

    if (pwrCtrl0 & RB_DDC_DIO_I2C_LIGHT_SLEEP_FRC) {
        regs[dwPwrCtrl] = pwrCtrl0;
    }
    return ok;
}

/* Perform one atomic HW I2C write of [regOff, val] to 7-bit I2C slave `addr7`
 * (e.g. HDMI 2.0 SCDC 0x54 reg 0x20 = 0x03 for 4K60 scrambling). */
bool RBAMDFramebuffer::ddcWriteByte(uint32_t ddcIdx, uint8_t addr7,
                                    uint8_t regOff, uint8_t val)
{
    if (ddcIdx >= RB_DDC_COUNT) { return false; }
    volatile uint32_t *regs = blRegs ? blRegs : hubpRegs;
    IOMemoryMap *map = blRegs ? blMap : hubpMap;
    if (!regs || !map) { return false; }
    const uint32_t maxDw = kRbDmuSeg2Ddc + RB_DDC_REG_DIO_MEM_PWR_CTRL;
    if (((uint64_t)(maxDw + 1u) * 4ull) > (uint64_t)map->getLength()) {
        return false;
    }

    const uint32_t dwCtrl    = kRbDmuSeg2Ddc + RB_DDC_REG_CONTROL;
    const uint32_t dwArb     = kRbDmuSeg2Ddc + RB_DDC_REG_ARBITRATION;
    const uint32_t dwInt     = kRbDmuSeg2Ddc + RB_DDC_REG_INT_CONTROL;
    const uint32_t dwStat    = kRbDmuSeg2Ddc + RB_DDC_REG_SW_STATUS;
    const uint32_t dwSpeed   = kRbDmuSeg2Ddc + rb_ddc_speed_dw(ddcIdx);
    const uint32_t dwSetup   = kRbDmuSeg2Ddc + rb_ddc_setup_dw(ddcIdx);
    const uint32_t dwX0      = kRbDmuSeg2Ddc + RB_DDC_REG_TRANSACTION0;
    const uint32_t dwData    = kRbDmuSeg2Ddc + RB_DDC_REG_DATA;
    const uint32_t dwPwrStat = kRbDmuSeg2Ddc + RB_DDC_REG_DIO_MEM_PWR_STATUS;
    const uint32_t dwPwrCtrl = kRbDmuSeg2Ddc + RB_DDC_REG_DIO_MEM_PWR_CTRL;

    const uint32_t arb0 = regs[dwArb];
    if (!rb_ddc_may_acquire(arb0)) { return false; }

    const uint32_t pwrCtrl0 = regs[dwPwrCtrl];
    if (pwrCtrl0 & RB_DDC_DIO_I2C_LIGHT_SLEEP_FRC) {
        regs[dwPwrCtrl] = pwrCtrl0 & ~RB_DDC_DIO_I2C_LIGHT_SLEEP_FRC;
        for (unsigned w = 0; w < 10u; w++) {
            if ((regs[dwPwrStat] & RB_DDC_DIO_I2C_MEM_PWR_STATE) == 0u) { break; }
            IODelay(5);
        }
    }

    regs[dwArb] = arb0 | RB_DDC_ARB_SW_USE_REQ;
    IODelay(10);

    bool ok = false;
    do {
        if ((regs[dwStat] & RB_DDC_STAT_SW_STATUS_MASK) == RB_DDC_STAT_USED_BY_SW) {
            regs[dwCtrl] = rb_ddc_ctrl_word(ddcIdx, 1u, 0, 1) | RB_DDC_CTRL_SOFT_RESET;
            IODelay(10);
        }
        regs[dwCtrl] = rb_ddc_ctrl_word(ddcIdx, 1u, 0, 1);
        regs[dwInt]  = RB_DDC_INT_SW_DONE_ACK;

        uint32_t spd = regs[dwSpeed];
        if ((spd & RB_DDC_SPEED_PRESCALE_MASK) == 0u) {
            spd = (60u << RB_DDC_SPEED_PRESCALE_SHIFT) | (2u << RB_DDC_SPEED_START_STOP_SHIFT) | 2u;
            regs[dwSpeed] = spd;
        }
        uint32_t setup = regs[dwSetup];
        setup &= ~(RB_DDC_SETUP_DATA_DRIVE_EN | RB_DDC_SETUP_CLK_DRIVE_EN |
                   RB_DDC_SETUP_DATA_DRIVE_SEL | RB_DDC_SETUP_TIME_LIMIT_MASK);
        setup |= RB_DDC_SETUP_ENABLE | (24u << RB_DDC_SETUP_TIME_LIMIT_SHIFT);
        regs[dwSetup] = setup;

        /* Single WRITE transaction: START + 2 payload bytes (regOff, val) + STOP. */
        regs[dwX0]   = rb_ddc_xact_word(0, 2u, 1, 1, 1);
        regs[dwData] = rb_ddc_data_write_word((uint8_t)((uint32_t)addr7 << 1), 1, 0u);
        regs[dwData] = rb_ddc_data_write_word(regOff, 0, 0u);
        regs[dwData] = rb_ddc_data_write_word(val, 0, 0u);

        regs[dwCtrl] = rb_ddc_ctrl_word(ddcIdx, 1u, 0, 1);
        regs[dwCtrl] = rb_ddc_ctrl_word(ddcIdx, 1u, 0, 0);
        regs[dwCtrl] = rb_ddc_ctrl_word(ddcIdx, 1u, 1, 0);

        enum rb_ddc_status cls = RB_DDC_ST_BUSY;
        unsigned tries = RB_DDC_POLL_TRIES;
        while (tries--) {
            IODelay(RB_DDC_POLL_US);
            cls = rb_ddc_classify_status(regs[dwStat]);
            if (cls != RB_DDC_ST_BUSY) { break; }
        }
        ok = (cls == RB_DDC_ST_OK);
    } while (0);

    if ((regs[dwStat] & RB_DDC_STAT_SW_STATUS_MASK) == RB_DDC_STAT_USED_BY_SW) {
        regs[dwCtrl] = rb_ddc_ctrl_word(ddcIdx, 1u, 0, 1) | RB_DDC_CTRL_SOFT_RESET;
    } else {
        regs[dwCtrl] = rb_ddc_ctrl_word(ddcIdx, 1u, 0, 1);
    }
    regs[dwSetup] = regs[dwSetup] & ~RB_DDC_SETUP_ENABLE;

    uint32_t arbDone = regs[dwArb];
    arbDone &= ~RB_DDC_ARB_SW_USE_REQ;
    arbDone |= RB_DDC_ARB_SW_DONE_USING;
    regs[dwArb] = arbDone;

    if (pwrCtrl0 & RB_DDC_DIO_I2C_LIGHT_SLEEP_FRC) {
        regs[dwPwrCtrl] = pwrCtrl0;
    }
    return ok;
}

bool RBAMDFramebuffer::ddcReadEdid(uint32_t ddcIdx, uint32_t block)
{
    ddcAttempts++;
    ddcLastIdx   = ddcIdx;
    ddcRefuse    = 0;
    ddcEdidBytes = 0;
    ddcEdidValid = false;
    memset(ddcEdidData, 0, sizeof(ddcEdidData));

    if (block > 1u) {
        ddcRefuse = 1;
        return false;
    }

    const uint8_t baseOff = (uint8_t)(block * 128u);
    for (uint32_t off = 0; off < 128u; off += 16u) {
        if (!ddcReadChunk(ddcIdx, RB_EDID_I2C_ADDR_7BIT,
                          (uint8_t)(baseOff + off),
                          ddcEdidData + off, 16u)) {
            return false;
        }
        ddcEdidBytes = off + 16u;
    }

    struct rb_edid_summary sum;
    if (rb_edid_parse_summary(ddcEdidData, 128u, &sum)) {
        ddcEdidValid   = true;
        ddcOks++;
        extPortType    = 1u; /* HDMI */
        extPrefW       = sum.h_active;
        extPrefH       = sum.v_active;
        extPrefHzMilli = sum.refresh_mhz;
        extPixKhz      = sum.pix_khz;
        memcpy(extMfg, sum.mfg, sizeof(extMfg));
        memcpy(extName, sum.name, sizeof(extName));
        return true;
    }
    ddcRefuse = 20; /* EDID header or checksum invalid */
    return false;
}

void RBAMDFramebuffer::extProbeNow(bool allowBusRead)
{
    /* Sample live HPD status (read-only MMIO). */
    hpdSample();
    /* Bit 1 = HPD1 (HDMI_TYPE_A / PHY1 / DDC2), Bit 2 = HPD2 (USB-C DP / PHY2 / AUX2). */
    const uint32_t mask = hpdSinkMask & ~1u;
    extHpdMask = mask;

    if (mask == 0u) {
        /* No external sink connected -> clear stale summary. */
        extPortType    = 0;
        extPrefW       = 0;
        extPrefH       = 0;
        extPrefHzMilli = 0;
        extPixKhz      = 0;
        extMfg[0]      = '\0';
        extName[0]     = '\0';
        ddcEdidValid   = false;
        extLastHpdMask = 0;
        return;
    }

    if (!allowBusRead) {
        return;
    }

    /* Stage 7D: Use board-discovered HDMI/DP HPD & DDC/AUX indices from
     * ATOMBIOS (published by RembrandtGPUPeer), falling back to IdeaPad
     * defaults (HDMI=HPD1/DDC2, USB-C DP=HPD2/AUX2). */
    const uint32_t hdmiHpd = ddcPciPropU32(pci, "RBGPUHdmiHpd", 1u);
    const uint32_t hdmiDdc = ddcPciPropU32(pci, "RBGPUHdmiDdc", 1u);
    const uint32_t dpHpd   = ddcPciPropU32(pci, "RBGPUDpHpd",   2u);
    const uint32_t dpAux   = ddcPciPropU32(pci, "RBGPUDpAux",   2u);

    /* Priority 1: Direct HDMI on board's HDMI HPD -> DDC. */
    if (hdmiHpd < 6u && hdmiDdc < RB_DDC_COUNT && (mask & (1u << hdmiHpd))) {
        if (ddcReadEdid(hdmiDdc, 0u)) {
            extLastHpdMask = mask;
            return;
        }
    }

    /* Priority 2: USB-C / external DP on board's DP HPD -> AUX I2C-over-AUX EDID. */
    if (dpHpd < 6u && dpAux < 5u && (mask & (1u << dpHpd)) && auxEdidRead(dpAux, 0u)) {
        struct rb_edid_summary sum;
        if (rb_edid_parse_summary(auxEdidData, auxEdidBytes, &sum)) {
            memcpy(ddcEdidData, auxEdidData, 128u);
            ddcEdidBytes   = 128u;
            ddcEdidValid   = true;
            extPortType    = 2u; /* DisplayPort */
            extPrefW       = sum.h_active;
            extPrefH       = sum.v_active;
            extPrefHzMilli = sum.refresh_mhz;
            extPixKhz      = sum.pix_khz;
            memcpy(extMfg, sum.mfg, sizeof(extMfg));
            memcpy(extName, sum.name, sizeof(extName));
            extLastHpdMask = mask;
        }
    }
}

void RBAMDFramebuffer::extPublish(void)
{
    /* Update live external HPD mask; auto-probe EDID on rising edge only when
     * -rbgpufbhdmi is explicitly armed. */
    const uint32_t mask = hpdSinkMask & ~1u;
    extHpdMask = mask;
    if (ddcArmed && mask != extLastHpdMask) {
        extProbeNow(mask != 0u);
    }

    setProperty("RBFBExtHpdMask",        (uint64_t)extHpdMask, 32);
    setProperty("RBFBExtHdmiConnected",  (extHpdMask & (1u << 1)) != 0u);
    setProperty("RBFBExtDpConnected",    (extHpdMask & (1u << 2)) != 0u);
    setProperty("RBFBDdcArmed",          ddcArmed);
    setProperty("RBFBDdcAttempts",       ddcAttempts, 64);
    setProperty("RBFBDdcOks",            ddcOks, 64);
    setProperty("RBFBDdcRefuse",         (uint64_t)ddcRefuse, 32);
    setProperty("RBFBDdcLastStatus",     (uint64_t)ddcLastStatus, 32);
    setProperty("RBFBDdcLastIdx",        (uint64_t)ddcLastIdx, 32);
    setProperty("RBFBExtEdidValid",      ddcEdidValid);
    setProperty("RBFBExtPortType",       (uint64_t)extPortType, 32);
    setProperty("RBFBExtPrefWidth",      (uint64_t)extPrefW, 32);
    setProperty("RBFBExtPrefHeight",     (uint64_t)extPrefH, 32);
    setProperty("RBFBExtPrefHzMilli",    (uint64_t)extPrefHzMilli, 32);
    setProperty("RBFBExtPixKhz",         (uint64_t)extPixKhz, 32);
    if (extMfg[0]) {
        setProperty("RBFBExtMfg", extMfg);
    }
    if (extName[0]) {
        setProperty("RBFBExtMonitorName", extName);
    }
    if (ddcEdidValid && ddcEdidBytes > 0u) {
        setProperty("RBFBExtEdid", ddcEdidData, (unsigned int)ddcEdidBytes);
    }
}
