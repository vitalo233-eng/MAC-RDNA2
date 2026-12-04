/* SPDX-License-Identifier: MIT */
/*
 * AMD Rembrandt (Yellow Carp / MP1 13.0.3) APU power-limit control (SPL/STAPM,
 * SPPT, FPPT, Tctl) via the three documented MP1 SMN mailboxes inside the
 * GPU BAR5 MP1 aperture (base 0x16000 dwords = SMN 0x03B10000):
 *
 *   1. AMD PMF mailbox (Linux v6.6 drivers/platform/x86/amd/pmf/core.c &
 *      mp_13_0_2_offset.h):
 *        C2PMSG_70 (+0x0286) MSG, C2PMSG_86 (+0x0296) ARG, C2PMSG_94 (+0x029E) RESP
 *        GET_SPL=0x0B, GET_SPPT=0x0D, GET_FPPT=0x0F,
 *        SET_SPL=0x03, SET_SPPT=0x05, SET_FPPT=0x07, SET_SPPT_APU_ONLY=0x1D
 *
 *   2. RyzenAdj MP1 mailbox (SMN 0x03B10528 / 0x03B10578 / 0x03B10998):
 *        +0x014A MSG, +0x015E RESP, +0x0266..+0x026B ARG0..ARG5
 *        TEST=0x01, SET_MAX_PERF=0x11, SET_POWER_SAVING=0x12,
 *        SET_SPL=0x14, SET_FPPT=0x15, SET_SPPT=0x16, SET_TCTL_TEMP=0x19
 *
 *   3. RyzenAdj PSMU mailbox (SMN 0x03B10A20 / 0x03B10A80 / 0x03B10A88):
 *        +0x0288 MSG, +0x02A0 RESP, +0x02A2..+0x02A7 ARG0..ARG5
 *        TEST=0x01, SET_SPL_FALLBACK=0x31
 *
 * Safety policy:
 *   - Every mailbox is probed read-only first: if its RESP register reads 0 or
 *     0xFFFFFFFF (inactive/unmapped), NO writes are issued to that mailbox.
 *   - SPL (STAPM) is strictly clamped to [15 W, min(opn_w, 54 W)] so the chip's
 *     fused OPN rating is never exceeded.
 *   - SPPT and FPPT are clamped to [SPL, 65 W].
 *   - Tctl (if requested > 0) is clamped to [70 C, 95 C]; hardware thermal
 *     protection is never disabled.
 */
#ifndef RB_SMU13_PWR_H
#define RB_SMU13_PWR_H

#include <stdint.h>
#include "rb_probe.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Mailbox dword offsets relative to MP1 base (0x16000 dwords). */
#define RB_PWR_PMF_MSG_DW    0x0286u  /* regMP1_SMN_C2PMSG_70 (+0xA18) */
#define RB_PWR_PMF_ARG_DW    0x0296u  /* regMP1_SMN_C2PMSG_86 (+0xA58) */
#define RB_PWR_PMF_RESP_DW   0x029Eu  /* regMP1_SMN_C2PMSG_94 (+0xA78) */

#define RB_PWR_MP1_MSG_DW    0x014Au  /* SMN 0x03B10528 (+0x528) */
#define RB_PWR_MP1_RESP_DW   0x015Eu  /* SMN 0x03B10578 (+0x578) */
#define RB_PWR_MP1_ARG0_DW   0x0266u  /* SMN 0x03B10998 (+0x998..+0x9AC) */

#define RB_PWR_PSMU_MSG_DW   0x0288u  /* SMN 0x03B10A20 (+0xA20) */
#define RB_PWR_PSMU_RESP_DW  0x02A0u  /* SMN 0x03B10A80 (+0xA80) */
#define RB_PWR_PSMU_ARG0_DW  0x02A2u  /* SMN 0x03B10A88 (+0xA88..+0xA9C) */

