/* SPDX-License-Identifier: MIT */
/* Unit tests for rb_autoboost.h (Smart Load-Adaptive Auto-Boost). */
#include <assert.h>
#include <stdio.h>
#include "rb_autoboost.h"

int run_autoboost_tests(void)
{
    struct rb_autoboost_ctx ctx;
    struct rb_autoboost_input in = {0};
    struct rb_autoboost_out out = {0};
    uint32_t i;

    /* 1. Clamp strictly respects OPN <= 54 W and floor >= 25 W */
    assert(rb_autoboost_clamp_w(0, 54) == 45);
    assert(rb_autoboost_clamp_w(65, 54) == 54);
    assert(rb_autoboost_clamp_w(50, 35) == 35);
    assert(rb_autoboost_clamp_w(10, 54) == 25);
    assert(rb_autoboost_clamp_w(48, 0) == 48);
    assert(rb_autoboost_clamp_w(99, 0) == 54);

    /* 2. Null safety */
    rb_autoboost_init(&ctx);
    assert(rb_autoboost_step(NULL, &in, &out) == -1);
    assert(rb_autoboost_step(&ctx, NULL, &out) == -1);
    assert(rb_autoboost_step(&ctx, &in, NULL) == -1);

    /* 3. Hysteresis entry on 2 consecutive GFX load ticks */
    in.enabled      = 1;
    in.disp_on      = 1;
    in.gfx_act_cpct = 4500;  /* 45% */
    in.vcn_act_cpct = 0;
    in.gfx_temp_cc  = 6200;  /* 62 C */
    in.soc_temp_cc  = 6100;
    in.stapm_opn_w  = 54;
    in.target_w     = 45;

    assert(rb_autoboost_step(&ctx, &in, &out) == 0);
    assert(ctx.state == RB_AUTOBOOST_IDLE);
    assert(out.action == RB_AUTOBOOST_ACT_NONE);

    assert(rb_autoboost_step(&ctx, &in, &out) == 0);
    assert(ctx.state == RB_AUTOBOOST_BOOST);
    assert(out.action == RB_AUTOBOOST_ACT_BOOST);
    assert(out.watts == 45);
    assert(out.kick_us == 100);
    assert(ctx.triggers == 1);

    /* 4. Thermal guard at >= 87 C -> steps down to 30 W */
    in.gfx_temp_cc = 8750;
    assert(rb_autoboost_step(&ctx, &in, &out) == 0);
    assert(ctx.state == RB_AUTOBOOST_THERMAL);
    assert(out.action == RB_AUTOBOOST_ACT_THERMAL);
    assert(out.watts == 30);
    assert(ctx.thermal_trips == 1);

    /* Still warm (83 C) -> stays in THERMAL */
    in.gfx_temp_cc = 8300;
    assert(rb_autoboost_step(&ctx, &in, &out) == 0);
    assert(ctx.state == RB_AUTOBOOST_THERMAL);
    assert(out.action == RB_AUTOBOOST_ACT_NONE);

    /* Cooled to <= 80 C under load -> resumes BOOST */
    in.gfx_temp_cc = 7950;
    assert(rb_autoboost_step(&ctx, &in, &out) == 0);
    assert(ctx.state == RB_AUTOBOOST_BOOST);
    assert(out.action == RB_AUTOBOOST_ACT_BOOST);
    assert(out.watts == 45);

    /* 5. Smooth idle exit requires 8 quiet ticks */
    in.gfx_act_cpct = 200;  /* 2% */
    in.vcn_act_cpct = 0;
    for (i = 0; i < RB_AUTOBOOST_EXIT_TICKS - 1u; i++) {
        assert(rb_autoboost_step(&ctx, &in, &out) == 0);
        assert(ctx.state == RB_AUTOBOOST_BOOST);
        assert(out.action == RB_AUTOBOOST_ACT_NONE);
    }
    assert(rb_autoboost_step(&ctx, &in, &out) == 0);
    assert(ctx.state == RB_AUTOBOOST_IDLE);
    assert(out.action == RB_AUTOBOOST_ACT_RESTORE);

    /* 6. VCN video activity also triggers boost; display sleep overrides immediately */
    in.gfx_act_cpct = 500;
    in.vcn_act_cpct = 3500; /* 35% VCN */
    in.gfx_temp_cc  = 5800;
    assert(rb_autoboost_step(&ctx, &in, &out) == 0);
    assert(rb_autoboost_step(&ctx, &in, &out) == 0);
    assert(ctx.state == RB_AUTOBOOST_BOOST);
    assert(ctx.triggers == 2);

    in.disp_on = 0;
    assert(rb_autoboost_step(&ctx, &in, &out) == 0);
    assert(ctx.state == RB_AUTOBOOST_DISPOFF);
    assert(out.action == RB_AUTOBOOST_ACT_RESTORE);

    /* Display wakes -> returns to IDLE cleanly */
    in.disp_on = 1;
    in.vcn_act_cpct = 0;
    assert(rb_autoboost_step(&ctx, &in, &out) == 0);
    assert(ctx.state == RB_AUTOBOOST_IDLE);
    assert(out.action == RB_AUTOBOOST_ACT_NONE);

    /* 7. Disabling while boosted restores immediately */
    in.gfx_act_cpct = 6000;
    assert(rb_autoboost_step(&ctx, &in, &out) == 0);
    assert(rb_autoboost_step(&ctx, &in, &out) == 0);
    assert(ctx.state == RB_AUTOBOOST_BOOST);
    in.enabled = 0;
    assert(rb_autoboost_step(&ctx, &in, &out) == 0);
    assert(ctx.state == RB_AUTOBOOST_IDLE);
    assert(out.action == RB_AUTOBOOST_ACT_RESTORE);

    printf("autoboost: hysteresis, thermal guard, OPN clamp, VCN & display-sleep yield: passed\n");
    return 0;
}
