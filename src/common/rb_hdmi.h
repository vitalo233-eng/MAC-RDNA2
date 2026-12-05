/* SPDX-License-Identifier: MIT */
/*
 * rb_hdmi.h - Stage 7A: DCN 3.1.2 External HDMI-A (Pipe 1 / DIG1 / PHY1)
 * bring-up primitives, DMUB VBIOS command builders, CEA-861 AVI InfoFrame
 * encoder, and Pipe 1 register definitions.
 *
 * Pure freestanding C (zero kernel dependencies, host-tested in hdmi_test.c).
 *
 * Every offset, shift, mask, and DMUB payload layout is verified against
 * Linux v6.6:
 *   - drivers/gpu/drm/amd/include/asic_reg/dcn/dcn_3_1_2_offset.h
 *   - drivers/gpu/drm/amd/include/asic_reg/dcn/dcn_3_1_2_sh_mask.h
 *   - drivers/gpu/drm/amd/include/atomfirmware.h
 *   - drivers/gpu/drm/amd/display/dmub/inc/dmub_cmd.h
 *   - drivers/gpu/drm/amd/display/dc/bios/command_table2.c
 *   - drivers/gpu/drm/amd/display/dc/dcn30/dcn30_dio_stream_encoder.c
 *   - drivers/gpu/drm/amd/display/dc/dcn30/dcn30_vpg.c
 *   - drivers/gpu/drm/amd/display/dc/dcn20/dcn20_opp.c
 *   - drivers/gpu/drm/amd/display/dc/dcn10/dcn10_link_encoder.c
 *
 * Safety invariant: Pipe 0 (eDP panel: OTG0, DIG0, PHY0, DOMAIN0, HUBP0) is
 * explicitly refused by every builder and validator in this file.
 */
#ifndef RB_HDMI_H
#define RB_HDMI_H

#include <stdint.h>
#include <stddef.h>
#include "rb_dmub.h"
#include "rb_otgprog.h"

