/* SPDX-License-Identifier: MIT */
/* Unit tests for rb_hdmi.h (Stage 7A: DCN 3.1.2 HDMI Pipe 1 bring-up). */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "rb_hdmi.h"

int run_hdmi_tests(void)
{
    struct rb_hdmi_mode m;
    struct rb_hdmi_global_sync gs;
    struct rb_otgprog_write ow[RB_OTGPROG_MAX_WRITES];
    uint32_t nw = 0;
    uint8_t cmd[RB_DMUB_CMD_SIZE];
    uint32_t avi[9];
    uint32_t sum, i;

    /* 1. Standard CEA-861 modes & OTG1 compatibility */
    rb_hdmi_mode_1080p60(&m);
    assert(m.otg.h_addressable == 1920 && m.otg.v_addressable == 1080);
    assert(m.pixclk_khz == 148500 && m.vic == 16 && m.scdc_required == 0);
    assert(rb_otgprog_clock_hz(&m.otg, 60) == 148500000u);
    assert(rb_otgprog_build(1u, &m.otg, ow, RB_OTGPROG_MAX_WRITES, &nw) == RB_OTGPROG_OK);
    assert(nw == 16u);
    assert(rb_hdmi_calc_global_sync(&m.otg, &gs) == RB_HDMI_OK);
    assert(gs.vstartup_start == 44u); /* 1125 - 1080 - 1 */

    rb_hdmi_mode_4k30(&m);
    assert(m.pixclk_khz == 297000 && m.vic == 95 && m.scdc_required == 0);
    assert(rb_otgprog_build(1u, &m.otg, ow, RB_OTGPROG_MAX_WRITES, &nw) == RB_OTGPROG_OK);

    rb_hdmi_mode_4k60(&m);
    assert(m.pixclk_khz == 594000 && m.vic == 97 && m.scdc_required == 1);
    assert(rb_otgprog_build(1u, &m.otg, ow, RB_OTGPROG_MAX_WRITES, &nw) == RB_OTGPROG_OK);

    /* 2. Panel Pipe 0 / DIG0 / PHY0 MUST always be refused */
    assert(rb_hdmi_build_set_pixel_clock(cmd, 0u, RB_ATOM_COMBOPHY_PLL1,
                                         RB_ATOM_ENC_OBJ_INTERNAL_UNIPHY, 148500u) == RB_HDMI_E_PANEL);
    assert(rb_hdmi_build_digx_encoder(cmd, 0u, RB_ATOM_ENC_CMD_STREAM_SETUP, 148500u) == RB_HDMI_E_PANEL);
    assert(rb_hdmi_build_transmitter(cmd, 0u, RB_ATOM_TX_ACTION_ENABLE, 2u, 148500u) == RB_HDMI_E_PANEL);

    /* 3. Verify SET_PIXEL_CLOCK (sub_type=2, payload=16) byte-for-byte */
    assert(rb_hdmi_build_set_pixel_clock(cmd, RB_ATOM_CRTC2, RB_ATOM_COMBOPHY_PLL1,
                                         RB_ATOM_ENC_OBJ_INTERNAL_UNIPHY, 148500u) == RB_HDMI_OK);
    assert(cmd[0] == RB_DMUB_CMD_VBIOS);
    assert(cmd[1] == RB_DMUB_VBIOS_SET_PIXEL_CLOCK);
    assert(cmd[3] == RB_HDMI_PAYLOAD_SET_PCLK);
    /* pixclk_100hz = 1485000 = 0x0016A8D8 little-endian at buf[4..7] */
    assert((uint32_t)(cmd[4] | (cmd[5] << 8) | (cmd[6] << 16) | (cmd[7] << 24)) == 1485000u);
    assert(cmd[8]  == RB_ATOM_COMBOPHY_PLL1);
    assert(cmd[9]  == RB_ATOM_ENC_OBJ_INTERNAL_UNIPHY);
    assert(cmd[10] == RB_ATOM_ENC_MODE_HDMI);
    assert(cmd[12] == RB_ATOM_CRTC2);
    assert(cmd[13] == RB_ATOM_DEEPCOLOR_DIS);

    /* 4. Verify DIGX_ENCODER_CONTROL (sub_type=0, payload=12) byte-for-byte */
    assert(rb_hdmi_build_digx_encoder(cmd, 1u, RB_ATOM_ENC_CMD_STREAM_SETUP, 148500u) == RB_HDMI_OK);
    assert(cmd[0] == RB_DMUB_CMD_VBIOS);
    assert(cmd[1] == RB_DMUB_VBIOS_DIGX_ENCODER);
    assert(cmd[3] == RB_HDMI_PAYLOAD_DIGX_ENC);
    assert(cmd[4] == 1u);
    assert(cmd[5] == RB_ATOM_ENC_CMD_STREAM_SETUP);
    assert(cmd[6] == RB_ATOM_ENC_MODE_HDMI);
    assert(cmd[7] == 4u);
    assert((uint32_t)(cmd[8] | (cmd[9] << 8) | (cmd[10] << 16) | (cmd[11] << 24)) == 14850u);
    assert(cmd[12] == RB_ATOM_PANEL_8BPC);

    /* 5. Verify DIG1_TRANSMITTER_CONTROL (sub_type=1, payload=60) byte-for-byte */
    assert(rb_hdmi_build_transmitter(cmd, 1u, RB_ATOM_TX_ACTION_ENABLE, 2u, 148500u) == RB_HDMI_OK);
    assert(cmd[0] == RB_DMUB_CMD_VBIOS);
    assert(cmd[1] == RB_DMUB_VBIOS_DIG1_TRANSMITTER);
    assert(cmd[3] == RB_HDMI_PAYLOAD_TRANSMITTER);
    assert(cmd[4] == 1u);                           /* UNIPHY_B */
    assert(cmd[5] == RB_ATOM_TX_ACTION_ENABLE);
    assert(cmd[6] == RB_ATOM_ENC_MODE_HDMI);
    assert(cmd[7] == 4u);                           /* 4 TMDS lanes */
    assert((uint32_t)(cmd[8] | (cmd[9] << 8) | (cmd[10] << 16) | (cmd[11] << 24)) == 14850u);
    assert(cmd[12] == 2u);                          /* HPD2 (pin_id 2) */
    assert(cmd[13] == 0u);                          /* digfe_sel = 0 */
    assert(cmd[14] == RB_ATOM_CONN_OBJ_HDMI_TYPE_A);
    assert(cmd[15] == 0u);

    /* 6. Verify CEA-861 AVI InfoFrame checksum (hb0+hb1+hb2+sb[0..13] == 0 mod 256) */
    assert(rb_hdmi_build_avi_infoframe(16u, avi) == RB_HDMI_OK);
    assert((avi[0] & 0xFFFFFFu) == 0x0D0282u);
    sum = (avi[0] & 0xFFu) + ((avi[0] >> 8) & 0xFFu) + ((avi[0] >> 16) & 0xFFu);
    for (i = 0; i < 14u; i++) {
        uint32_t dw = avi[1u + (i / 4u)];
        sum += (dw >> ((i % 4u) * 8u)) & 0xFFu;
    }
    assert((sum & 0xFFu) == 0u);
    assert((avi[2] & 0xFFu) == 16u); /* PB4 = sb[4] = VIC 16 */

    /* 7. Verify HDMI_CONTROL word for HDMI 1.4b (<340 MHz) vs HDMI 2.0 (>=340 MHz) */
    assert((rb_hdmi_control_word(148500u) & RB_HDMI_CTRL_SCRAMBLE_EN) == 0u);
    assert((rb_hdmi_control_word(148500u) & RB_HDMI_CTRL_CLK_RATE_1_4) == 0u);
    assert((rb_hdmi_control_word(594000u) & RB_HDMI_CTRL_SCRAMBLE_EN) != 0u);
    assert((rb_hdmi_control_word(594000u) & RB_HDMI_CTRL_CLK_RATE_1_4) != 0u);

    /* 8. Verify DPG1 control & dimensions packing */
    assert(rb_hdmi_dpg_control_word(0) == 0u);
    assert((rb_hdmi_dpg_control_word(1) & RB_DPG_CTRL_EN_BIT) != 0u);
    assert(rb_hdmi_dpg_dimensions_word(1920u, 1080u) == ((1920u << 16) | 1080u));

    /* 9. Verify EDID DTD0 extraction (LG 4K60 594 MHz timing) */
    {
        uint8_t edid[128];
        memset(edid, 0, sizeof(edid));
        /* pixclk = 594000 kHz -> 59400 = 0xE808 */
        edid[54] = 0x08; edid[55] = 0xE8;
        /* ha=3840 (0xF00), hb=560 (0x230) */
        edid[56] = 0x00; edid[57] = 0x30; edid[58] = 0xF2;
        /* va=2160 (0x870), vb=90 (0x05A) */
        edid[59] = 0x70; edid[60] = 0x5A; edid[61] = 0x80;
        /* hfp=176 (0xB0), hsw=88 (0x58), vfp=8, vsw=10 */
        edid[62] = 0xB0; edid[63] = 0x58; edid[64] = 0x8A; edid[65] = 0x00;
        edid[71] = 0x1E; /* digital separate, +H/+V */
        assert(rb_hdmi_mode_from_edid(edid, sizeof(edid), &m) == RB_HDMI_OK);
        assert(m.otg.h_addressable == 3840 && m.otg.h_total == 4400);
        assert(m.otg.v_addressable == 2160 && m.otg.v_total == 2250);
        assert(m.pixclk_khz == 594000 && m.refresh_hz == 60 && m.vic == 97 && m.scdc_required == 1);
    }

    /* 10. Pin exact DCN 3.1.2 Pipe 0->1 HUBP (0xDC), DPP (0x16B), and MPCC (0x20) strides + key bits */
    assert(RB_DW_HUBP1_SURF_CONFIG  - RB_DW_HUBP0_SURF_CONFIG  == RB_HDMI_HUBP_STRIDE);
    assert(RB_DW_HUBP1_HUBPREQ_DEBUG - RB_DW_HUBP0_HUBPREQ_DEBUG == RB_HDMI_HUBP_STRIDE);
    assert(RB_DW_HUBPREQ1_PRI_ADDR_LO - RB_DW_HUBPREQ0_PRI_ADDR_LO == RB_HDMI_HUBP_STRIDE);
    assert(RB_DW_HUBPREQ1_BLANK_OFF0  - RB_DW_HUBPREQ0_BLANK_OFF0  == RB_HDMI_HUBP_STRIDE);
    assert(RB_DW_DPP_TOP1_CONTROL   - RB_DW_DPP_TOP0_CONTROL   == RB_HDMI_DPP_STRIDE);
    assert(RB_DW_CNVC_CFG1_PIX_FMT  - RB_DW_CNVC_CFG0_PIX_FMT  == RB_HDMI_DPP_STRIDE);
    assert(RB_DW_DSCL1_RECOUT_SIZE  - RB_DW_DSCL0_RECOUT_SIZE  == RB_HDMI_DPP_STRIDE);
    assert(RB_DW_DSCL1_MEM_PWR_CTRL - RB_DW_DSCL0_MEM_PWR_CTRL == RB_HDMI_DPP_STRIDE);
    assert(RB_DW_CM1_CONTROL        - RB_DW_CM0_CONTROL        == RB_HDMI_DPP_STRIDE);
    assert(RB_DW_CNVC_CUR1_CONTROL  - RB_DW_CNVC_CUR0_CONTROL  == RB_HDMI_DPP_STRIDE);
    assert(RB_DW3_MPCC1_CONTROL     - RB_DW3_MPCC0_CONTROL     == 0x20u);
    assert(RB_DW3_MPCC1_TOP_GAIN    - RB_DW3_MPCC0_TOP_GAIN    == 0x20u);
    assert(RB_DW3_MPCC1_MEM_PWR_CTRL - RB_DW3_MPCC0_MEM_PWR_CTRL == 0x20u);
    assert(RB_VPG_STATUS_CONFLICT_CLR_BIT == (1u << 4));
    assert(RB_HUBP_CNTL_VTG_SEL_MASK == 0x000000F0u);
    assert((RB_HDMI_VBI_NULL_SEND_BIT | RB_HDMI_VBI_GC_SEND_BIT | RB_HDMI_VBI_GC_CONT_BIT) == 0x31u);

    printf("hdmi: DCN 3.1.2 Pipe 1 DMUB commands, AVI InfoFrame, SCDC, DPG1, EDID & Pipe-0 guard: passed\n");
    return 0;
}
