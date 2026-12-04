/* SPDX-License-Identifier: MIT */
/* GC 10.3.3 (Yellow Carp / Rembrandt / Radeon 680M) & SDMA 5.2.3 hardware
 * register definitions and Linux v6.6 golden_settings_gc_10_3_3[] table.
 *
 * Register dword offsets are taken directly from Linux v6.6:
 *   drivers/gpu/drm/amd/include/asic_reg/gc/gc_10_1_0_offset.h
 *   drivers/gpu/drm/amd/include/asic_reg/gc/gc_10_3_0_offset.h
 *   drivers/gpu/drm/amd/amdgpu/gfx_v10_0.c (golden_settings_gc_10_3_3[])
 *
 * GC/SDMA0 IP Discovery segment bases on Rembrandt (10.3.3 / 5.2.3):
 *   BASE_IDX 0 = 0x1260 dwords
 *   BASE_IDX 1 = 0xa000 dwords
 */
#ifndef RB_GC_GOLDEN_H
#define RB_GC_GOLDEN_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RB_GC_SEG0_DW                           0x1260u
#define RB_GC_SEG1_DW                           0xa000u

/* Key tiling/addressing registers (BASE_IDX 0 unless noted). */
#define RB_GC_REG_SDMA0_GB_ADDR_CONFIG          0x001eu /* BASE_IDX 0 */
#define RB_GC_REG_SDMA0_GB_ADDR_CONFIG_READ     0x001fu /* BASE_IDX 0 */
#define RB_GC_REG_GB_ADDR_CONFIG                0x13deu /* BASE_IDX 0 */
#define RB_GC_REG_GB_ADDR_CONFIG_READ           0x13e2u /* BASE_IDX 0 */
#define RB_GC_REG_PA_SC_TILE_STEERING_OVERRIDE  0x00d7u /* BASE_IDX 1 */

/* Read-only clock/power-gating telemetry registers (Linux v6.6 gc_10_3_0_offset.h). */
#define RB_GC_REG_CP_MEM_SLP_CNTL               0x1e19u /* BASE_IDX 0 */
#define RB_GC_REG_RLC_MEM_SLP_CNTL              0x4c06u /* BASE_IDX 1 */
#define RB_GC_REG_RLC_PG_CNTL                   0x4c43u /* BASE_IDX 1 */
#define RB_GC_REG_RLC_CGTT_MGCG_OVERRIDE        0x4c48u /* BASE_IDX 1 */
#define RB_GC_REG_RLC_CGCG_CGLS_CTRL            0x4c49u /* BASE_IDX 1 */
#define RB_GC_REG_RLC_CGCG_CGLS_CTRL_3D         0x4cc5u /* BASE_IDX 1 */

struct rb_gc_golden_reg {
    const char *diag_key;
    uint32_t    base_idx;
    uint32_t    reg_dw;
    uint32_t    mask;
    uint32_t    value;
};

/* Linux v6.6 gfx_v10_0.c: golden_settings_gc_10_3_3[] (excluding mmGB_ADDR_CONFIG
 * which is inspected separately and never clobbered blindly). */
