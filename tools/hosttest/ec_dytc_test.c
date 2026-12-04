/* SPDX-License-Identifier: MIT */
/* Host tests for src/common/rb_ec_dytc.h (Lenovo IdeaPad VPC0 DYTC & GBMD). */
#include <stdio.h>
#include <stdint.h>

#include "rb_ec_dytc.h"

static int f_cnt;
#define CHECK(c) do { if (!(c)) { printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); f_cnt++; } } while (0)

int ec_dytc_tests(void)
{
    f_cnt = 0;

    /* 1. Exact bit patterns match upstream Linux ideapad-laptop.c / Arch Wiki. */
    CHECK(RB_DYTC_DISABLE_CQL      == 0x000F1001u);
    CHECK(RB_DYTC_ENABLE_CQL       == 0x001F1001u);
    CHECK(RB_DYTC_SET_QUIET        == 0x0013B001u);
    CHECK(RB_DYTC_SET_PERFORM      == 0x0012B001u);
    CHECK(RB_DYTC_SET_BALANCED_ALT == 0x000FB001u);
    CHECK(RB_DYTC_CMD_RESET        == 0x000001FFu);

    /* 2. DYTC_CMD_QUERY parsing across versions and edge cases. */
    struct rb_dytc_query q;
    rb_dytc_parse_query(0x00000000u, &q);
    CHECK(q.enabled == 0u && q.rev == 0u && q.supported == 0u);

    rb_dytc_parse_query(0xFFFFFFFFu, &q);
    CHECK(q.enabled == 0u && q.rev == 0u && q.supported == 0u);

    /* DYTC rev 5, subrev 0x001, enabled=1 -> supported. */
    rb_dytc_parse_query((5u << 28) | (0x001u << 16) | (1u << 8) | 1u, &q);
    CHECK(q.enabled == 1u && q.rev == 5u && q.subrev == 1u && q.supported == 1u);

    /* DYTC rev 4, enabled=1 -> supported (IdeaPad 5 Pro / Slim). */
    rb_dytc_parse_query((4u << 28) | (0x002u << 16) | (1u << 8), &q);
    CHECK(q.enabled == 1u && q.rev == 4u && q.subrev == 2u && q.supported == 1u);

    /* DYTC rev 3, enabled=1 -> rejected (too old). */
    rb_dytc_parse_query((3u << 28) | (1u << 8), &q);
    CHECK(q.enabled == 1u && q.rev == 3u && q.supported == 0u);

    /* DYTC rev 6, enabled=0 -> rejected (disabled in firmware). */
    rb_dytc_parse_query((6u << 28), &q);
    CHECK(q.enabled == 0u && q.rev == 6u && q.supported == 0u);

    /* 3. DYTC_CMD_GET parsing & profile round-trip. */
    uint32_t func = 0, mode = 0;
    rb_dytc_parse_get((RB_DYTC_MODE_BALANCE << 12) | (RB_DYTC_FUNC_MMC << 8) | 1u, &func, &mode);
    CHECK(func == RB_DYTC_FUNC_MMC && mode == RB_DYTC_MODE_BALANCE);
    CHECK(rb_dytc_mode_to_profile(mode) == RB_EC_PROF_BALANCED);

    rb_dytc_parse_get((RB_DYTC_MODE_LOW_POWER << 12) | (RB_DYTC_FUNC_CQL << 8), &func, &mode);
    CHECK(func == RB_DYTC_FUNC_CQL && mode == RB_DYTC_MODE_LOW_POWER);
    CHECK(rb_dytc_mode_to_profile(mode) == RB_EC_PROF_QUIET);

    rb_dytc_parse_get((RB_DYTC_MODE_PERFORM << 12) | (RB_DYTC_FUNC_STD << 8), &func, &mode);
    CHECK(func == RB_DYTC_FUNC_STD && mode == RB_DYTC_MODE_PERFORM);
    CHECK(rb_dytc_mode_to_profile(mode) == RB_EC_PROF_PERFORMANCE);
    CHECK(rb_dytc_mode_to_profile(0u) == RB_EC_PROF_UNKNOWN);
    CHECK(rb_dytc_mode_to_profile(9u) == RB_EC_PROF_UNKNOWN);

    CHECK(rb_dytc_profile_to_mode(RB_EC_PROF_QUIET) == RB_DYTC_MODE_LOW_POWER);
    CHECK(rb_dytc_profile_to_mode(RB_EC_PROF_BALANCED) == RB_DYTC_MODE_BALANCE);
    CHECK(rb_dytc_profile_to_mode(RB_EC_PROF_PERFORMANCE) == RB_DYTC_MODE_PERFORM);
    CHECK(rb_dytc_profile_to_mode(RB_EC_PROF_UNKNOWN) == 0u);
    CHECK(rb_dytc_profile_to_mode(99u) == 0u);

    /* 4. GET sequence: CQL vs non-CQL. */
    struct rb_dytc_seq seq;
    rb_dytc_build_get_seq(RB_DYTC_FUNC_MMC, &seq);
    CHECK(seq.count == 0u);
    rb_dytc_build_get_seq(RB_DYTC_FUNC_STD, &seq);
    CHECK(seq.count == 0u);
    rb_dytc_build_get_seq(RB_DYTC_FUNC_CQL, &seq);
    CHECK(seq.count == 3u && seq.target_idx == 1u);
    CHECK(seq.cmds[0] == RB_DYTC_DISABLE_CQL);
    CHECK(seq.cmds[1] == RB_DYTC_CMD_GET);
    CHECK(seq.cmds[2] == RB_DYTC_ENABLE_CQL);

    /* 5. SET sequence: Balanced (RESET), Quiet & Performance (non-CQL & CQL). */
    CHECK(rb_dytc_build_set_seq(RB_EC_PROF_BALANCED, RB_DYTC_FUNC_MMC, &seq) == 0);
    CHECK(seq.count == 1u && seq.cmds[0] == RB_DYTC_CMD_RESET);
    CHECK(rb_dytc_build_set_seq(RB_EC_PROF_BALANCED, RB_DYTC_FUNC_CQL, &seq) == 0);
    CHECK(seq.count == 1u && seq.cmds[0] == RB_DYTC_CMD_RESET);

    CHECK(rb_dytc_build_set_seq(RB_EC_PROF_QUIET, RB_DYTC_FUNC_MMC, &seq) == 0);
    CHECK(seq.count == 1u && seq.target_idx == 0u && seq.cmds[0] == 0x0013B001u);

    CHECK(rb_dytc_build_set_seq(RB_EC_PROF_PERFORMANCE, RB_DYTC_FUNC_STD, &seq) == 0);
    CHECK(seq.count == 1u && seq.target_idx == 0u && seq.cmds[0] == 0x0012B001u);

    CHECK(rb_dytc_build_set_seq(RB_EC_PROF_PERFORMANCE, RB_DYTC_FUNC_CQL, &seq) == 0);
    CHECK(seq.count == 3u && seq.target_idx == 1u);
    CHECK(seq.cmds[0] == 0x000F1001u && seq.cmds[1] == 0x0012B001u && seq.cmds[2] == 0x001F1001u);

    CHECK(rb_dytc_build_set_seq(RB_EC_PROF_QUIET, RB_DYTC_FUNC_CQL, &seq) == 0);
    CHECK(seq.count == 3u && seq.target_idx == 1u);
    CHECK(seq.cmds[0] == 0x000F1001u && seq.cmds[1] == 0x0013B001u && seq.cmds[2] == 0x001F1001u);

    CHECK(rb_dytc_build_set_seq(RB_EC_PROF_UNKNOWN, RB_DYTC_FUNC_MMC, &seq) == -1);
    CHECK(rb_dytc_build_set_seq(4u, RB_DYTC_FUNC_MMC, &seq) == -1);

    /* Balanced fallback sequence. */
    rb_dytc_build_balanced_alt_seq(RB_DYTC_FUNC_MMC, &seq);
    CHECK(seq.count == 1u && seq.cmds[0] == 0x000FB001u);
    rb_dytc_build_balanced_alt_seq(RB_DYTC_FUNC_CQL, &seq);
    CHECK(seq.count == 3u && seq.target_idx == 1u && seq.cmds[1] == 0x000FB001u);

    /* 6. GBMD battery mode bits & SBMC mutually exclusive sequences. */
    const uint32_t gbmd = (1u << 2) | (1u << 5) | (1u << 17);
    CHECK(rb_gbmd_rapid_charge(gbmd) == 1u);
    CHECK(rb_gbmd_conservation(gbmd) == 1u);
    CHECK(rb_gbmd_rapid_supported(gbmd) == 1u);
    CHECK(rb_gbmd_conservation(0u) == 0u);
    CHECK(rb_gbmd_rapid_charge(1u << 5) == 0u);

    uint32_t scmds[2] = { 0, 0 };
    uint32_t scnt = 0;
    rb_sbmc_build_conservation_seq(1u, 1u, scmds, &scnt);
    CHECK(scnt == 2u && scmds[0] == RB_SBMC_RAPID_CHARGE_OFF && scmds[1] == RB_SBMC_CONSERVATION_ON);
    rb_sbmc_build_conservation_seq(1u, 0u, scmds, &scnt);
    CHECK(scnt == 1u && scmds[0] == RB_SBMC_CONSERVATION_ON);
    rb_sbmc_build_conservation_seq(0u, 1u, scmds, &scnt);
    CHECK(scnt == 1u && scmds[0] == RB_SBMC_CONSERVATION_OFF);

    rb_sbmc_build_rapid_seq(1u, scmds, &scnt);
    CHECK(scnt == 2u && scmds[0] == RB_SBMC_CONSERVATION_OFF && scmds[1] == RB_SBMC_RAPID_CHARGE_ON);
    rb_sbmc_build_rapid_seq(0u, scmds, &scnt);
    CHECK(scnt == 1u && scmds[0] == RB_SBMC_RAPID_CHARGE_OFF);

    printf("ec_dytc: DYTC v4+ query/get/set/CQL & GBMD/SBMC battery sequences: %s\n",
           f_cnt ? "FAILED" : "passed");
    return f_cnt;
}