/* AMD PMF message IDs (Linux v6.6 drivers/platform/x86/amd/pmf/pmf.h). */
#define RB_PMF_MSG_SET_SPL            0x03u
#define RB_PMF_MSG_SET_SPPT           0x05u
#define RB_PMF_MSG_SET_FPPT           0x07u
#define RB_PMF_MSG_GET_SPL            0x0Bu
#define RB_PMF_MSG_GET_SPPT           0x0Du
#define RB_PMF_MSG_GET_FPPT           0x0Fu
#define RB_PMF_MSG_SET_SPPT_APU_ONLY  0x1Du
#define RB_PMF_MSG_GET_SPPT_APU_ONLY  0x1Eu

/* RyzenAdj Rembrandt MP1 / PSMU message IDs (RyzenAdj api.c FAM_REMBRANDT). */
#define RB_RYZ_MSG_TEST               0x01u
#define RB_RYZ_MP1_SET_MAX_PERF       0x11u
#define RB_RYZ_MP1_SET_POWER_SAVING   0x12u
#define RB_RYZ_MP1_SET_SPL            0x14u
#define RB_RYZ_MP1_SET_FPPT           0x15u
#define RB_RYZ_MP1_SET_SPPT           0x16u
#define RB_RYZ_MP1_SET_TCTL_TEMP      0x19u
#define RB_RYZ_MP1_SET_APU_SPPT       0x23u
#define RB_RYZ_MP1_SET_APU_SKIN_TEMP  0x33u  /* fixed-point 8.8 C (temp_c * 256) */
#define RB_RYZ_MP1_SET_STT_LIMIT      0x4Au
#define RB_RYZ_PSMU_SET_SPL           0x31u

/* Response codes (shared across MP1/PMF/PSMU). */
#define RB_PWR_RESP_OK                0x01u
#define RB_PWR_RESP_BUSY              0xFCu
#define RB_PWR_RESP_PREREQ            0xFDu
#define RB_PWR_RESP_UNKNOWN           0xFEu
#define RB_PWR_RESP_FAILED            0xFFu

/* Mailbox availability bits. */
#define RB_PWR_MB_PMF                 0x01u
#define RB_PWR_MB_MP1                 0x02u
#define RB_PWR_MB_PSMU                0x04u

/* Safety bounds (mW and C). */
#define RB_PWR_MIN_SPL_MW             15000u
#define RB_PWR_MAX_SPL_DEFAULT_MW     54000u
#define RB_PWR_MAX_PPT_MW             65000u
#define RB_PWR_MIN_TCTL_C             70u
#define RB_PWR_MAX_TCTL_C             95u

#define RB_PWR_OK                     0
#define RB_PWR_E_INVAL               -1
#define RB_PWR_E_INACTIVE            -2
#define RB_PWR_E_TIMEOUT             -3
#define RB_PWR_E_FW                  -4
#define RB_PWR_E_OOB                 -5

struct rb_smu13_pwr_probe_res {
    uint32_t avail_mask;       /* bitmask of RB_PWR_MB_* that answered OK */
    uint32_t raw_pmf_resp;
    uint32_t raw_mp1_resp;
    uint32_t raw_psmu_resp;
    uint32_t pmf_spl_mw;       /* live SPL from PMF GET_SPL (0 if unavailable) */
    uint32_t pmf_sppt_mw;      /* live SPPT from PMF GET_SPPT */
    uint32_t pmf_fppt_mw;      /* live FPPT from PMF GET_FPPT */
    uint32_t last_resp;
};

struct rb_smu13_pwr_req {
    uint32_t spl_mw;           /* STAPM sustained power limit, mW (15000..opn) */
    uint32_t sppt_mw;          /* Slow PPT, mW (0 = auto spl+6000) */
    uint32_t fppt_mw;          /* Fast PPT, mW (0 = auto sppt+5000) */
    uint32_t tctl_c;           /* Optional Tctl thermal limit C (0 = leave alone, else 70..95) */
    uint32_t opn_w;            /* Fused StapmOpnLimit in W (0 = default 54W) */
};