static const struct rb_gc_golden_reg rb_gc_10_3_3_golden[] = {
    { "gc_ch_steer",   1u, 0x2d90u, 0x000000ffu, 0x000000e4u }, /* mmCH_PIPE_STEER */
    { "gc_gl1_steer",  1u, 0x2d10u, 0x000000ffu, 0x000000e4u }, /* mmGL1_PIPE_STEER */
    { "gc_gl2_steer0", 1u, 0x2e25u, 0x77777777u, 0x32103210u }, /* mmGL2_PIPE_STEER_0 */
    { "gc_gl2_steer1", 1u, 0x2e26u, 0x77777777u, 0x32103210u }, /* mmGL2_PIPE_STEER_1 */
    { "gc_gl2a_mask",  1u, 0x2e21u, 0xffffffffu, 0xfffffff3u }, /* mmGL2A_ADDR_MATCH_MASK */
    { "gc_gl2c_mask",  1u, 0x2e03u, 0xffffffffu, 0xfffffff3u }, /* mmGL2C_ADDR_MATCH_MASK */
    { "gc_gl2c_cm1",   1u, 0x2e08u, 0xff8fff0fu, 0x580f1008u }, /* mmGL2C_CM_CTRL1 */
    { "gc_gl2c_ctrl3", 1u, 0x2e0cu, 0xf7ffffffu, 0x00f80988u }, /* mmGL2C_CTRL3 */
    { "gc_cpf_gcr",    0u, 0x1f53u, 0x0007ffffu, 0x0000c200u }, /* mmCPF_GCR_CNTL */
    { "gc_gcr_gen",    0u, 0x1580u, 0x1ff1ffffu, 0x00000500u }, /* mmGCR_GENERAL_CNTL_Vangogh */
    { "gc_db_dbg3",    0u, 0x13aeu, 0xffffffffu, 0x00000280u }, /* mmDB_DEBUG3 */
    { "gc_db_dbg4",    0u, 0x13afu, 0xffffffffu, 0x00800000u }, /* mmDB_DEBUG4 */
    { "gc_lds_cfg",    0u, 0x10a2u, 0x000001ffu, 0x00000020u }, /* mmLDS_CONFIG */
    { "gc_pa_cl_enh",  0u, 0x1025u, 0xf17fffffu, 0x01200007u }, /* mmPA_CL_ENHANCE */
    { "gc_pa_binner",  0u, 0x1070u, 0xffffffffu, 0x00000800u }, /* mmPA_SC_BINNER_TIMEOUT_COUNTER */
    { "gc_pa_sc_enh2", 0u, 0x107cu, 0xffffffbfu, 0x00000820u }, /* mmPA_SC_ENHANCE_2 */
    { "gc_ta_aux",     0u, 0x12e2u, 0xfff7ffffu, 0x01030000u }, /* mmTA_CNTL_AUX */
    { "gc_utcl1_ctrl", 0u, 0x1588u, 0xffffffffu, 0x00100000u }, /* mmUTCL1_CTRL */
};

#define RB_GC_10_3_3_GOLDEN_COUNT \
    ((uint32_t)(sizeof(rb_gc_10_3_3_golden) / sizeof(rb_gc_10_3_3_golden[0])))

static inline uint32_t rb_gc_reg_byte_off(uint32_t base_idx, uint32_t reg_dw)
{
    const uint32_t seg = (base_idx == 0u) ? RB_GC_SEG0_DW : RB_GC_SEG1_DW;
    return (seg + reg_dw) * 4u;
}

static inline uint32_t rb_gc_rmw(uint32_t cur, uint32_t mask, uint32_t val)
{
    return (cur & ~mask) | (val & mask);
}

/* VCN 3.1.1 (Rembrandt UVD/VCN0, IP Discovery HWID 12, BASE_IDX 1 = 0x7E00 dw).
 * Offsets verified against Linux v6.6 vcn_3_0_0_offset.h. Read-only probe. */
#define RB_VCN_SEG1_DW                  0x7e00u
#define RB_VCN_REG_POWER_STATUS         0x0004u /* mmUVD_POWER_STATUS */
#define RB_VCN_REG_STATUS               0x0080u /* mmUVD_STATUS */
#define RB_VCN_REG_VCPU_CNTL            0x0156u /* mmUVD_VCPU_CNTL */
#define RB_VCN_REG_RBC_RB_CNTL          0x02deu /* mmUVD_RBC_RB_CNTL */
#define RB_VCN_REG_LMI_STATUS           0x04a9u /* mmUVD_LMI_STATUS */

static inline uint32_t rb_vcn_reg_byte_off(uint32_t reg_dw)
{
    return (RB_VCN_SEG1_DW + reg_dw) * 4u;
}

#ifdef __cplusplus
}
#endif

#endif /* RB_GC_GOLDEN_H */
