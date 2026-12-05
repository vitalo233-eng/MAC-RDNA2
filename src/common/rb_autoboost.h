/* SPDX-License-Identifier: MIT */
/*
 * rb_autoboost.h - Load-adaptive Smart Auto-Boost state machine for MAC-RDNA2.
 *
 * Pure freestanding C (shared by macrdna2-daemon and hosttest).
 * Watches SMU 13 telemetry (GFX% / VCN% activity, GFX/SoC temperatures,
 * STAPM OPN limit, and display power state) with asymmetric hysteresis:
 *   - Fast entry (2 ticks) under 3D or video load -> boosts STAPM (up to
 *     user target, strictly clamped <= OPN <= 54 W) and sets Metal Fast
 *     Retire Kick = 100 us for minimum frame latency.
 *   - Thermal guard (>= 87 C) -> steps down to safe thermal wattage (<= 30 W)
 *     until temperatures cool to <= 80 C.
 *   - Smooth exit (8 idle ticks) -> restores the user's saved STAPM and
 *     Kick baseline so idle power returns to ~8 W.
 *   - Display sleep (disp_on == 0) always takes priority and yields to Deep
 *     Display Sleep without fighting GFXCLK caps.
 */
#ifndef RB_AUTOBOOST_H
#define RB_AUTOBOOST_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RB_AUTOBOOST_MIN_W         25u
#define RB_AUTOBOOST_MAX_W         54u
#define RB_AUTOBOOST_DEFAULT_W     45u
#define RB_AUTOBOOST_THERMAL_W     30u
#define RB_AUTOBOOST_KICK_US      100u

/* Activity thresholds in centi-percent (10000 = 100.00%). */
#define RB_AUTOBOOST_GFX_HI_CPCT   3000u  /* 30.00% GFX activity enters boost */
#define RB_AUTOBOOST_VCN_HI_CPCT   2500u  /* 25.00% VCN activity enters boost */
#define RB_AUTOBOOST_GFX_LO_CPCT   1000u  /* < 10.00% GFX considered idle     */
#define RB_AUTOBOOST_VCN_LO_CPCT    500u  /* <  5.00% VCN considered idle     */

/* Temperature thresholds in centi-degrees C (8700 = 87.00 C). */
#define RB_AUTOBOOST_TEMP_ENTER_CC 8200u  /* must be < 82 C to enter boost    */
#define RB_AUTOBOOST_TEMP_GUARD_CC 8700u  /* >= 87 C triggers thermal backoff */
#define RB_AUTOBOOST_TEMP_CLEAR_CC 8000u  /* <= 80 C clears thermal backoff   */

/* Hysteresis tick counts (daemon polls every ~1.5 s). */
#define RB_AUTOBOOST_ENTER_TICKS      2u  /* ~3 s sustained load              */
#define RB_AUTOBOOST_EXIT_TICKS       8u  /* ~12 s quiet idle                 */

enum rb_autoboost_state {
    RB_AUTOBOOST_IDLE    = 0,
    RB_AUTOBOOST_BOOST   = 1,
    RB_AUTOBOOST_THERMAL = 2,
    RB_AUTOBOOST_DISPOFF = 3
};

enum rb_autoboost_action {
    RB_AUTOBOOST_ACT_NONE    = 0,
    RB_AUTOBOOST_ACT_BOOST   = 1,  /* apply out_watts + out_kick_us        */
    RB_AUTOBOOST_ACT_THERMAL = 2,  /* step down to out_watts (thermal cap) */
    RB_AUTOBOOST_ACT_RESTORE = 3   /* restore saved baseline STAPM + Kick  */
};

