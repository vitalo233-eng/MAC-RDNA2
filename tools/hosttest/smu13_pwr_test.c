/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "rb_smu13_pwr.h"

int smu13_pwr_tests(void);

struct fake_pwr {
    uint32_t mp1_base;
    uint32_t pmf_resp, pmf_arg, pmf_spl, pmf_sppt, pmf_fppt, pmf_apu_sppt;
    uint32_t mp1_resp, mp1_arg[6], mp1_spl, mp1_sppt, mp1_fppt, mp1_tctl, mp1_mode;
    uint32_t psmu_resp, psmu_arg[6], psmu_spl;
    uint32_t writes;
    uint32_t msg_writes;
    int      pmf_timeout;
    int      mp1_reject_spl;
    int      ro_regs;
};

static uint32_t fp_rreg(void *ctx, uint32_t byte_off)
{
    struct fake_pwr *f = (struct fake_pwr *)ctx;
    uint32_t dw = byte_off / 4u;
    if (dw < f->mp1_base) return 0xFFFFFFFFu;
    uint32_t rel = dw - f->mp1_base;
    if (rel == RB_PWR_PMF_RESP_DW) return f->pmf_resp;
    if (rel == RB_PWR_PMF_ARG_DW)  return f->pmf_arg;
    if (rel == RB_PWR_MP1_RESP_DW) return f->mp1_resp;
    if (rel >= RB_PWR_MP1_ARG0_DW && rel < RB_PWR_MP1_ARG0_DW + 6u)
        return f->mp1_arg[rel - RB_PWR_MP1_ARG0_DW];
    if (rel == RB_PWR_PSMU_RESP_DW) return f->psmu_resp;
    if (rel >= RB_PWR_PSMU_ARG0_DW && rel < RB_PWR_PSMU_ARG0_DW + 6u)
        return f->psmu_arg[rel - RB_PWR_PSMU_ARG0_DW];
    return 0u;
}

static void fp_wreg(void *ctx, uint32_t byte_off, uint32_t val)
{
    struct fake_pwr *f = (struct fake_pwr *)ctx;
    uint32_t dw = byte_off / 4u;
    f->writes++;
    if (f->ro_regs) return;
    if (dw < f->mp1_base) return;
    uint32_t rel = dw - f->mp1_base;

    if (rel == RB_PWR_PMF_RESP_DW) { f->pmf_resp = val; return; }
    if (rel == RB_PWR_PMF_ARG_DW)  { f->pmf_arg = val; return; }
    if (rel == RB_PWR_PMF_MSG_DW) {
        f->msg_writes++;
        if (f->pmf_timeout) { f->pmf_resp = 0u; return; }
        switch (val) {
        case RB_PMF_MSG_GET_SPL:           f->pmf_arg = f->pmf_spl;  f->pmf_resp = RB_PWR_RESP_OK; break;
        case RB_PMF_MSG_GET_SPPT:          f->pmf_arg = f->pmf_sppt; f->pmf_resp = RB_PWR_RESP_OK; break;
        case RB_PMF_MSG_GET_FPPT:          f->pmf_arg = f->pmf_fppt; f->pmf_resp = RB_PWR_RESP_OK; break;
        case RB_PMF_MSG_SET_SPL:           f->pmf_spl = f->pmf_arg;  f->pmf_resp = RB_PWR_RESP_OK; break;
        case RB_PMF_MSG_SET_SPPT:          f->pmf_sppt = f->pmf_arg; f->pmf_resp = RB_PWR_RESP_OK; break;
        case RB_PMF_MSG_SET_FPPT:          f->pmf_fppt = f->pmf_arg; f->pmf_resp = RB_PWR_RESP_OK; break;
        case RB_PMF_MSG_SET_SPPT_APU_ONLY: f->pmf_apu_sppt = f->pmf_arg; f->pmf_resp = RB_PWR_RESP_OK; break;
        default:                           f->pmf_resp = RB_PWR_RESP_UNKNOWN; break;
        }
        return;
    }

    if (rel == RB_PWR_MP1_RESP_DW) { f->mp1_resp = val; return; }
    if (rel >= RB_PWR_MP1_ARG0_DW && rel < RB_PWR_MP1_ARG0_DW + 6u) {
        f->mp1_arg[rel - RB_PWR_MP1_ARG0_DW] = val;
        return;
    }
    if (rel == RB_PWR_MP1_MSG_DW) {
        f->msg_writes++;
        switch (val) {
        case RB_RYZ_MSG_TEST:              f->mp1_resp = RB_PWR_RESP_OK; break;
        case RB_RYZ_MP1_SET_SPL:
            if (f->mp1_reject_spl) { f->mp1_resp = RB_PWR_RESP_UNKNOWN; break; }
            f->mp1_spl = f->mp1_arg[0]; f->mp1_resp = RB_PWR_RESP_OK; break;
        case RB_RYZ_MP1_SET_SPPT:          f->mp1_sppt = f->mp1_arg[0]; f->mp1_resp = RB_PWR_RESP_OK; break;
        case RB_RYZ_MP1_SET_FPPT:          f->mp1_fppt = f->mp1_arg[0]; f->mp1_resp = RB_PWR_RESP_OK; break;
        case RB_RYZ_MP1_SET_TCTL_TEMP:     f->mp1_tctl = f->mp1_arg[0]; f->mp1_resp = RB_PWR_RESP_OK; break;
        case RB_RYZ_MP1_SET_APU_SPPT:      f->mp1_resp = RB_PWR_RESP_OK; break;
        case RB_RYZ_MP1_SET_APU_SKIN_TEMP: f->mp1_resp = RB_PWR_RESP_OK; break;
        case RB_RYZ_MP1_SET_STT_LIMIT:     f->mp1_resp = RB_PWR_RESP_OK; break;
        case RB_RYZ_MP1_SET_MAX_PERF:      f->mp1_mode = 1u; f->mp1_resp = RB_PWR_RESP_OK; break;
        case RB_RYZ_MP1_SET_POWER_SAVING:  f->mp1_mode = 2u; f->mp1_resp = RB_PWR_RESP_OK; break;
        default:                           f->mp1_resp = RB_PWR_RESP_UNKNOWN; break;
        }
        return;
    }

    if (rel == RB_PWR_PSMU_RESP_DW) { f->psmu_resp = val; return; }
    if (rel >= RB_PWR_PSMU_ARG0_DW && rel < RB_PWR_PSMU_ARG0_DW + 6u) {
        f->psmu_arg[rel - RB_PWR_PSMU_ARG0_DW] = val;
        return;
    }
    if (rel == RB_PWR_PSMU_MSG_DW) {
        f->msg_writes++;
        switch (val) {
        case RB_RYZ_MSG_TEST:     f->psmu_resp = RB_PWR_RESP_OK; break;
        case RB_RYZ_PSMU_SET_SPL: f->psmu_spl = f->psmu_arg[0]; f->psmu_resp = RB_PWR_RESP_OK; break;
        default:                  f->psmu_resp = RB_PWR_RESP_UNKNOWN; break;
        }
        return;
    }
}

