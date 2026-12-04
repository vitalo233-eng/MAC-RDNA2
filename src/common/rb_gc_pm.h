/* SPDX-License-Identifier: MIT */
/* GC 10.3.3 (Rembrandt / Radeon 680M) runtime clock-gating & idle power helpers.
 *
 * All offsets and masks match Linux v6.6 verbatim:
 *   drivers/gpu/drm/amd/include/asic_reg/gc/gc_10_3_0_offset.h
 *   drivers/gpu/drm/amd/include/asic_reg/gc/gc_10_3_0_sh_mask.h
 *   drivers/gpu/drm/amd/amdgpu/gfx_v10_0.c
 *
 * CRITICAL SAFETY INVARIANT:
 *   Main coarse-grain clock gating (mmRLC_CGCG_CGLS_CTRL = 0x4c49) is NEVER
 *   enabled here because boot 66 (2jt/2ju) proved it halts CP/PFP/ME under
 *   Apple's Navi 21 HWLibs. Only MGCG, FGCG, MGLS (CP/RLC SRAM light sleep),
 *   and optional 3D CGCG/CGLS (mmRLC_CGCG_CGLS_CTRL_3D) are controlled here,
 *   all strictly on-demand and fully reversible.
 */
#ifndef RB_GC_PM_H
#define RB_GC_PM_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Register dword offsets (BASE_IDX 1 = 0xa000 dwords). */
#define RB_PM_REG_GRBM_GFX_INDEX      0x2200u
#define RB_PM_REG_CGTT_VGT_CLK_CTRL   0x5084u
#define RB_PM_REG_CGTT_IA_CLK_CTRL    0x5085u
#define RB_PM_REG_CGTT_WD_CLK_CTRL    0x5086u

#define RB_PM_GRBM_BROADCAST          0xE0000000u
#define RB_PM_CGTT_DIS_VAL            0xFF000000u

/* mmRLC_CGTT_MGCG_OVERRIDE bitmasks (0 = gating enabled, 1 = override/disabled). */
#define RB_MGCG_OVR_RLC_SCLK          0x00000002u /* bit 1 */
#define RB_MGCG_OVR_MGCG              0x00000004u /* bit 2 */
#define RB_MGCG_OVR_CGCG              0x00000008u /* bit 3 - NEVER cleared here */
#define RB_MGCG_OVR_CGLS              0x00000010u /* bit 4 - NEVER cleared here */
#define RB_MGCG_OVR_GRBM_SCLK         0x00000020u /* bit 5 */
#define RB_MGCG_OVR_MGLS              0x00000040u /* bit 6 */
#define RB_MGCG_OVR_GFX3D_CG          0x00000080u /* bit 7 */
#define RB_MGCG_OVR_FGCG              0x00000100u /* bit 8 */
#define RB_MGCG_OVR_CGTS_LEGACY       0x00010000u /* bit 16 */

/* Bits cleared for safe MGCG + FGCG + MGLS (leaves CGCG/CGLS overrides intact). */
#define RB_MGCG_SAFE_CLEAR_MASK                                     \
    (RB_MGCG_OVR_RLC_SCLK | RB_MGCG_OVR_MGCG | RB_MGCG_OVR_GRBM_SCLK | \
     RB_MGCG_OVR_MGLS | RB_MGCG_OVR_FGCG | RB_MGCG_OVR_CGTS_LEGACY)

/* mmRLC_CGCG_CGLS_CTRL_3D enable value (Linux gfx_v10_0_update_3d_clock_gating):
 *   CGCG_GFX_IDLE_THRESHOLD = 0x36 (<< 8)
 *   CGLS_REP_COMPANSAT_DELAY = 0x0F (<< 2)
 *   CGLS_EN = 1 (bit 1), CGCG_EN = 1 (bit 0) -> 0x0000363Fu. */
#define RB_CGCG_3D_ENABLE_VAL         0x0000363Fu
#define RB_CGCG_3D_EN_BITS            0x00000003u

/* mmCP_MEM_SLP_CNTL & mmRLC_MEM_SLP_CNTL enable bit. */
#define RB_MEM_SLP_EN_MASK            0x00000001u

/* Runtime RBGPUIdlePm opcodes. */
enum rb_pm_op {
    RB_PM_OP_OFF        = 0,  /* Restore saved CG/LS registers */
    RB_PM_OP_MGCG       = 1,  /* Safe Linux FGCG + MGCG + MGLS (no main CGCG) */
    RB_PM_OP_MGCG_3D    = 2,  /* Safe FGCG + MGCG + MGLS + 3D CGCG/CGLS */
    RB_PM_OP_GFXOFF_OFF = 10, /* SMU13 DisallowGfxOff */
    RB_PM_OP_GFXOFF_ON  = 11, /* SMU13 EnableGfxOff + AllowGfxOff (opt-in test) */
};

static inline int rb_pm_op_valid(uint32_t op)
{
    return (op <= RB_PM_OP_MGCG_3D || op == RB_PM_OP_GFXOFF_OFF || op == RB_PM_OP_GFXOFF_ON) ? 1 : 0;
}

/* Compute next mmRLC_CGTT_MGCG_OVERRIDE value for mode 0 (disable), 1 (MGCG), 2 (MGCG+3D).
 * Preserves CGCG/CGLS override bits (bits 3..4) and all reserved bits untouched. */
static inline uint32_t rb_pm_mgcg_override_for_mode(uint32_t cur, uint32_t mode)
{
    if (mode == RB_PM_OP_MGCG) {
        return (cur & ~RB_MGCG_SAFE_CLEAR_MASK) | RB_MGCG_OVR_GFX3D_CG;
    }
    if (mode == RB_PM_OP_MGCG_3D) {
        return cur & ~(RB_MGCG_SAFE_CLEAR_MASK | RB_MGCG_OVR_GFX3D_CG);
    }
    return cur | RB_MGCG_SAFE_CLEAR_MASK | RB_MGCG_OVR_GFX3D_CG;
}

static inline uint32_t rb_pm_cgcg3d_for_mode(uint32_t cur, uint32_t mode)
{
    if (mode == RB_PM_OP_MGCG_3D) {
        return RB_CGCG_3D_ENABLE_VAL;
    }
    return cur & ~RB_CGCG_3D_EN_BITS;
}

static inline uint32_t rb_pm_mem_slp_for_mode(uint32_t cur, uint32_t mode)
{
    if (mode == RB_PM_OP_MGCG || mode == RB_PM_OP_MGCG_3D) {
        return cur | RB_MEM_SLP_EN_MASK;
    }
    return cur & ~RB_MEM_SLP_EN_MASK;
}

#ifdef __cplusplus
}
#endif

#endif /* RB_GC_PM_H */