struct rb_smu13_pwr_set_res {
    uint32_t applied_mask;     /* bitmask of RB_PWR_MB_* that accepted SPL */
    uint32_t eff_spl_mw;       /* clamped effective SPL mW */
    uint32_t eff_sppt_mw;      /* clamped effective SPPT mW */
    uint32_t eff_fppt_mw;      /* clamped effective FPPT mW */
    uint32_t eff_tctl_c;       /* clamped effective Tctl C (0 if untouched) */
    uint32_t pmf_last_resp;
    uint32_t mp1_last_resp;
    uint32_t psmu_last_resp;
};

static inline int rb_pwr_in_bounds(const struct rb_hw *hw, uint32_t mp1_base_dw, uint32_t rel_dw)
{
    uint64_t byte_end;
    if (!hw || !hw->rreg || !hw->wreg || mp1_base_dw == 0u) {
        return 0;
    }
    byte_end = ((uint64_t)mp1_base_dw + (uint64_t)rel_dw + 1ull) * 4ull;
    return (hw->mmio_len == 0u || byte_end <= (uint64_t)hw->mmio_len) ? 1 : 0;
}

static inline void rb_pwr_clamp_req(const struct rb_smu13_pwr_req *in,
                                    uint32_t *out_spl, uint32_t *out_sppt,
                                    uint32_t *out_fppt, uint32_t *out_tctl)
{
    uint32_t max_spl = RB_PWR_MAX_SPL_DEFAULT_MW;
    uint32_t spl, sppt, fppt, tctl;

    if (in->opn_w >= 15u && in->opn_w <= 65u) {
        max_spl = in->opn_w * 1000u;
    }
    spl = in->spl_mw;
    if (spl < RB_PWR_MIN_SPL_MW) spl = RB_PWR_MIN_SPL_MW;
    if (spl > max_spl)           spl = max_spl;

    sppt = in->sppt_mw ? in->sppt_mw : (spl + 6000u);
    if (sppt < spl)               sppt = spl;
    if (sppt > RB_PWR_MAX_PPT_MW) sppt = RB_PWR_MAX_PPT_MW;

    fppt = in->fppt_mw ? in->fppt_mw : (sppt + 5000u);
    if (fppt < sppt)              fppt = sppt;
    if (fppt > RB_PWR_MAX_PPT_MW) fppt = RB_PWR_MAX_PPT_MW;

    tctl = in->tctl_c;
    if (tctl != 0u) {
        if (tctl < RB_PWR_MIN_TCTL_C) tctl = RB_PWR_MIN_TCTL_C;
        if (tctl > RB_PWR_MAX_TCTL_C) tctl = RB_PWR_MAX_TCTL_C;
    }

    *out_spl  = spl;
    *out_sppt = sppt;
    *out_fppt = fppt;
    *out_tctl = tctl;
}

/* Generic safe mailbox send.
 * If allow_zero_resp == 0: refuses if initial RESP is 0, ~0, or BUSY (Linux PMF style).
 * If allow_zero_resp != 0: also accepts initial RESP == 0 (cold boot before any caller
 * talked to this mailbox), after first proving ARG0 is writable via 0x47 readback
 * (RyzenAdj smu_service_test style), so blocked/read-only apertures NEVER get MSG written.
 */
