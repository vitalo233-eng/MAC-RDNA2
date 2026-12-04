/*
 * surf_linear_test.c - unit tests for src/common/rb_surf_linear.h.
 *
 * Verifies that RembrandtGPU's kernel linear-force hooks keep GFX10
 * non-linear-capable surfaces (depth, stencil, FMASK, PRT, MSAA, 3D, Z-swizzle)
 * tiled while continuing to allow 2D single-sample color/display surfaces to
 * force ADDR_SW_LINEAR.
 */

#include <stdio.h>
#include <stdint.h>
#include "rb_surf_linear.h"

static int g_fail = 0;

#define CHK(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "surf_linear_test FAIL: %s (line %d)\n", (msg), __LINE__); \
        g_fail++; \
    } \
} while (0)

int surf_linear_tests(void)
{
    g_fail = 0;

    /* Z-swizzle classification across all 32 modes. */
    for (uint32_t m = 0; m < 32u; m++) {
        int expect_z = (m == 4u || m == 8u || m == 12u || m == 16u ||
                        m == 20u || m == 24u || m == 28u) ? 1 : 0;
        CHK(rb_addr2_is_z_swizzle(m) == expect_z, "z-swizzle classification");
    }

    /* 2D single-sample color/display surfaces MUST remain linear-eligible
     * (preserves WindowServer / desktop / IOSurface 2oo behavior). */
    CHK(rb_surf_can_force_linear(0x000u, 27u, RB_ADDR2_RSRC_TEX_2D, 1u, 1u) == 1,
        "2D plain 64KB_R_X");
    CHK(rb_surf_can_force_linear(0x200u, 9u, RB_ADDR2_RSRC_TEX_2D, 1u, 0u) == 1,
        "2D color 64KB_S");
    CHK(rb_surf_can_force_linear(0x220u, 10u, RB_ADDR2_RSRC_TEX_2D, 1u, 1u) == 1,
        "2D display+color 64KB_D");
    CHK(rb_surf_can_force_linear(0x020u, 25u, RB_ADDR2_RSRC_TEX_2D, 0u, 0u) == 1,
        "2D display 64KB_S_X samples=0");
    CHK(rb_surf_can_force_linear(0x000u, 27u, RB_ADDR2_RSRC_TEX_1D, 1u, 1u) == 1,
        "1D texture");

    /* Depth & stencil surfaces MUST NOT be forced linear (fixes 3D OpenGL
     * black screen / IOAccelResource2::map() no memory resType=0x1). */
    CHK(rb_surf_can_force_linear(RB_ADDR2_FLAG_DEPTH, 24u,
                                 RB_ADDR2_RSRC_TEX_2D, 1u, 1u) == 0,
        "depth 64KB_Z_X");
    CHK(rb_surf_can_force_linear(RB_ADDR2_FLAG_DEPTH, 9u,
                                 RB_ADDR2_RSRC_TEX_2D, 1u, 1u) == 0,
        "depth flag with non-Z mode");
    CHK(rb_surf_can_force_linear(RB_ADDR2_FLAG_STENCIL, 24u,
                                 RB_ADDR2_RSRC_TEX_2D, 1u, 1u) == 0,
        "stencil 64KB_Z_X");
    CHK(rb_surf_can_force_linear(RB_ADDR2_FLAG_DEPTH | RB_ADDR2_FLAG_STENCIL, 24u,
                                 RB_ADDR2_RSRC_TEX_2D, 1u, 1u) == 0,
        "depth+stencil");
    CHK(rb_surf_can_force_linear(0x000u, 24u, RB_ADDR2_RSRC_TEX_2D, 1u, 1u) == 0,
        "64KB_Z_X mode alone");
    CHK(rb_surf_can_force_linear(0x000u, 8u, RB_ADDR2_RSRC_TEX_2D, 1u, 1u) == 0,
        "64KB_Z mode alone");

    /* FMASK and PRT MUST NOT be forced linear. */
    CHK(rb_surf_can_force_linear(RB_ADDR2_FLAG_FMASK, 25u,
                                 RB_ADDR2_RSRC_TEX_2D, 1u, 1u) == 0,
        "fmask");
    CHK(rb_surf_can_force_linear(RB_ADDR2_FLAG_PRT, 27u,
                                 RB_ADDR2_RSRC_TEX_2D, 1u, 1u) == 0,
        "prt");

    /* MSAA (numSamples > 1 or numFrags > 1) MUST NOT be forced linear. */
    CHK(rb_surf_can_force_linear(0x200u, 27u, RB_ADDR2_RSRC_TEX_2D, 2u, 2u) == 0,
        "MSAA 2x");
    CHK(rb_surf_can_force_linear(0x200u, 27u, RB_ADDR2_RSRC_TEX_2D, 4u, 4u) == 0,
        "MSAA 4x");
    CHK(rb_surf_can_force_linear(0x200u, 27u, RB_ADDR2_RSRC_TEX_2D, 1u, 4u) == 0,
        "EQAA frags=4");
    CHK(rb_surf_can_force_linear(0x200u, 27u, RB_ADDR2_RSRC_TEX_2D, 8u, 0u) == 0,
        "MSAA 8x frags=0");

    /* 3D textures MUST NOT be forced linear. */
    CHK(rb_surf_can_force_linear(0x000u, 27u, RB_ADDR2_RSRC_TEX_3D, 1u, 1u) == 0,
        "3D volume");

    return g_fail;
}