#ifdef __cplusplus
extern "C" {
#endif

/* DMU IP Discovery segment bases on Rembrandt (DCN 3.1.2 / DMU 3.1.3). */
#define RB_HDMI_SEG1_BASE                   0x00c0u
#define RB_HDMI_SEG2_BASE                   0x34c0u
#define RB_HDMI_SEG3_BASE                   0x9000u

/* DCCG registers (BASE_IDX 1 -> RB_HDMI_SEG1_BASE = 0x00c0). */
#define RB_DW1_PHYPLLA_PIXCLK_RESYNC        0x0040u
#define RB_DW1_PHYPLLB_PIXCLK_RESYNC        0x0041u
#define RB_DW1_DISPCLK_FREQ_CHANGE_CNTL     0x0071u
#define RB_DW1_OTG0_PIXEL_RATE_CNTL         0x0080u
#define RB_DW1_OTG1_PIXEL_RATE_CNTL         0x0084u
#define RB_DW1_DP_DTO1_PHASE                0x0085u
#define RB_DW1_DP_DTO1_MODULO               0x0086u
#define RB_DW1_DPPCLK0_DTO_PARAM            0x0099u
#define RB_DW1_DPPCLK1_DTO_PARAM            0x009au
#define RB_DW1_DPPCLK_DTO_CTRL              0x00b6u
#define RB_OTG_PRATE_DTBCLK_EN_BIT          (1u << 3)
#define RB_OTG_PRATE_DP_DTO_EN_BIT          (1u << 4)
#define RB_OTG_PRATE_DP_DTO_STAT_BIT        (1u << 7)
#define RB_OTG_PRATE_DTO_SRC_MASK           (3u << 12)
#define RB_PHYPLL_RESYNC_DEEPCOLOR_MASK     (3u << 4)
#define RB_PHYPLL_RESYNC_DBL_RATE_BIT       (1u << 9)
#define RB_HDMI_DPREFCLK_HZ                 600000000u

/* VBIOSSMC mailbox dwords inside 512 KB BAR5 (MP1_SMN_C2PMSG_67/83/91). */
#define RB_DW_VBIOSSMC_MSG                  0x16283u
#define RB_DW_VBIOSSMC_ARG                  0x16293u
#define RB_DW_VBIOSSMC_RESP                 0x1629bu

/* DMUB CLK_MGR notification command (type 0x49, sub 0, payload 16). */
#define RB_DMUB_CMD_CLK_MGR                 0x49u
#define RB_DMUB_CLK_MGR_PAYLOAD             16u

/* DMUB VBIOS command sub-types (dmub_cmd.h: enum dmub_cmd_vbios_type). */
#define RB_DMUB_VBIOS_DIGX_ENCODER          0u
#define RB_DMUB_VBIOS_DIG1_TRANSMITTER      1u
#define RB_DMUB_VBIOS_SET_PIXEL_CLOCK       2u
#define RB_DMUB_VBIOS_DOMAIN_CONTROL        28u

/* Payload sizes (sizeof(cmd) - sizeof(dmub_cmd_header)). */
#define RB_HDMI_PAYLOAD_DIGX_ENC            12u  /* dig_encoder_stream_setup_parameters_v1_5 */
#define RB_HDMI_PAYLOAD_SET_PCLK            16u  /* set_pixel_clock_parameter_v1_7           */
#define RB_HDMI_PAYLOAD_TRANSMITTER         60u  /* dmub_dig_transmitter_control_data_v1_7   */

/* ATOM constants (atomfirmware.h). */
#define RB_ATOM_CRTC1                       0u   /* OTG0 (panel — REFUSED) */
#define RB_ATOM_CRTC2                       1u   /* OTG1 (external HDMI)   */
#define RB_ATOM_COMBOPHY_PLL1               21u  /* UNIPHY_B PLL           */
#define RB_ATOM_ENC_OBJ_INTERNAL_UNIPHY     0x1Eu
#define RB_ATOM_CONN_OBJ_HDMI_TYPE_A        0x0Cu
#define RB_ATOM_ENC_MODE_HDMI               3u   /* ATOM_ENCODER_MODE_HDMI */
#define RB_ATOM_ENC_CMD_DISABLE_DIG         0u
#define RB_ATOM_ENC_CMD_ENABLE_DIG          1u
#define RB_ATOM_ENC_CMD_STREAM_SETUP        0x0Fu
#define RB_ATOM_TX_ACTION_DISABLE           0u
#define RB_ATOM_TX_ACTION_ENABLE            1u
#define RB_ATOM_PANEL_8BPC                  2u   /* PANEL_8BIT_PER_COLOR   */
#define RB_ATOM_DEEPCOLOR_DIS               0u   /* 8 bpc / 24 bpp         */

/* Rembrandt IdeaPad HDMI_TYPE_A wiring (confirmed from VFCT DisplayObjectInfo path 1). */
#define RB_HDMI_DEFAULT_PIPE                1u   /* OTG1 / OPP1 / HUBP1 / DOMAIN1 */
#define RB_HDMI_DEFAULT_DIG                 1u   /* DIG1 (DIGB, one-hot 0x2)      */
#define RB_HDMI_DEFAULT_PHY                 1u   /* UNIPHY_B / RDPCSTX1           */
#define RB_HDMI_DEFAULT_HPD_INST            1u   /* HPD1                          */
#define RB_HDMI_DEFAULT_HPD_SEL             2u   /* ATOM HPD2 = pin_id 2          */
#define RB_HDMI_DEFAULT_DDC_IDX             1u   /* DDC2 (i2c_id 0x91)            */

/* HDMI 2.0 SCDC (Status and Control Data Channel) I2C slave & registers. */
#define RB_HDMI_SCDC_I2C_ADDR_7BIT          0x54u
#define RB_HDMI_SCDC_TMDS_CONFIG            0x20u
#define RB_HDMI_SCDC_SCRAMBLE_EN            (1u << 0)
#define RB_HDMI_SCDC_CLOCK_RATIO_40         (1u << 1)
#define RB_HDMI_20_SCRAMBLE_KHZ             340000u

/* =========================================================================
 * DCN 3.1.2 Pipe 1 Register Offsets (all BASE_IDX 2 unless noted SEG3).
 * Verified against third_party/linux-ref/dcn_3_1_2_offset.h.
 * ========================================================================= */
/* Domain 1 Power Gating (BASE_IDX 2). */
#define RB_DW_DOMAIN1_PG_CONFIG             0x0082u
#define RB_DW_DOMAIN1_PG_STATUS             0x0083u

/* VTG0/1, OTG0/1, ODM0/1, DCHUBBUB DET & DCC Return Path (BASE_IDX 2). */
#define RB_DW_DCHUBBUB_RET_DCC_CFG0_0       0x04b0u
#define RB_DW_DCHUBBUB_RET_DCC_CFG0_1       0x04b1u
#define RB_DW_DCHUBBUB_RET_DCC_CFG2_0       0x04b4u
#define RB_DW_DCHUBBUB_RET_DCC_CFG2_1       0x04b5u
#define RB_DW_DCHUBBUB_COMPBUF_CTRL         0x04cbu
#define RB_DW_DCHUBBUB_DET0_CTRL            0x04ccu
#define RB_DW_DCHUBBUB_DET1_CTRL            0x04cdu
#define RB_DW_DCHUBBUB_WM_CHANGE_CNTL       0x0522u
#define RB_DW_VTG0_CONTROL                  0x052du
#define RB_DW_VTG1_CONTROL                  0x052eu
#define RB_DW_DCN_VM_FAULT_STATUS           0x05ccu
#define RB_DW_ODM0_INPUT_GLOBAL_CTL         0x1acau
#define RB_DW_ODM0_DATA_SRC_SEL             0x1acbu
#define RB_DW_ODM0_DATA_FMT_CTL             0x1accu
#define RB_DW_ODM0_BYTES_PER_PIXEL          0x1acdu
#define RB_DW_ODM0_WIDTH_CNTL               0x1aceu
#define RB_DW_ODM0_MEM_CONFIG               0x1ad0u
#define RB_DW_ODM1_INPUT_GLOBAL_CTL         0x1adau
#define RB_DW_ODM1_DATA_SRC_SEL             0x1adbu
#define RB_DW_ODM1_DATA_FMT_CTL             0x1adcu
#define RB_DW_ODM1_BYTES_PER_PIXEL          0x1addu
#define RB_DW_ODM1_WIDTH_CNTL               0x1adeu
#define RB_DW_ODM1_INPUT_CLK_CNTL           0x1adfu
#define RB_DW_ODM1_MEM_CONFIG               0x1ae0u
#define RB_DW_OTG0_PIXEL_DATA_READBACK0     0x1b47u
#define RB_DW_OTG0_VSTARTUP_PARAM           0x1b87u
#define RB_DW_OTG0_VUPDATE_PARAM            0x1b88u
#define RB_DW_OTG0_VREADY_PARAM             0x1b89u
#define RB_DW_OTG0_VUPDATE_KEEPOUT          0x1b8fu
#define RB_DW_OTG1_H_TOTAL                  0x1baau
#define RB_DW_OTG1_V_TOTAL                  0x1bafu
#define RB_DW_OTG1_CONTROL                  0x1bc1u
#define RB_DW_OTG1_PIXEL_DATA_READBACK0     0x1bc7u
#define RB_DW_OTG1_STATUS                   0x1bc9u
#define RB_DW_OTG1_FRAME_COUNT              0x1bccu
#define RB_DW_OTG1_DOUBLE_BUFFER_CNTL       0x1bdbu
#define RB_DW_OTG1_MASTER_EN                0x1bdcu
#define RB_DW_OTG1_MASTER_UPDATE_MODE       0x1c05u
#define RB_DW_OTG1_CLOCK_CONTROL            0x1c06u
#define RB_DW_OTG1_VSTARTUP_PARAM           0x1c07u
#define RB_DW_OTG1_VUPDATE_PARAM            0x1c08u
#define RB_DW_OTG1_VREADY_PARAM             0x1c09u
#define RB_DW_OTG1_GLOBAL_SYNC_STATUS       0x1c0au
#define RB_DW_OTG1_MASTER_UPDATE_LOCK       0x1c0bu
#define RB_DW_OTG1_VUPDATE_KEEPOUT          0x1c0fu
#define RB_DW_OTG1_GLOBAL_CONTROL2          0x1c12u

/* OPP0/1, OPPBUF0/1, FMT0/1, DPG1 (BASE_IDX 2). */
#define RB_DW_FMT0_CLAMP_R                  0x183cu
#define RB_DW_FMT0_CONTROL                  0x1840u
#define RB_DW_FMT0_CLAMP_CNTL               0x1845u
#define RB_DW_OPPBUF0_CONTROL               0x1884u
#define RB_DW_OPPBUF0_CONTROL1              0x1889u
#define RB_DW_OPP_PIPE0_CONTROL             0x188cu
#define RB_DW_FMT1_CLAMP_R                  0x1896u
#define RB_DW_FMT1_DYNAMIC_EXP_CNTL         0x1899u
#define RB_DW_FMT1_CONTROL                  0x189au
#define RB_DW_FMT1_BIT_DEPTH_CNTL           0x189bu
#define RB_DW_FMT1_CLAMP_CNTL               0x189fu
#define RB_DW_DPG1_CONTROL                  0x18aeu
#define RB_DW_DPG1_DIMENSIONS               0x18b0u
#define RB_DW_DPG1_COLOUR_R_CR              0x18b1u
#define RB_DW_DPG1_COLOUR_G_Y               0x18b2u
#define RB_DW_DPG1_COLOUR_B_CB              0x18b3u
#define RB_DW_OPPBUF1_CONTROL               0x18deu
#define RB_DW_OPPBUF1_CONTROL1              0x18e3u
#define RB_DW_OPP_PIPE1_CONTROL             0x18e6u
#define RB_HDMI_FMT_STRIDE                  0x005Au
#define RB_DW_HUBPREQ0_SURF_INUSE           0x0621u
#define RB_DW_HUBPREQ0_MEM_PWR_STATUS       0x0660u
#define RB_DW_HUBPRET0_MEM_PWR_STATUS       0x066eu
#define RB_DW_HUBPREQ1_SURF_INUSE           0x06fdu
#define RB_DW_HUBPREQ1_MEM_PWR_STATUS       0x073cu
#define RB_DW_HUBPRET1_MEM_PWR_STATUS       0x074au

/* VPG1 (Video Packet Generator 1 — HDMI InfoFrames, BASE_IDX 2). */
#define RB_DW_VPG1_ACCESS_CTRL              0x2168u
#define RB_DW_VPG1_PACKET_DATA              0x2169u
#define RB_DW_VPG1_FRAME_UPDATE_CTRL        0x216au
#define RB_DW_VPG1_IMMED_UPDATE_CTRL        0x216bu
#define RB_DW_VPG1_GENERIC_STATUS           0x216cu
#define RB_DW_VPG1_MEM_PWR                  0x216du
#define RB_VPG_MEM_PWR_LS_DIS_BIT           (1u << 0)
#define RB_VPG_MEM_PWR_LS_FORCE_BIT         (1u << 4)
#define RB_OTG_CNTL_OUT_MUX_MASK            0x00300000u

/* DIG1 Front-End, HDMI Engine & Back-End (BASE_IDX 2). */
#define RB_DW_PHYBSYMCLK_CLOCK_CNTL         0x0053u
#define RB_DW_DIO_LINKA_CNTL                0x1f04u
#define RB_DW_DIO_LINKB_CNTL                0x1f05u
#define RB_DW_DIG1_FE_CNTL                  0x218bu
#define RB_DW_DIG1_CLOCK_PATTERN            0x218eu
#define RB_DW_DIG1_HDMI_CONTROL             0x2193u
#define RB_DW_DIG1_HDMI_VBI_PKT_CNTL        0x2197u
#define RB_DW_DIG1_HDMI_INFOFRAME0          0x2198u
#define RB_DW_DIG1_HDMI_INFOFRAME1          0x2199u
#define RB_DW_DIG1_HDMI_GENERIC_CNTL0       0x219au
#define RB_DW_DIG1_HDMI_GC                  0x219du
#define RB_DW_DIG1_HDMI_GENERIC_CNTL1       0x219eu
#define RB_DW_DIG1_HDMI_DB_CONTROL          0x21a6u
#define RB_DW_DIG1_AFMT_CNTL                0x21afu
#define RB_DW_DIG1_BE_CNTL                  0x21b0u
#define RB_DW_DIG1_BE_EN_CNTL               0x21b1u
#define RB_DW_DIG1_TMDS_CNTL                0x21d7u
#define RB_DW_DIG1_TMDS_CTL_BITS            0x21deu

/* HUBP0 / HUBP1 surface mirror registers (BASE_IDX 2, verified stride 0xDC in dcn_3_1_2_offset.h). */
#define RB_HDMI_HUBP_STRIDE                 0x00DCu
#define RB_DW_HUBP0_SURF_CONFIG             0x05e5u
#define RB_DW_HUBP0_ADDR_CONFIG             0x05e6u
#define RB_DW_HUBP0_TILING_CONFIG           0x05e7u
#define RB_DW_HUBP0_PRI_VP_START            0x05e9u
#define RB_DW_HUBP0_PRI_VP_DIM              0x05eau
#define RB_DW_HUBP0_REQ_SIZE_CFG            0x05f1u
#define RB_DW_HUBP0_REQ_SIZE_CFG_C          0x05f2u
#define RB_DW_HUBP0_DCHUBP_CNTL             0x05f3u
#define RB_DW_HUBP0_CLK_CNTL                0x05f4u
#define RB_DW_HUBP0_VMPG_CONFIG             0x05f5u
#define RB_DW_HUBP0_HUBPREQ_DEBUG_DB        0x05f6u
#define RB_DW_HUBP0_HUBPREQ_DEBUG           0x05f7u
#define RB_DW_HUBPRET0_CONTROL              0x066cu
#define RB_DW_HUBPRET0_MEM_PWR_CTRL         0x066du
#define RB_DW_HUBPREQ0_SURF_PITCH           0x0607u
#define RB_DW_HUBPREQ0_VMID_SET0            0x0609u
#define RB_DW_HUBPREQ0_PRI_ADDR_LO          0x060au
#define RB_DW_HUBPREQ0_PRI_ADDR_HI          0x060bu
#define RB_DW_HUBPREQ0_SURF_CNTL            0x061au
#define RB_DW_HUBPREQ0_FLIP_CNTL            0x061bu
#define RB_DW_HUBPREQ0_FLIP_CNTL2           0x061cu
#define RB_DW_HUBPREQ0_TTU_QOS_WM           0x062au  /* 0x062a..0x0636: TTU + VM_SYSTEM_APERTURE */
#define RB_DW_HUBPREQ0_VM_APT_HI            0x0636u
#define RB_DW_HUBPREQ0_VM_MX_L1_TLB         0x0643u
#define RB_DW_HUBPREQ0_BLANK_OFF0           0x0644u
#define RB_DW_HUBPREQ0_BLANK_OFF1           0x0645u
#define RB_DW_HUBPREQ0_DST_DIM              0x0646u
#define RB_DW_HUBPREQ0_DST_AFTER_SCL        0x0647u
#define RB_DW_HUBPREQ0_PREFETCH_FIRST       0x0648u  /* 0x0648..0x065f: DLG/RQ/NOM/MEM_PWR */
#define RB_DW_HUBPREQ0_MEM_PWR_CTRL         0x065fu
#define RB_DW_HUBPREQ0_VBLANK5_FIRST        0x0663u  /* 0x0663..0x0668: VBLANK5-6 + FLIP3-6 */
#define RB_DW_HUBPREQ0_FLIP6_LAST           0x0668u

#define RB_DW_HUBP1_SURF_CONFIG             0x06c1u
#define RB_DW_HUBP1_ADDR_CONFIG             0x06c2u
#define RB_DW_HUBP1_TILING_CONFIG           0x06c3u
#define RB_DW_HUBP1_PRI_VP_START            0x06c5u
#define RB_DW_HUBP1_PRI_VP_DIM              0x06c6u
#define RB_DW_HUBP1_DCHUBP_CNTL             0x06cfu
#define RB_DW_HUBP1_CLK_CNTL                0x06d0u
#define RB_DW_HUBP1_HUBPREQ_DEBUG_DB        0x06d2u
#define RB_DW_HUBP1_HUBPREQ_DEBUG           0x06d3u
#define RB_DW_HUBPRET1_CONTROL              0x0748u
#define RB_DW_HUBPRET1_MEM_PWR_CTRL         0x0749u
#define RB_DW_HUBPREQ1_FLIP_CNTL            0x06f7u
#define RB_DW_HUBPREQ1_SURF_PITCH           0x06e3u
#define RB_DW_HUBPREQ1_PRI_ADDR_LO          0x06e6u
#define RB_DW_HUBPREQ1_PRI_ADDR_HI          0x06e7u
#define RB_DW_HUBPREQ1_SURF_CNTL            0x06f6u
#define RB_DW_HUBPREQ1_BLANK_OFF0           0x0720u
#define RB_DW_HUBPREQ1_BLANK_OFF1           0x0721u
#define RB_DW_HUBPREQ1_DST_DIM              0x0722u
#define RB_DW_HUBPREQ1_DST_AFTER_SCL        0x0723u

/* Pipe 1 Hardware Cursor mirror registers (BASE_IDX 2, verified stride 0xDC from CUR0). */
#define RB_DW_HUBPREQ1_CUR_SETTINGS         0x0738u
#define RB_DW_CUR1_CONTROL                  0x0754u
#define RB_DW_CUR1_ADDR_LO                  0x0755u
#define RB_DW_CUR1_ADDR_HI                  0x0756u
#define RB_DW_CUR1_SIZE                     0x0757u
#define RB_DW_CUR1_POSITION                 0x0758u
#define RB_DW_CUR1_HOT_SPOT                 0x0759u
#define RB_DW_CUR1_DST_OFFSET               0x075bu

/* DPP0 / DPP1 (CNVC + DSCL + CM) registers (BASE_IDX 2, verified stride 0x16B in dcn_3_1_2_offset.h). */
#define RB_HDMI_DPP_STRIDE                  0x016Bu
#define RB_DW_DPP_TOP0_CONTROL              0x0cc5u
#define RB_DW_CNVC_CFG0_PIX_FMT             0x0ccfu
#define RB_DW_CNVC_CFG0_FORMAT_CNTL         0x0cd0u
#define RB_DW_CNVC_CFG0_FP_SCALE_R          0x0cd4u
#define RB_DW_CNVC_CFG0_FP_SCALE_B          0x0cd6u
#define RB_DW_CNVC_CFG0_PRE_DEALPHA         0x0cdeu
#define RB_DW_CNVC_CFG0_PRE_REALPHA         0x0ceeu
#define RB_DW_CNVC_CUR0_CONTROL             0x0cf1u
#define RB_DW_DSCL0_SCL_MODE                0x0cfbu
#define RB_DW_DSCL0_DSCL_AUTOCAL            0x0d0cu
#define RB_DW_DSCL0_OTG_H_BLANK             0x0d0fu
#define RB_DW_DSCL0_OTG_V_BLANK             0x0d10u
#define RB_DW_DSCL0_RECOUT_START            0x0d11u
#define RB_DW_DSCL0_RECOUT_SIZE             0x0d12u
#define RB_DW_DSCL0_MPC_SIZE                0x0d13u
#define RB_DW_DSCL0_LB_DATA_FMT             0x0d14u
#define RB_DW_DSCL0_LB_MEMORY_CTRL          0x0d15u
#define RB_DW_DSCL0_MEM_PWR_CTRL            0x0d17u
#define RB_DW_DSCL0_OBUF_CTRL               0x0d19u
#define RB_DW_DSCL0_OBUF_MEM_PWR            0x0d1au
#define RB_DW_CM0_CONTROL                   0x0d20u
#define RB_DW_CM0_POST_CSC_CTRL             0x0d21u
#define RB_DW_CM0_GAMUT_REMAP_CTRL          0x0d2eu
#define RB_DW_CM0_GAMCOR_CTRL               0x0d3du
#define RB_DW_CM0_HDR_MULT_COEF             0x0dd1u
#define RB_DW_CM0_MEM_PWR_CTRL              0x0dd2u
#define RB_DW_CM0_DEALPHA                   0x0dd5u
#define RB_DW_CM0_SHAPER_CTRL               0x0dd7u
#define RB_DW_CM0_3DLUT_MODE                0x0e10u

#define RB_DW_DPP_TOP1_CONTROL              0x0e30u
#define RB_DW_CNVC_CFG1_PIX_FMT             0x0e3au
#define RB_DW_CNVC_CFG1_FORMAT_CNTL         0x0e3bu
#define RB_DW_CNVC_CFG1_PRE_DEALPHA         0x0e49u
#define RB_DW_CNVC_CUR1_CONTROL             0x0e5cu
#define RB_DW_DSCL1_SCL_MODE                0x0e66u
#define RB_DW_DSCL1_DSCL_AUTOCAL            0x0e77u
#define RB_DW_DSCL1_OTG_H_BLANK             0x0e7au
#define RB_DW_DSCL1_OTG_V_BLANK             0x0e7bu
#define RB_DW_DSCL1_RECOUT_START            0x0e7cu
#define RB_DW_DSCL1_RECOUT_SIZE             0x0e7du
#define RB_DW_DSCL1_MPC_SIZE                0x0e7eu
#define RB_DW_DSCL1_LB_DATA_FMT             0x0e7fu
#define RB_DW_DSCL1_LB_MEMORY_CTRL          0x0e80u
#define RB_DW_DSCL1_MEM_PWR_CTRL            0x0e82u
#define RB_DW_DSCL1_OBUF_CTRL               0x0e84u
#define RB_DW_DSCL1_OBUF_MEM_PWR            0x0e85u
#define RB_DW_CM1_CONTROL                   0x0e8bu

#define RB_DSCL_MODE_BYPASS                 6u  /* DSCL_MODE_DSCL_BYPASS */

/* MPCC0 / MPCC1 / MPC_OUT1_MUX (BASE_IDX 3 -> RB_HDMI_SEG3_BASE = 0x9000). */
#define RB_DW3_MPCC0_CONTROL                0x0003u
#define RB_DW3_MPCC0_TOP_GAIN               0x0006u
#define RB_DW3_MPCC0_BOT_GAIN_IN            0x0007u
#define RB_DW3_MPCC0_BOT_GAIN_OUT           0x0008u
#define RB_DW3_MPCC0_BG_R                   0x0009u
#define RB_DW3_MPCC0_BG_G                   0x000au
#define RB_DW3_MPCC0_BG_B                   0x000bu
#define RB_DW3_MPCC0_MEM_PWR_CTRL           0x000cu
#define RB_DW3_MPCC0_STATUS                 0x000du
#define RB_DW3_MPCC1_TOP_SEL                0x0020u
#define RB_DW3_MPCC1_BOT_SEL                0x0021u
#define RB_DW3_MPCC1_OPP_ID                 0x0022u
#define RB_DW3_MPCC1_CONTROL                0x0023u
#define RB_DW3_MPCC1_UPDATE_LOCK_SEL        0x0025u
#define RB_DW3_MPCC1_TOP_GAIN               0x0026u
#define RB_DW3_MPCC1_BOT_GAIN_IN            0x0027u
#define RB_DW3_MPCC1_BOT_GAIN_OUT           0x0028u
#define RB_DW3_MPCC1_BG_R                   0x0029u
#define RB_DW3_MPCC1_BG_G                   0x002au
#define RB_DW3_MPCC1_BG_B                   0x002bu
#define RB_DW3_MPCC1_MEM_PWR_CTRL           0x002cu
#define RB_DW3_MPCC1_STATUS                 0x002du
#define RB_DW3_MPCC_OGAM0_CONTROL           0x0100u
#define RB_DW3_MPCC_OGAM1_CONTROL           0x0180u
#define RB_DW3_MPC_OUT0_MUX                 0x0580u
#define RB_DW3_MPC_OUT0_DENORM_CNTL         0x0581u
#define RB_DW3_MPC_OUT0_DENORM_CLAMP_G      0x0582u
#define RB_DW3_MPC_OUT0_DENORM_CLAMP_B      0x0583u
#define RB_DW3_MPC_OUT1_MUX                 0x0584u
#define RB_DW3_MPC_OUT1_DENORM_CNTL         0x0585u
#define RB_DW3_MPC_OUT1_DENORM_CLAMP_G      0x0586u
#define RB_DW3_MPC_OUT1_DENORM_CLAMP_B      0x0587u
#define RB_DW3_MPC_OUT1_CSC_MODE            0x05aeu

/* Key bitfields (dcn_3_1_2_sh_mask.h). */
#define RB_HUBP_CNTL_BLANK_EN_BIT           (1u << 0)
#define RB_HUBP_CNTL_SOFT_RESET_BIT         (1u << 2)
#define RB_HUBP_CNTL_VTG_SEL_SHIFT          4u
#define RB_HUBP_CNTL_VTG_SEL_MASK           0x000000F0u
#define RB_VPG_STATUS_CONFLICT_CLR_BIT      (1u << 4)
#define RB_HDMI_VBI_NULL_SEND_BIT           (1u << 0)
#define RB_HDMI_VBI_GC_SEND_BIT             (1u << 4)
#define RB_HDMI_VBI_GC_CONT_BIT             (1u << 5)
#define RB_DIG_FE_SRC_SEL_MASK              0x00000007u
#define RB_DIG_FE_START_BIT                 (1u << 10)
#define RB_DIG_FE_SYMCLK_ON_BIT             (1u << 24)
#define RB_DIG_FE_TMDS_ENC_MASK             (1u << 28)
#define RB_DIG_FE_TMDS_FMT_MASK             0xC0000000u

#define RB_DIG_BE_FE_SEL_SHIFT              8u
#define RB_DIG_BE_FE_SEL_MASK               0x00007F00u
#define RB_DIG_BE_MODE_SHIFT                16u
#define RB_DIG_BE_MODE_MASK                 0x00070000u
#define RB_DIG_BE_HPD_SHIFT                 28u
#define RB_DIG_BE_HPD_MASK                  0x70000000u
#define RB_DIG_BE_EN_BIT                    (1u << 0)
#define RB_DIG_BE_SYMCLK_ON_BIT             (1u << 8)

#define RB_HDMI_CTRL_KEEPOUT_MODE           (1u << 0)
#define RB_HDMI_CTRL_SCRAMBLE_EN            (1u << 1)
#define RB_HDMI_CTRL_CLK_RATE_1_4           (1u << 2)
#define RB_HDMI_CTRL_NO_EXTRA_NULL          (1u << 3)
#define RB_HDMI_CTRL_PKT_GEN_V1             (1u << 4)
#define RB_HDMI_CTRL_DEEP_COLOR_EN          (1u << 24)
#define RB_HDMI_CTRL_DEEP_COLOR_MASK        0x30000000u

#define RB_HDMI_DB_DISABLE_BIT              (1u << 12)
#define RB_AFMT_AUDIO_CLK_EN_BIT            (1u << 0)
#define RB_HDMI_GEN0_SEND_BIT               (1u << 0)
#define RB_HDMI_GEN0_CONT_BIT               (1u << 1)
#define RB_OPP_PIPE_CLK_EN_BIT              (1u << 0)

/* DPG1_DPG_CONTROL fields (dcn_3_1_2_sh_mask.h + dcn20_opp.c). */
#define RB_DPG_CTRL_EN_BIT                  (1u << 0)
#define RB_DPG_CTRL_MODE_SHIFT              4u  /* 0=RGB color squares, 3=vert bars */
#define RB_DPG_CTRL_DYN_RANGE_SHIFT         8u  /* 0=VESA, 1=CEA */
#define RB_DPG_CTRL_BIT_DEPTH_SHIFT         12u /* 1=8bpc */
#define RB_DPG_CTRL_VRES_SHIFT              16u
#define RB_DPG_CTRL_HRES_SHIFT              20u

/* Refusal / status codes for HDMI Pipe 1 bring-up. */
enum rb_hdmi_err {
    RB_HDMI_OK              = 0,
    RB_HDMI_E_DISARMED      = 1,  /* -rbgpufbhdmi absent                 */
    RB_HDMI_E_PANEL         = 2,  /* pipe/dig/phy == 0 (eDP panel)       */
    RB_HDMI_E_ARGS          = 3,  /* NULL pointer or out-of-range arg    */
    RB_HDMI_E_NO_HPD        = 4,  /* HDMI HPD1 not connected             */
    RB_HDMI_E_NO_REGS       = 5,  /* BAR5 mapping missing or too short   */
    RB_HDMI_E_NO_DMUB       = 6,  /* DMCUB inbox1 unavailable            */
    RB_HDMI_E_DMUB_FAIL     = 7,  /* DMUB command push timed out/failed  */
    RB_HDMI_E_OTG_PLAN      = 8,  /* OTG timing plan refused             */
    RB_HDMI_E_OTG_STILL     = 9,  /* OTG1 frame counter did not advance  */
    RB_HDMI_E_SCDC_FAIL     = 10, /* HDMI 2.0 SCDC I2C write failed      */
    RB_HDMI_E_NO_SEG3       = 11  /* BAR5 too small for SEG3 MPCC mirror */
};

/* Runtime HDMI mode selector (RBFBExtHdmiMode property). */
enum rb_hdmi_run_mode {
    RB_HDMI_RUN_OFF         = 0,
    RB_HDMI_RUN_TEST_1080P  = 1,  /* 1920x1080@60 DPG1 hardware color bars */
    RB_HDMI_RUN_MIRROR_1080 = 2,  /* 1920x1080@60 HUBP1+MPCC1 eDP mirror   */
    RB_HDMI_RUN_TEST_4K30   = 3,  /* 3840x2160@30 DPG1 color bars (297MHz) */
    RB_HDMI_RUN_TEST_4K60   = 4,  /* 3840x2160@60 DPG1 color bars (594MHz) */
    RB_HDMI_RUN_MIRROR_4K30 = 5,  /* 3840x2160@30 HUBP1+MPCC1 eDP mirror   */
    RB_HDMI_RUN_MPCC_BG     = 6   /* 1920x1080@60 MPCC1 solid red BG test  */
};

/* Complete HDMI display timing + CEA-861 metadata. */
struct rb_hdmi_mode {
    struct rb_otgprog_mode otg;
    uint32_t pixclk_khz;
    uint32_t refresh_hz;
    uint8_t  vic;           /* CEA-861 Video Identification Code (e.g. 16=1080p60) */
    uint8_t  scdc_required; /* 1 if pixclk_khz >= 340000 (HDMI 2.0 scrambling)     */
};

struct rb_hdmi_global_sync {
    uint32_t vstartup_start;
    uint32_t vupdate_offset;
    uint32_t vupdate_width;
    uint32_t vready_offset;
};

/* Standard CEA-861 VIC 16: 1920x1080 @ 60.000 Hz (148.500 MHz, HDMI 1.4b). */
static inline void rb_hdmi_mode_1080p60(struct rb_hdmi_mode *m)
{
    if (!m) { return; }
    m->otg.h_addressable   = 1920u;
    m->otg.h_front_porch   = 88u;
    m->otg.h_sync_width    = 44u;
    m->otg.h_total         = 2200u;
    m->otg.v_addressable   = 1080u;
    m->otg.v_front_porch   = 4u;
    m->otg.v_sync_width    = 5u;
    m->otg.v_total         = 1125u;
    m->otg.h_sync_positive = 1u;
    m->otg.v_sync_positive = 1u;
    m->pixclk_khz          = 148500u;
    m->refresh_hz          = 60u;
    m->vic                 = 16u;
    m->scdc_required       = 0u;
}

/* Standard CEA-861 VIC 4: 1280x720 @ 60.000 Hz (74.250 MHz). */
static inline void rb_hdmi_mode_720p60(struct rb_hdmi_mode *m)
{
    if (!m) { return; }
    m->otg.h_addressable   = 1280u;
    m->otg.h_front_porch   = 110u;
    m->otg.h_sync_width    = 40u;
    m->otg.h_total         = 1650u;
    m->otg.v_addressable   = 720u;
    m->otg.v_front_porch   = 5u;
    m->otg.v_sync_width    = 5u;
    m->otg.v_total         = 750u;
    m->otg.h_sync_positive = 1u;
    m->otg.v_sync_positive = 1u;
    m->pixclk_khz          = 74250u;
    m->refresh_hz          = 60u;
    m->vic                 = 4u;
    m->scdc_required       = 0u;
}

/* Standard CEA-861 VIC 95: 3840x2160 @ 30.000 Hz (297.000 MHz, HDMI 1.4b). */
static inline void rb_hdmi_mode_4k30(struct rb_hdmi_mode *m)
{
    if (!m) { return; }
    m->otg.h_addressable   = 3840u;
    m->otg.h_front_porch   = 176u;
    m->otg.h_sync_width    = 88u;
    m->otg.h_total         = 4400u;
    m->otg.v_addressable   = 2160u;
    m->otg.v_front_porch   = 8u;
    m->otg.v_sync_width    = 10u;
    m->otg.v_total         = 2250u;
    m->otg.h_sync_positive = 1u;
    m->otg.v_sync_positive = 1u;
    m->pixclk_khz          = 297000u;
    m->refresh_hz          = 30u;
    m->vic                 = 95u;
    m->scdc_required       = 0u;
}

/* Standard CEA-861 VIC 97: 3840x2160 @ 60.000 Hz (594.000 MHz, HDMI 2.0 SCDC). */
static inline void rb_hdmi_mode_4k60(struct rb_hdmi_mode *m)
{
    if (!m) { return; }
    rb_hdmi_mode_4k30(m);
    m->pixclk_khz    = 594000u;
    m->refresh_hz    = 60u;
    m->vic           = 97u;
    m->scdc_required = 1u;
}

/* Extract full DTD0 timing from a validated 128-byte EDID block. */
static inline int rb_hdmi_mode_from_edid(const uint8_t *edid, size_t len,
                                         struct rb_hdmi_mode *m)
{
    uint32_t pix10, ha, hb, hfp, hsw, va, vb, vfp, vsw, flags;
    uint64_t hz;
    if (!edid || !m || len < 128u) { return RB_HDMI_E_ARGS; }
    pix10 = (uint32_t)edid[54] | ((uint32_t)edid[55] << 8);
    if (pix10 == 0u) { return RB_HDMI_E_ARGS; }

    ha  = (uint32_t)edid[56] | (((uint32_t)(edid[58] & 0xF0u)) << 4);
    hb  = (uint32_t)edid[57] | (((uint32_t)(edid[58] & 0x0Fu)) << 8);
    va  = (uint32_t)edid[59] | (((uint32_t)(edid[61] & 0xF0u)) << 4);
    vb  = (uint32_t)edid[60] | (((uint32_t)(edid[61] & 0x0Fu)) << 8);
    hfp = (uint32_t)edid[62] | (((uint32_t)((edid[65] >> 6) & 0x03u)) << 8);
    hsw = (uint32_t)edid[63] | (((uint32_t)((edid[65] >> 4) & 0x03u)) << 8);
    vfp = (uint32_t)((edid[64] >> 4) & 0x0Fu) | (((uint32_t)((edid[65] >> 2) & 0x03u)) << 4);
    vsw = (uint32_t)(edid[64] & 0x0Fu) | (((uint32_t)(edid[65] & 0x03u)) << 4);
    flags = edid[71];

    if (ha == 0u || va == 0u || hb == 0u || vb == 0u || hsw == 0u || vsw == 0u) {
        return RB_HDMI_E_ARGS;
    }
    m->otg.h_addressable   = ha;
    m->otg.h_front_porch   = hfp;
    m->otg.h_sync_width    = hsw;
    m->otg.h_total         = ha + hb;
    m->otg.v_addressable   = va;
    m->otg.v_front_porch   = vfp;
    m->otg.v_sync_width    = vsw;
    m->otg.v_total         = va + vb;
    m->otg.h_sync_positive = ((flags & (1u << 1)) != 0u) ? 1u : 0u;
    m->otg.v_sync_positive = ((flags & (1u << 2)) != 0u) ? 1u : 0u;
    m->pixclk_khz          = pix10 * 10u;
    hz = ((uint64_t)m->pixclk_khz * 1000ull + ((uint64_t)m->otg.h_total * m->otg.v_total) / 2ull)
         / ((uint64_t)m->otg.h_total * m->otg.v_total);
    m->refresh_hz = (uint32_t)hz;
    if (ha == 3840u && va == 2160u && m->refresh_hz >= 55u)      { m->vic = 97u; }
    else if (ha == 3840u && va == 2160u && m->refresh_hz >= 28u) { m->vic = 95u; }
    else if (ha == 1920u && va == 1080u && m->refresh_hz >= 55u) { m->vic = 16u; }
    else if (ha == 1280u && va == 720u  && m->refresh_hz >= 55u) { m->vic = 4u;  }
    else                                                         { m->vic = 0u;  }
    m->scdc_required = (m->pixclk_khz >= RB_HDMI_20_SCRAMBLE_KHZ) ? 1u : 0u;
    return RB_HDMI_OK;
}

/* Compute safe OTG global sync parameters (VSTARTUP, VUPDATE, VREADY) from
 * vertical blanking lines (matching dcn10_optc.c optc1_program_global_sync). */
static inline int rb_hdmi_calc_global_sync(const struct rb_otgprog_mode *m,
                                           struct rb_hdmi_global_sync *gs)
{
    uint32_t vblank;
    if (!m || !gs || m->v_total <= m->v_addressable) { return RB_HDMI_E_ARGS; }
    vblank = m->v_total - m->v_addressable;
    if (vblank < 6u) { return RB_HDMI_E_ARGS; }
    gs->vstartup_start = (vblank > 0x3ffu) ? 0x3ffu : (vblank - 1u);
    gs->vupdate_offset = 1u;
    gs->vupdate_width  = 1u;
    gs->vready_offset  = 1u;
    return RB_HDMI_OK;
}

/* Build DMUB_CMD__CLK_MGR NOTIFY_CLOCKS (type 0x49, sub 0, payload 16). */
static inline void rb_hdmi_build_clk_mgr_notify(uint8_t buf[RB_DMUB_CMD_SIZE],
                                                uint32_t dispclk_khz,
                                                uint32_t dppclk_khz,
                                                uint32_t dcfclk_khz,
                                                uint32_t dcfclk_ds_khz)
{
    uint32_t i;
    if (!buf) { return; }
    for (i = 0; i < RB_DMUB_CMD_SIZE; i++) { buf[i] = 0u; }
    rb_dmub_put32(buf, 0u, rb_dmub_hdr(RB_DMUB_CMD_CLK_MGR, 0u, RB_DMUB_CLK_MGR_PAYLOAD));
    rb_dmub_put32(buf, 4u, dispclk_khz);
    rb_dmub_put32(buf, 8u, dppclk_khz);
    rb_dmub_put32(buf, 12u, dcfclk_khz);
    rb_dmub_put32(buf, 16u, dcfclk_ds_khz);
}

/* Build DMUB_CMD__VBIOS_SET_PIXEL_CLOCK (sub_type 2, set_pixel_clock_parameter_v1_7).
 * Pass pixclk_khz == 0 to disable the pixel clock on teardown.
 * Refuses crtc_id == 0 (eDP panel). */
static inline int rb_hdmi_build_set_pixel_clock(uint8_t buf[RB_DMUB_CMD_SIZE],
                                                uint32_t crtc_id,
                                                uint32_t pll_id,
                                                uint32_t enc_obj_id,
                                                uint32_t pixclk_khz)
{
    uint32_t i;
    if (!buf) { return RB_HDMI_E_ARGS; }
    if (crtc_id == RB_ATOM_CRTC1) { return RB_HDMI_E_PANEL; }
    if (crtc_id >= RB_OTGPROG_COUNT || pixclk_khz > 650000u) { return RB_HDMI_E_ARGS; }

    for (i = 0; i < RB_DMUB_CMD_SIZE; i++) { buf[i] = 0u; }
    rb_dmub_put32(buf, 0u, rb_dmub_hdr(RB_DMUB_CMD_VBIOS,
                                       RB_DMUB_VBIOS_SET_PIXEL_CLOCK,
                                       RB_HDMI_PAYLOAD_SET_PCLK));
    /* set_pixel_clock_parameter_v1_7 at buf[4..19]: */
    rb_dmub_put32(buf, 4u, pixclk_khz * 10u);        /* +0: pixclk_100hz     */
    buf[8]  = (uint8_t)pll_id;                       /* +4: pll_id (21=PLL1) */
    buf[9]  = (uint8_t)enc_obj_id;                   /* +5: encoderobjid     */
    buf[10] = (uint8_t)RB_ATOM_ENC_MODE_HDMI;        /* +6: encoder_mode (3) */
    buf[11] = 0u;                                    /* +7: miscinfo         */
    buf[12] = (uint8_t)crtc_id;                      /* +8: crtc_id (1=OTG1) */
    buf[13] = (uint8_t)RB_ATOM_DEEPCOLOR_DIS;        /* +9: deep_color_ratio */
    return RB_HDMI_OK;
}

/* Build DMUB_CMD__VBIOS_DIGX_ENCODER_CONTROL (sub_type 0, stream_setup v1_5).
 * Refuses dig_id == 0 (eDP panel). */
static inline int rb_hdmi_build_digx_encoder(uint8_t buf[RB_DMUB_CMD_SIZE],
                                             uint32_t dig_id,
                                             uint32_t action,
                                             uint32_t pixclk_khz)
{
    uint32_t i;
    if (!buf) { return RB_HDMI_E_ARGS; }
    if (dig_id == 0u) { return RB_HDMI_E_PANEL; }
    if (dig_id > 4u || pixclk_khz > 650000u) { return RB_HDMI_E_ARGS; }
    if (action != RB_ATOM_ENC_CMD_DISABLE_DIG &&
        action != RB_ATOM_ENC_CMD_ENABLE_DIG &&
        action != RB_ATOM_ENC_CMD_STREAM_SETUP) {
        return RB_HDMI_E_ARGS;
    }

    for (i = 0; i < RB_DMUB_CMD_SIZE; i++) { buf[i] = 0u; }
    rb_dmub_put32(buf, 0u, rb_dmub_hdr(RB_DMUB_CMD_VBIOS,
                                       RB_DMUB_VBIOS_DIGX_ENCODER,
                                       RB_HDMI_PAYLOAD_DIGX_ENC));
    /* dig_encoder_stream_setup_parameters_v1_5 at buf[4..15]: */
    buf[4]  = (uint8_t)dig_id;                       /* +0: digid (1=DIG1)   */
    buf[5]  = (uint8_t)action;                       /* +1: action           */
    buf[6]  = (uint8_t)RB_ATOM_ENC_MODE_HDMI;        /* +2: digmode (3=HDMI) */
    buf[7]  = 4u;                                    /* +3: lanenum (4 TMDS) */
    rb_dmub_put32(buf, 8u, pixclk_khz / 10u);        /* +4: pclk_10khz       */
    buf[12] = (uint8_t)RB_ATOM_PANEL_8BPC;           /* +8: bitpercolor (2)  */
    buf[13] = 0u;                                    /* +9: dplinkrate_270   */
    return RB_HDMI_OK;
}

/* Build DMUB_CMD__VBIOS_DIG1_TRANSMITTER_CONTROL (sub_type 1, v1_7) for HDMI TMDS.
 * Refuses phy_id == 0 (UNIPHY_A eDP panel). */
static inline int rb_hdmi_build_transmitter(uint8_t buf[RB_DMUB_CMD_SIZE],
                                            uint32_t phy_id,
                                            uint32_t action,
                                            uint32_t hpd_sel,
                                            uint32_t pixclk_khz)
{
    uint32_t i;
    if (!buf) { return RB_HDMI_E_ARGS; }
    if (phy_id == 0u) { return RB_HDMI_E_PANEL; }
    if (phy_id > 5u || hpd_sel < 1u || hpd_sel > 6u || pixclk_khz > 650000u) {
        return RB_HDMI_E_ARGS;
    }
    if (action != RB_ATOM_TX_ACTION_DISABLE && action != RB_ATOM_TX_ACTION_ENABLE) {
        return RB_HDMI_E_ARGS;
    }

    for (i = 0; i < RB_DMUB_CMD_SIZE; i++) { buf[i] = 0u; }
    rb_dmub_put32(buf, 0u, rb_dmub_hdr(RB_DMUB_CMD_VBIOS,
                                       RB_DMUB_VBIOS_DIG1_TRANSMITTER,
                                       RB_HDMI_PAYLOAD_TRANSMITTER));
    /* dmub_dig_transmitter_control_data_v1_7 at buf[4..63]: */
    buf[4]  = (uint8_t)phy_id;                       /* +0: phyid (1=UNIPHYB)*/
    buf[5]  = (uint8_t)action;                       /* +1: action (0/1)     */
    buf[6]  = (uint8_t)RB_ATOM_ENC_MODE_HDMI;        /* +2: digmode (3=HDMI) */
    buf[7]  = 4u;                                    /* +3: lanenum (4)      */
    rb_dmub_put32(buf, 8u, pixclk_khz / 10u);        /* +4: symclk_10khz     */
    buf[12] = (uint8_t)hpd_sel;                      /* +8: hpdsel (2=HPD2)  */
    buf[13] = 0u;                                    /* +9: digfe_sel (0)    */
    buf[14] = (uint8_t)RB_ATOM_CONN_OBJ_HDMI_TYPE_A; /* +10: connobj_id      */
    buf[15] = 0u;                                    /* +11: HPO_instance    */
    return RB_HDMI_OK;
}

/* Build CEA-861-G AVI InfoFrame packet (header dword + 8 payload dwords)
 * ready to write verbatim to VPG1_VPG_GENERIC_PACKET_DATA.
 * Guaranteed checksum: (hb0 + hb1 + hb2 + sum(pb0..pb13)) & 0xFF == 0. */
static inline int rb_hdmi_build_avi_infoframe(uint8_t vic, uint32_t out_dwords[9])
{
    uint8_t hb0 = 0x82u; /* AVI InfoFrame packet type */
    uint8_t hb1 = 0x02u; /* Version 2                 */
    uint8_t hb2 = 0x0Du; /* Length = 13 bytes         */
    uint8_t sb[32];
    uint32_t sum, i;

    if (!out_dwords) { return RB_HDMI_E_ARGS; }
    for (i = 0; i < 32u; i++) { sb[i] = 0u; }

    /* PB1 (sb[1]): Y=00 (RGB), A0=1 (Active Format present), B=00, S=00 */
    sb[1] = 0x10u;
    /* PB2 (sb[2]): C=10 (ITU-R BT.709), M=10 (16:9), R=1000 (Same as picture aspect) */
    sb[2] = 0xA8u;
    /* PB3 (sb[3]): Q=10 (Full Range RGB) or 00 (default) */
    sb[3] = 0x00u;
    /* PB4 (sb[4]): CEA-861 Video Identification Code (VIC) */
    sb[4] = (uint8_t)(vic & 0x7Fu);
    /* PB5 (sb[5]): Pixel repetition = 0 */
    sb[5] = 0x00u;

    /* PB0 (sb[0]): checksum so hb0+hb1+hb2+sb[0..13] == 0 (mod 256). */
    sum = (uint32_t)hb0 + (uint32_t)hb1 + (uint32_t)hb2;
    for (i = 1u; i <= 13u; i++) { sum += sb[i]; }
    sb[0] = (uint8_t)((256u - (sum & 0xFFu)) & 0xFFu);

    out_dwords[0] = (uint32_t)hb0 | ((uint32_t)hb1 << 8) | ((uint32_t)hb2 << 16);
    for (i = 0; i < 8u; i++) {
        out_dwords[1u + i] = (uint32_t)sb[i * 4u + 0u]
                           | ((uint32_t)sb[i * 4u + 1u] << 8)
                           | ((uint32_t)sb[i * 4u + 2u] << 16)
                           | ((uint32_t)sb[i * 4u + 3u] << 24);
    }
    return RB_HDMI_OK;
}

/* Compute DIG1_HDMI_CONTROL word (matching enc3_stream_encoder_hdmi_set_stream_attribute). */
static inline uint32_t rb_hdmi_control_word(uint32_t pixclk_khz)
{
    uint32_t w = RB_HDMI_CTRL_PKT_GEN_V1 |
                 RB_HDMI_CTRL_KEEPOUT_MODE |
                 RB_HDMI_CTRL_NO_EXTRA_NULL;
    if (pixclk_khz >= RB_HDMI_20_SCRAMBLE_KHZ) {
        w |= RB_HDMI_CTRL_SCRAMBLE_EN | RB_HDMI_CTRL_CLK_RATE_1_4;
    }
    return w;
}

/* Compute DPG1_DPG_CONTROL word for RGB Color Squares test pattern (8bpc). */
static inline uint32_t rb_hdmi_dpg_control_word(int enable)
{
    if (!enable) { return 0u; }
    return RB_DPG_CTRL_EN_BIT |
           (0u << RB_DPG_CTRL_MODE_SHIFT) |        /* RGB color squares */
           (0u << RB_DPG_CTRL_DYN_RANGE_SHIFT) |   /* VESA full range   */
           (1u << RB_DPG_CTRL_BIT_DEPTH_SHIFT) |   /* 8 bpc             */
           (6u << RB_DPG_CTRL_VRES_SHIFT) |
           (6u << RB_DPG_CTRL_HRES_SHIFT);
}

/* Compute DPG1_DPG_DIMENSIONS word: active_width[29:16] | active_height[13:0]. */
static inline uint32_t rb_hdmi_dpg_dimensions_word(uint32_t width, uint32_t height)
{
    return ((width & 0x3FFFu) << 16) | (height & 0x3FFFu);
}

#ifdef __cplusplus
}
#endif

#endif /* RB_HDMI_H */