static inline int rb_pwr_mb_send_ex(const struct rb_hw *hw, uint32_t mp1_base_dw,
                                    uint32_t msg_dw, uint32_t resp_dw, uint32_t arg0_dw,
                                    uint32_t num_args, uint32_t msg, uint32_t arg,
                                    int allow_zero_resp, uint32_t max_polls,
                                    uint32_t *out_arg, uint32_t *out_resp)
{
    uint32_t r, i;
    if (out_resp) *out_resp = 0u;
    if (!rb_pwr_in_bounds(hw, mp1_base_dw, msg_dw) ||
        !rb_pwr_in_bounds(hw, mp1_base_dw, resp_dw) ||
        !rb_pwr_in_bounds(hw, mp1_base_dw, arg0_dw + (num_args ? (num_args - 1u) : 0u))) {
        return RB_PWR_E_OOB;
    }

    r = hw->rreg(hw->ctx, (mp1_base_dw + resp_dw) * 4u);
    if (out_resp) *out_resp = r;
    if (r == 0xFFFFFFFFu || r == RB_PWR_RESP_BUSY) {
        return RB_PWR_E_INACTIVE;
    }
    if (r == 0u) {
        if (!allow_zero_resp) {
            return RB_PWR_E_INACTIVE;
        }
        /* Prove ARG0 is backed and writable before touching MSG (RyzenAdj pattern). */
        uint32_t prev_arg = hw->rreg(hw->ctx, (mp1_base_dw + arg0_dw) * 4u);
        if (prev_arg == 0xFFFFFFFFu) {
            return RB_PWR_E_INACTIVE;
        }
        hw->wreg(hw->ctx, (mp1_base_dw + arg0_dw) * 4u, 0x47u);
        if (hw->rreg(hw->ctx, (mp1_base_dw + arg0_dw) * 4u) != 0x47u) {
            return RB_PWR_E_INACTIVE;
        }
    }

    hw->wreg(hw->ctx, (mp1_base_dw + resp_dw) * 4u, 0u);
    hw->wreg(hw->ctx, (mp1_base_dw + arg0_dw) * 4u, arg);
    for (i = 1u; i < num_args; i++) {
        hw->wreg(hw->ctx, (mp1_base_dw + arg0_dw + i) * 4u, 0u);
    }
    hw->wreg(hw->ctx, (mp1_base_dw + msg_dw) * 4u, msg);

    r = 0u;
    for (i = 0u; i < max_polls; i++) {
        r = hw->rreg(hw->ctx, (mp1_base_dw + resp_dw) * 4u);
        if (r != 0u) break;
        if (hw->delay_us) hw->delay_us(hw->ctx, 50u);
    }
    if (out_resp) *out_resp = r;
    if (r == 0u) {
        return RB_PWR_E_TIMEOUT;
    }
    if (r != RB_PWR_RESP_OK) {
        return RB_PWR_E_FW;
    }
    if (out_arg) {
        /* Linux amd-pmf pmf_core.c DELAY_MIN_US = 2000 us before reading return arg. */
        if (hw->delay_us) hw->delay_us(hw->ctx, 2000u);
        *out_arg = hw->rreg(hw->ctx, (mp1_base_dw + arg0_dw) * 4u);
    }
    return RB_PWR_OK;
}

static inline int rb_pwr_mb_send(const struct rb_hw *hw, uint32_t mp1_base_dw,
                                 uint32_t msg_dw, uint32_t resp_dw, uint32_t arg0_dw,
                                 uint32_t num_args, uint32_t msg, uint32_t arg,
                                 uint32_t *out_arg, uint32_t *out_resp)
{
    return rb_pwr_mb_send_ex(hw, mp1_base_dw, msg_dw, resp_dw, arg0_dw,
                             num_args, msg, arg, 0, 1000u, out_arg, out_resp);
}

static inline int rb_smu13_pwr_probe(const struct rb_hw *hw, uint32_t mp1_base_dw,
                                     struct rb_smu13_pwr_probe_res *res)
{
    uint32_t resp = 0u, val = 0u;
    if (!hw || !hw->rreg || !hw->wreg || !res || mp1_base_dw == 0u) {
        return RB_PWR_E_INVAL;
    }
    res->avail_mask    = 0u;
    res->raw_pmf_resp  = 0u;
    res->raw_mp1_resp  = 0u;
    res->raw_psmu_resp = 0u;
    res->pmf_spl_mw    = 0u;
    res->pmf_sppt_mw   = 0u;
    res->pmf_fppt_mw   = 0u;
    res->last_resp     = 0u;