struct rb_autoboost_input {
    uint32_t enabled;       /* 1 = Smart Auto-Boost armed, 0 = off         */
    uint32_t disp_on;       /* 1 = display awake, 0 = display sleeping     */
    uint32_t gfx_act_cpct;  /* SMU 13 GFX activity (centi-percent)         */
    uint32_t vcn_act_cpct;  /* SMU 13 VCN/UVD activity (centi-percent)     */
    uint32_t gfx_temp_cc;   /* SMU 13 GFX temperature (centi-deg C)        */
    uint32_t soc_temp_cc;   /* SMU 13 SoC temperature (centi-deg C)        */
    uint32_t stapm_opn_w;   /* Fused board OPN ceiling (W), 0 = assume 54  */
    uint32_t target_w;      /* Requested boost wattage (W), 0 = default 45 */
};

struct rb_autoboost_ctx {
    uint32_t state;
    uint32_t busy_ticks;
    uint32_t idle_ticks;
    uint32_t active_w;
    uint32_t triggers;
    uint32_t thermal_trips;
    uint32_t saved_valid;
    uint32_t saved_stapm_w;
    uint32_t saved_kick_us;
};

struct rb_autoboost_out {
    uint32_t action;        /* enum rb_autoboost_action                    */
    uint32_t watts;         /* target STAPM watts for BOOST/THERMAL        */
    uint32_t kick_us;       /* target Fast Retire Kick us for BOOST        */
};

static inline void rb_autoboost_init(struct rb_autoboost_ctx *ctx)
{
    if (!ctx) { return; }
    ctx->state         = RB_AUTOBOOST_IDLE;
    ctx->busy_ticks    = 0u;
    ctx->idle_ticks    = 0u;
    ctx->active_w      = 0u;
    ctx->triggers      = 0u;
    ctx->thermal_trips = 0u;
    ctx->saved_valid   = 0u;
    ctx->saved_stapm_w = 0u;
    ctx->saved_kick_us = 0u;
}

static inline uint32_t rb_autoboost_clamp_w(uint32_t want_w, uint32_t opn_w)
{
    uint32_t ceil_w = (opn_w >= RB_AUTOBOOST_MIN_W && opn_w <= RB_AUTOBOOST_MAX_W)
                    ? opn_w : RB_AUTOBOOST_MAX_W;
    uint32_t w = (want_w == 0u) ? RB_AUTOBOOST_DEFAULT_W : want_w;
    if (w < RB_AUTOBOOST_MIN_W) { w = RB_AUTOBOOST_MIN_W; }
    if (w > ceil_w)             { w = ceil_w; }
    return w;
}

static inline int rb_autoboost_step(struct rb_autoboost_ctx *ctx,
                                    const struct rb_autoboost_input *in,
                                    struct rb_autoboost_out *out)
{
    uint32_t peak_temp, boost_w, therm_w;
    int loaded, quiet;

    if (!ctx || !in || !out) { return -1; }
    out->action  = RB_AUTOBOOST_ACT_NONE;
    out->watts   = 0u;
    out->kick_us = 0u;

    /* Disabled -> immediately restore if we had boosted. */
    if (!in->enabled) {
        int was_boosted = (ctx->state == RB_AUTOBOOST_BOOST ||
                           ctx->state == RB_AUTOBOOST_THERMAL);
        ctx->state      = RB_AUTOBOOST_IDLE;
        ctx->busy_ticks = 0u;
        ctx->idle_ticks = 0u;
        ctx->active_w   = 0u;
        if (was_boosted) {
            out->action = RB_AUTOBOOST_ACT_RESTORE;
        }
        return 0;
    }

    /* Display Sleep always takes priority over Auto-Boost. */
    if (!in->disp_on) {
        int was_boosted = (ctx->state == RB_AUTOBOOST_BOOST ||
                           ctx->state == RB_AUTOBOOST_THERMAL);
        ctx->state      = RB_AUTOBOOST_DISPOFF;
        ctx->busy_ticks = 0u;
        ctx->idle_ticks = 0u;
        ctx->active_w   = 0u;
        if (was_boosted) {
            out->action = RB_AUTOBOOST_ACT_RESTORE;
        }
        return 0;
    }

    /* Display woke back up from DISPOFF -> start fresh in IDLE. */
    if (ctx->state == RB_AUTOBOOST_DISPOFF) {
        ctx->state      = RB_AUTOBOOST_IDLE;
        ctx->busy_ticks = 0u;
        ctx->idle_ticks = 0u;
    }