static void fp_delay(void *ctx, uint32_t us) { (void)ctx; (void)us; }

int smu13_pwr_tests(void)
{
    int fail = 0;
    struct fake_pwr f;
    struct rb_hw hw;
    struct rb_smu13_pwr_probe_res pr;
    struct rb_smu13_pwr_req req;
    struct rb_smu13_pwr_set_res sr;

    /* 1. Verify clamping safety bounds */
    memset(&req, 0, sizeof(req));
    req.spl_mw = 999999u; req.opn_w = 54u; req.tctl_c = 120u;
    uint32_t spl, sppt, fppt, tctl;
    rb_pwr_clamp_req(&req, &spl, &sppt, &fppt, &tctl);
    if (spl != 54000u || sppt != 60000u || fppt != 65000u || tctl != 95u) {
        printf("FAIL smu13_pwr: upper clamp got %u/%u/%u/%u\n", spl, sppt, fppt, tctl);
        fail++;
    }
    req.spl_mw = 5000u; req.sppt_mw = 10000u; req.fppt_mw = 12000u; req.tctl_c = 40u;
    rb_pwr_clamp_req(&req, &spl, &sppt, &fppt, &tctl);
    if (spl != 15000u || sppt != 15000u || fppt != 15000u || tctl != 70u) {
        printf("FAIL smu13_pwr: lower clamp got %u/%u/%u/%u\n", spl, sppt, fppt, tctl);
        fail++;
    }

    /* 2. Blocked/read-only mailboxes: ZERO MSG writes guaranteed */
    memset(&f, 0, sizeof(f));
    f.mp1_base = 0x16000u;
    f.pmf_resp = 0u; f.mp1_resp = 0xFFFFFFFFu; f.psmu_resp = 0u; f.ro_regs = 1;
    memset(&hw, 0, sizeof(hw));
    hw.ctx = &f; hw.mmio_len = 0x80000u; hw.rreg = fp_rreg; hw.wreg = fp_wreg; hw.delay_us = fp_delay;
    if (rb_smu13_pwr_probe(&hw, f.mp1_base, &pr) != RB_PWR_E_INACTIVE || f.msg_writes != 0u || pr.avail_mask != 0u) {
        printf("FAIL smu13_pwr: blocked probe sent %u msgs\n", f.msg_writes);
        fail++;
    }

    /* 2b. Cold-boot MP1/PSMU (RESP==0, ARG0 writable): TestMessage wakes both */
    memset(&f, 0, sizeof(f));
    f.mp1_base = 0x16000u;
    f.pmf_resp = 0u; f.mp1_resp = 0u; f.psmu_resp = 0u;
    if (rb_smu13_pwr_probe(&hw, f.mp1_base, &pr) != RB_PWR_OK ||
        pr.avail_mask != (RB_PWR_MB_MP1 | RB_PWR_MB_PSMU) ||
        f.mp1_resp != RB_PWR_RESP_OK || f.psmu_resp != RB_PWR_RESP_OK) {
        printf("FAIL smu13_pwr: cold-boot probe failed mask=0x%x\n", pr.avail_mask);
        fail++;
    }

    /* 3. PMF + MP1 both active: probe reads live limits, set updates both */
    memset(&f, 0, sizeof(f));
    f.mp1_base = 0x16000u;
    f.pmf_resp = RB_PWR_RESP_OK; f.pmf_spl = 25000u; f.pmf_sppt = 30000u; f.pmf_fppt = 45000u;
    f.mp1_resp = RB_PWR_RESP_OK;
    f.psmu_resp = RB_PWR_RESP_OK;
    if (rb_smu13_pwr_probe(&hw, f.mp1_base, &pr) != RB_PWR_OK ||
        pr.avail_mask != (RB_PWR_MB_PMF | RB_PWR_MB_MP1 | RB_PWR_MB_PSMU) ||
        pr.pmf_spl_mw != 25000u || pr.pmf_sppt_mw != 30000u || pr.pmf_fppt_mw != 45000u) {
        printf("FAIL smu13_pwr: probe mismatch mask=0x%x spl=%u\n", pr.avail_mask, pr.pmf_spl_mw);
        fail++;
    }
    memset(&req, 0, sizeof(req));
    req.spl_mw = 45000u; req.sppt_mw = 51000u; req.fppt_mw = 54000u; req.tctl_c = 90u; req.opn_w = 54u;
    if (rb_smu13_pwr_set(&hw, f.mp1_base, &req, &sr) != RB_PWR_OK ||
        sr.applied_mask != (RB_PWR_MB_PMF | RB_PWR_MB_MP1) ||
        f.pmf_spl != 45000u || f.pmf_sppt != 51000u || f.pmf_fppt != 54000u ||
        f.mp1_spl != 45000u || f.mp1_sppt != 51000u || f.mp1_fppt != 54000u ||
        f.mp1_tctl != 90u || f.mp1_mode != 1u) {
        printf("FAIL smu13_pwr: set failed mask=0x%x pmf=%u mp1=%u mode=%u\n",
               sr.applied_mask, f.pmf_spl, f.mp1_spl, f.mp1_mode);
        fail++;
    }

    /* 4. PSMU fallback when PMF inactive and MP1 rejects SPL */
    memset(&f, 0, sizeof(f));
    f.mp1_base = 0x16000u;
    f.pmf_resp = 0u; f.mp1_resp = RB_PWR_RESP_OK; f.mp1_reject_spl = 1; f.psmu_resp = RB_PWR_RESP_OK;
    if (rb_smu13_pwr_set(&hw, f.mp1_base, &req, &sr) != RB_PWR_OK ||
        sr.applied_mask != RB_PWR_MB_PSMU || f.psmu_spl != 45000u) {
        printf("FAIL smu13_pwr: PSMU fallback failed mask=0x%x spl=%u\n", sr.applied_mask, f.psmu_spl);
        fail++;
    }

    /* 5. Out-of-bounds MMIO window refusal */
    hw.mmio_len = 0x58000u; /* excludes +0xA18 */
    f.writes = 0u;
    if (rb_smu13_pwr_probe(&hw, f.mp1_base, &pr) != RB_PWR_E_INACTIVE || f.writes != 0u) {
        printf("FAIL smu13_pwr: OOB wrote %u times\n", f.writes);
        fail++;
    }

    if (!fail) {
        printf("smu13_pwr: PMF/MP1/PSMU mailboxes, safety clamps, OOB guards: passed\n");
    }
    return fail;
}