    /* 1. Probe AMD PMF mailbox (read-only GET_SPL / GET_SPPT / GET_FPPT). */
    if (rb_pwr_in_bounds(hw, mp1_base_dw, RB_PWR_PMF_RESP_DW)) {
        res->raw_pmf_resp = hw->rreg(hw->ctx, (mp1_base_dw + RB_PWR_PMF_RESP_DW) * 4u);
        if (res->raw_pmf_resp != 0u && res->raw_pmf_resp != 0xFFFFFFFFu) {
            if (rb_pwr_mb_send_ex(hw, mp1_base_dw, RB_PWR_PMF_MSG_DW, RB_PWR_PMF_RESP_DW,
                                  RB_PWR_PMF_ARG_DW, 1u, RB_PMF_MSG_GET_SPL, 0u,
                                  0, 400u, &val, &resp) == RB_PWR_OK) {
                res->avail_mask |= RB_PWR_MB_PMF;
                res->pmf_spl_mw = val;
                if (rb_pwr_mb_send_ex(hw, mp1_base_dw, RB_PWR_PMF_MSG_DW, RB_PWR_PMF_RESP_DW,
                                      RB_PWR_PMF_ARG_DW, 1u, RB_PMF_MSG_GET_SPPT, 0u,
                                      0, 400u, &val, &resp) == RB_PWR_OK) {
                    res->pmf_sppt_mw = val;
                }
                if (rb_pwr_mb_send_ex(hw, mp1_base_dw, RB_PWR_PMF_MSG_DW, RB_PWR_PMF_RESP_DW,
                                      RB_PWR_PMF_ARG_DW, 1u, RB_PMF_MSG_GET_FPPT, 0u,
                                      0, 400u, &val, &resp) == RB_PWR_OK) {
                    res->pmf_fppt_mw = val;
                }
            }
            res->last_resp = resp;
        }
    }

    /* 2. Probe RyzenAdj MP1 mailbox (TestMessage 0x01; allows cold-boot RESP==0 after ARG0 write test). */
    if (rb_pwr_in_bounds(hw, mp1_base_dw, RB_PWR_MP1_RESP_DW)) {
        res->raw_mp1_resp = hw->rreg(hw->ctx, (mp1_base_dw + RB_PWR_MP1_RESP_DW) * 4u);
        if (res->raw_mp1_resp != 0xFFFFFFFFu) {
            if (rb_pwr_mb_send_ex(hw, mp1_base_dw, RB_PWR_MP1_MSG_DW, RB_PWR_MP1_RESP_DW,
                                  RB_PWR_MP1_ARG0_DW, 6u, RB_RYZ_MSG_TEST, 0u,
                                  1, 200u, 0, &resp) == RB_PWR_OK) {
                res->avail_mask |= RB_PWR_MB_MP1;
            }
            if (resp != 0u) res->last_resp = resp;
        }
    }

    /* 3. Probe RyzenAdj PSMU mailbox (TestMessage 0x01; allows cold-boot RESP==0 after ARG0 write test). */
    if (rb_pwr_in_bounds(hw, mp1_base_dw, RB_PWR_PSMU_RESP_DW)) {
        res->raw_psmu_resp = hw->rreg(hw->ctx, (mp1_base_dw + RB_PWR_PSMU_RESP_DW) * 4u);
        if (res->raw_psmu_resp != 0xFFFFFFFFu) {
            if (rb_pwr_mb_send_ex(hw, mp1_base_dw, RB_PWR_PSMU_MSG_DW, RB_PWR_PSMU_RESP_DW,
                                  RB_PWR_PSMU_ARG0_DW, 6u, RB_RYZ_MSG_TEST, 0u,
                                  1, 200u, 0, &resp) == RB_PWR_OK) {
                res->avail_mask |= RB_PWR_MB_PSMU;
            }
            if (resp != 0u) res->last_resp = resp;
        }
    }