    peak_temp = (in->gfx_temp_cc >= in->soc_temp_cc) ? in->gfx_temp_cc : in->soc_temp_cc;
    boost_w   = rb_autoboost_clamp_w(in->target_w, in->stapm_opn_w);
    therm_w   = (boost_w < RB_AUTOBOOST_THERMAL_W) ? boost_w : RB_AUTOBOOST_THERMAL_W;
    loaded    = (in->gfx_act_cpct >= RB_AUTOBOOST_GFX_HI_CPCT ||
                 in->vcn_act_cpct >= RB_AUTOBOOST_VCN_HI_CPCT);
    quiet     = (in->gfx_act_cpct < RB_AUTOBOOST_GFX_LO_CPCT &&
                 in->vcn_act_cpct < RB_AUTOBOOST_VCN_LO_CPCT);

    if (ctx->state == RB_AUTOBOOST_IDLE) {
        ctx->idle_ticks = 0u;
        if (loaded && peak_temp < RB_AUTOBOOST_TEMP_ENTER_CC) {
            ctx->busy_ticks++;
            if (ctx->busy_ticks >= RB_AUTOBOOST_ENTER_TICKS) {
                ctx->state      = RB_AUTOBOOST_BOOST;
                ctx->busy_ticks = 0u;
                ctx->active_w   = boost_w;
                ctx->triggers++;
                out->action     = RB_AUTOBOOST_ACT_BOOST;
                out->watts      = boost_w;
                out->kick_us    = RB_AUTOBOOST_KICK_US;
            }
        } else {
            ctx->busy_ticks = 0u;
        }
        return 0;
    }

    if (ctx->state == RB_AUTOBOOST_BOOST) {
        if (peak_temp >= RB_AUTOBOOST_TEMP_GUARD_CC) {
            ctx->state      = RB_AUTOBOOST_THERMAL;
            ctx->idle_ticks = 0u;
            ctx->active_w   = therm_w;
            ctx->thermal_trips++;
            out->action     = RB_AUTOBOOST_ACT_THERMAL;
            out->watts      = therm_w;
            return 0;
        }
        if (quiet) {
            ctx->idle_ticks++;
            if (ctx->idle_ticks >= RB_AUTOBOOST_EXIT_TICKS) {
                ctx->state      = RB_AUTOBOOST_IDLE;
                ctx->idle_ticks = 0u;
                ctx->active_w   = 0u;
                out->action     = RB_AUTOBOOST_ACT_RESTORE;
            }
        } else {
            ctx->idle_ticks = 0u;
            /* Live target_w change while boosting -> re-apply cleanly. */
            if (boost_w != ctx->active_w) {
                ctx->active_w = boost_w;
                out->action   = RB_AUTOBOOST_ACT_BOOST;
                out->watts    = boost_w;
                out->kick_us  = RB_AUTOBOOST_KICK_US;
            }
        }
        return 0;
    }

    if (ctx->state == RB_AUTOBOOST_THERMAL) {
        if (quiet) {
            ctx->idle_ticks++;
            if (ctx->idle_ticks >= RB_AUTOBOOST_EXIT_TICKS) {
                ctx->state      = RB_AUTOBOOST_IDLE;
                ctx->idle_ticks = 0u;
                ctx->active_w   = 0u;
                out->action     = RB_AUTOBOOST_ACT_RESTORE;
            }
            return 0;
        }
        ctx->idle_ticks = 0u;
        if (loaded && peak_temp <= RB_AUTOBOOST_TEMP_CLEAR_CC) {
            ctx->state    = RB_AUTOBOOST_BOOST;
            ctx->active_w = boost_w;
            out->action   = RB_AUTOBOOST_ACT_BOOST;
            out->watts    = boost_w;
            out->kick_us  = RB_AUTOBOOST_KICK_US;
        }
        return 0;
    }

    return 0;
}

#ifdef __cplusplus
}
#endif

#endif /* RB_AUTOBOOST_H */
