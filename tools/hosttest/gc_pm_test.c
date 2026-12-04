/* SPDX-License-Identifier: MIT */
/* Host tests for src/common/rb_gc_pm.h (GC 10.3.3 runtime clock gating helpers). */
#include <stdio.h>
#include <stdint.h>

#include "rb_gc_pm.h"
#include "rb_gc_golden.h"

static int f_cnt;
#define CHECK(c) do { if (!(c)) { printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); f_cnt++; } } while (0)

int gc_pm_tests(void)
{
    f_cnt = 0;

    /* 1. Verify exact bitmasks match Linux v6.6 gc_10_3_0_sh_mask.h. */
    CHECK(RB_MGCG_SAFE_CLEAR_MASK == 0x00010166u);
    CHECK((RB_MGCG_SAFE_CLEAR_MASK & RB_MGCG_OVR_CGCG) == 0u);
    CHECK((RB_MGCG_SAFE_CLEAR_MASK & RB_MGCG_OVR_CGLS) == 0u);
    CHECK((RB_MGCG_SAFE_CLEAR_MASK & RB_MGCG_OVR_GFX3D_CG) == 0u);
    CHECK(RB_CGCG_3D_ENABLE_VAL == 0x0000363Fu);

    /* 2. Verify opcode validation rejects arbitrary garbage. */
    CHECK(rb_pm_op_valid(RB_PM_OP_OFF) == 1);
    CHECK(rb_pm_op_valid(RB_PM_OP_MGCG) == 1);
    CHECK(rb_pm_op_valid(RB_PM_OP_MGCG_3D) == 1);
    CHECK(rb_pm_op_valid(RB_PM_OP_GFXOFF_OFF) == 1);
    CHECK(rb_pm_op_valid(RB_PM_OP_GFXOFF_ON) == 1);
    CHECK(rb_pm_op_valid(3u) == 0);
    CHECK(rb_pm_op_valid(9u) == 0);
    CHECK(rb_pm_op_valid(12u) == 0);
    CHECK(rb_pm_op_valid(0xFFFFFFFFu) == 0);

    /* 3. Verify MGCG_OVERRIDE transitions NEVER touch CGCG/CGLS (bits 3..4) or reserved bits. */
    const uint32_t all_ovr = 0xFFFF01FFu;
    const uint32_t m1 = rb_pm_mgcg_override_for_mode(all_ovr, RB_PM_OP_MGCG);
    CHECK((m1 & RB_MGCG_SAFE_CLEAR_MASK) == 0u);
    CHECK((m1 & RB_MGCG_OVR_GFX3D_CG) == RB_MGCG_OVR_GFX3D_CG);
    CHECK((m1 & RB_MGCG_OVR_CGCG) == RB_MGCG_OVR_CGCG);
    CHECK((m1 & RB_MGCG_OVR_CGLS) == RB_MGCG_OVR_CGLS);
    CHECK((m1 & 0xFFFE0001u) == (all_ovr & 0xFFFE0001u));

    const uint32_t m2 = rb_pm_mgcg_override_for_mode(all_ovr, RB_PM_OP_MGCG_3D);
    CHECK((m2 & (RB_MGCG_SAFE_CLEAR_MASK | RB_MGCG_OVR_GFX3D_CG)) == 0u);
    CHECK((m2 & RB_MGCG_OVR_CGCG) == RB_MGCG_OVR_CGCG);
    CHECK((m2 & RB_MGCG_OVR_CGLS) == RB_MGCG_OVR_CGLS);

    const uint32_t m0 = rb_pm_mgcg_override_for_mode(m2, RB_PM_OP_OFF);
    CHECK((m0 & (RB_MGCG_SAFE_CLEAR_MASK | RB_MGCG_OVR_GFX3D_CG)) ==
          (RB_MGCG_SAFE_CLEAR_MASK | RB_MGCG_OVR_GFX3D_CG));
    CHECK((m0 & RB_MGCG_OVR_CGCG) == RB_MGCG_OVR_CGCG);

    /* If CGCG/CGLS override bits were already 0, we still do not flip them. */
    CHECK((rb_pm_mgcg_override_for_mode(0u, RB_PM_OP_MGCG) & (RB_MGCG_OVR_CGCG | RB_MGCG_OVR_CGLS)) == 0u);
    CHECK((rb_pm_mgcg_override_for_mode(0u, RB_PM_OP_OFF)  & (RB_MGCG_OVR_CGCG | RB_MGCG_OVR_CGLS)) == 0u);

    /* 4. 3D CGCG/CGLS register and CP/RLC memory light sleep. */
    CHECK(rb_pm_cgcg3d_for_mode(0u, RB_PM_OP_MGCG_3D) == 0x0000363Fu);
    CHECK(rb_pm_cgcg3d_for_mode(0x0000363Fu, RB_PM_OP_MGCG) == 0x0000363Cu);
    CHECK(rb_pm_cgcg3d_for_mode(0x0000363Fu, RB_PM_OP_OFF)  == 0x0000363Cu);

    CHECK(rb_pm_mem_slp_for_mode(0x00000010u, RB_PM_OP_MGCG)    == 0x00000011u);
    CHECK(rb_pm_mem_slp_for_mode(0x00000010u, RB_PM_OP_MGCG_3D) == 0x00000011u);
    CHECK(rb_pm_mem_slp_for_mode(0x00000011u, RB_PM_OP_OFF)     == 0x00000010u);

    /* 5. Register byte offsets stay well inside the 512 KB MMIO BAR5 window. */
    CHECK(rb_gc_reg_byte_off(1u, RB_PM_REG_GRBM_GFX_INDEX)    < (512u << 10));
    CHECK(rb_gc_reg_byte_off(1u, RB_PM_REG_CGTT_VGT_CLK_CTRL) < (512u << 10));
    CHECK(rb_gc_reg_byte_off(1u, RB_PM_REG_CGTT_IA_CLK_CTRL)  < (512u << 10));
    CHECK(rb_gc_reg_byte_off(1u, RB_PM_REG_CGTT_WD_CLK_CTRL)  < (512u << 10));

    printf("gc_pm: MGCG/FGCG/MGLS/3D-CG masks, CGCG-untouched invariant, op validation: %s\n",
           f_cnt ? "FAILED" : "passed");
    return f_cnt;
}