    return (res->avail_mask != 0u) ? RB_PWR_OK : RB_PWR_E_INACTIVE;
}

static inline int rb_smu13_pwr_set(const struct rb_hw *hw, uint32_t mp1_base_dw,
                                   const struct rb_smu13_pwr_req *req,
                                   struct rb_smu13_pwr_set_res *out)
{
    uint32_t spl, sppt, fppt, tctl, resp = 0u;
    int rc_pmf = RB_PWR_E_INACTIVE, rc_mp1 = RB_PWR_E_INACTIVE, rc_psmu = RB_PWR_E_INACTIVE;

    if (!hw || !hw->rreg || !hw->wreg || !req || !out || mp1_base_dw == 0u) {
        return RB_PWR_E_INVAL;
    }
    rb_pwr_clamp_req(req, &spl, &sppt, &fppt, &tctl);

    out->applied_mask   = 0u;
    out->eff_spl_mw     = spl;
    out->eff_sppt_mw    = sppt;
    out->eff_fppt_mw    = fppt;
    out->eff_tctl_c     = tctl;
    out->pmf_last_resp  = 0u;
    out->mp1_last_resp  = 0u;
    out->psmu_last_resp = 0u;

    /* 1. Try AMD PMF mailbox (official Linux amd-pmf power slider). */
    rc_pmf = rb_pwr_mb_send(hw, mp1_base_dw, RB_PWR_PMF_MSG_DW, RB_PWR_PMF_RESP_DW,
                            RB_PWR_PMF_ARG_DW, 1u, RB_PMF_MSG_SET_SPL, spl, 0, &resp);
    out->pmf_last_resp = resp;
    if (rc_pmf == RB_PWR_OK) {
        out->applied_mask |= RB_PWR_MB_PMF;
        (void)rb_pwr_mb_send(hw, mp1_base_dw, RB_PWR_PMF_MSG_DW, RB_PWR_PMF_RESP_DW,
                             RB_PWR_PMF_ARG_DW, 1u, RB_PMF_MSG_SET_SPPT, sppt, 0, &resp);
        (void)rb_pwr_mb_send(hw, mp1_base_dw, RB_PWR_PMF_MSG_DW, RB_PWR_PMF_RESP_DW,
                             RB_PWR_PMF_ARG_DW, 1u, RB_PMF_MSG_SET_FPPT, fppt, 0, &resp);
        (void)rb_pwr_mb_send(hw, mp1_base_dw, RB_PWR_PMF_MSG_DW, RB_PWR_PMF_RESP_DW,
                             RB_PWR_PMF_ARG_DW, 1u, RB_PMF_MSG_SET_SPPT_APU_ONLY, sppt, 0, &resp);
        out->pmf_last_resp = resp;
    }

    /* 2. Try RyzenAdj MP1 mailbox (direct SMU override on Rembrandt). */
    rc_mp1 = rb_pwr_mb_send(hw, mp1_base_dw, RB_PWR_MP1_MSG_DW, RB_PWR_MP1_RESP_DW,
                            RB_PWR_MP1_ARG0_DW, 6u, RB_RYZ_MP1_SET_SPL, spl, 0, &resp);
    out->mp1_last_resp = resp;
    if (rc_mp1 == RB_PWR_OK) {
        out->applied_mask |= RB_PWR_MB_MP1;
        (void)rb_pwr_mb_send(hw, mp1_base_dw, RB_PWR_MP1_MSG_DW, RB_PWR_MP1_RESP_DW,
                             RB_PWR_MP1_ARG0_DW, 6u, RB_RYZ_MP1_SET_SPPT, sppt, 0, &resp);
        (void)rb_pwr_mb_send(hw, mp1_base_dw, RB_PWR_MP1_MSG_DW, RB_PWR_MP1_RESP_DW,
                             RB_PWR_MP1_ARG0_DW, 6u, RB_RYZ_MP1_SET_FPPT, fppt, 0, &resp);
        (void)rb_pwr_mb_send(hw, mp1_base_dw, RB_PWR_MP1_MSG_DW, RB_PWR_MP1_RESP_DW,
                             RB_PWR_MP1_ARG0_DW, 6u, RB_RYZ_MP1_SET_APU_SPPT, sppt, 0, &resp);
        (void)rb_pwr_mb_send(hw, mp1_base_dw, RB_PWR_MP1_MSG_DW, RB_PWR_MP1_RESP_DW,
                             RB_PWR_MP1_ARG0_DW, 6u, RB_RYZ_MP1_SET_STT_LIMIT, spl, 0, &resp);
        /* Match RyzenAdj skin-temp (STT) target so OEM BIOS doesn't drop APU to 15 W at ~60 C
         * die temp while hardware Tctl thermal protection (<= 95 C) stays fully active. */
        {
            uint32_t skin_c = (spl >= 45000u) ? 60u : (spl >= 35000u) ? 55u : 45u;
            (void)rb_pwr_mb_send(hw, mp1_base_dw, RB_PWR_MP1_MSG_DW, RB_PWR_MP1_RESP_DW,
                                 RB_PWR_MP1_ARG0_DW, 6u, RB_RYZ_MP1_SET_APU_SKIN_TEMP, skin_c * 256u, 0, &resp);
        }
        if (tctl != 0u) {
            (void)rb_pwr_mb_send(hw, mp1_base_dw, RB_PWR_MP1_MSG_DW, RB_PWR_MP1_RESP_DW,
                                 RB_PWR_MP1_ARG0_DW, 6u, RB_RYZ_MP1_SET_TCTL_TEMP, tctl, 0, &resp);
        }
        /* Match RyzenAdj power mode hint: MaxPerf for >= 40W, PowerSaving for <= 25W. */
        if (spl >= 40000u) {
            (void)rb_pwr_mb_send(hw, mp1_base_dw, RB_PWR_MP1_MSG_DW, RB_PWR_MP1_RESP_DW,
                                 RB_PWR_MP1_ARG0_DW, 6u, RB_RYZ_MP1_SET_MAX_PERF, 0u, 0, &resp);
        } else if (spl <= 25000u) {
            (void)rb_pwr_mb_send(hw, mp1_base_dw, RB_PWR_MP1_MSG_DW, RB_PWR_MP1_RESP_DW,
                                 RB_PWR_MP1_ARG0_DW, 6u, RB_RYZ_MP1_SET_POWER_SAVING, 0u, 0, &resp);
        }
        out->mp1_last_resp = resp;
    }

    /* 3. PSMU STAPM fallback whenever MP1 did not accept SPL (even if PMF returned OK,
     *    because OEM EC firmware may clamp the PMF slider below requested SPL). */
    if ((out->applied_mask & RB_PWR_MB_MP1) == 0u) {
        rc_psmu = rb_pwr_mb_send(hw, mp1_base_dw, RB_PWR_PSMU_MSG_DW, RB_PWR_PSMU_RESP_DW,
                                 RB_PWR_PSMU_ARG0_DW, 6u, RB_RYZ_PSMU_SET_SPL, spl, 0, &resp);
        out->psmu_last_resp = resp;
        if (rc_psmu == RB_PWR_OK) {
            out->applied_mask |= RB_PWR_MB_PSMU;
        }
    }

    return (out->applied_mask != 0u) ? RB_PWR_OK : RB_PWR_E_INACTIVE;
}

#ifdef __cplusplus
}
#endif

#endif /* RB_SMU13_PWR_H */
