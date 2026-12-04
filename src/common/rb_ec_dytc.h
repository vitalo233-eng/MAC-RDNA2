/* SPDX-License-Identifier: MIT */
/* Lenovo IdeaPad EC thermal profile protocol (ACPI VPC0 / VPC2004 DYTC + GBMD).
 *
 * Pure freestanding C protocol helpers matching upstream Linux
 * drivers/platform/x86/lenovo/ideapad-laptop.c (DYTC v4+):
 *   - DYTC(0)       : QUERY — bit 8 enabled, bits 16..27 subrev, bits 28..31 rev
 *   - DYTC(2)       : GET   — bits 8..11 func (0=STD, 1=CQL, 11=MMC),
 *                             bits 12..15 mode (3=LOW_POWER, 0xF=BALANCE, 2=PERFORM)
 *   - DYTC(0x1FF)   : RESET — returns EC to Intelligent Cooling / Balanced
 *   - DYTC(set_cmd) : SET   — 1 | (func<<12) | (mode<<16) | (on<<20)
 *
 * When the EC is currently in CQL (lap mode, func=1), GET/SET commands must be
 * bracketed by DISABLE_CQL (0x000F1001) and ENABLE_CQL (0x001F1001), exactly
 * like ideapad-laptop.c's dytc_cql_command().
 *
 * Kernel callers must invoke these helpers strictly on-demand (never at boot
 * and never in a fast polling timer loop).
 */
#ifndef RB_EC_DYTC_H
#define RB_EC_DYTC_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Normalized thermal profile codes shared across kernel, daemon, CLI & GUI. */
enum rb_ec_profile {
    RB_EC_PROF_UNKNOWN     = 0,
    RB_EC_PROF_QUIET       = 1, /* DYTC_MODE_LOW_POWER (3) */
    RB_EC_PROF_BALANCED    = 2, /* DYTC_MODE_BALANCE   (0xF) */
    RB_EC_PROF_PERFORMANCE = 3, /* DYTC_MODE_PERFORM   (2) */
};

/* ACPI method capability bits published as ec_methods_mask. */
#define RB_EC_METH_DYTC  (1u << 0)
#define RB_EC_METH_GPMO  (1u << 1)
#define RB_EC_METH_SPMO  (1u << 2)
#define RB_EC_METH_GBMD  (1u << 3)
#define RB_EC_METH_SBMC  (1u << 4)

/* DYTC commands (ideapad-laptop.c). */
#define RB_DYTC_CMD_QUERY        0x000u
#define RB_DYTC_CMD_SET          0x001u
#define RB_DYTC_CMD_GET          0x002u
#define RB_DYTC_CMD_RESET        0x1FFu

/* DYTC bit positions. */
#define RB_DYTC_QUERY_ENABLE_BIT 8u
#define RB_DYTC_QUERY_SUBREV_BIT 16u
#define RB_DYTC_QUERY_REV_BIT    28u

#define RB_DYTC_GET_FUNCTION_BIT 8u
#define RB_DYTC_GET_MODE_BIT     12u

#define RB_DYTC_SET_FUNCTION_BIT 12u
#define RB_DYTC_SET_MODE_BIT     16u
#define RB_DYTC_SET_VALID_BIT    20u

/* DYTC function codes. */
#define RB_DYTC_FUNC_STD         0u
#define RB_DYTC_FUNC_CQL         1u  /* Lap mode */
#define RB_DYTC_FUNC_MMC         11u /* Desk / user mode */

/* DYTC mode codes. */
#define RB_DYTC_MODE_PERFORM     2u
#define RB_DYTC_MODE_LOW_POWER   3u
#define RB_DYTC_MODE_BALANCE     0xFu

#define RB_DYTC_SET_CMD(func, mode, on)                                     \
    (RB_DYTC_CMD_SET |                                                      \
     (((uint32_t)(func) & 0xFu) << RB_DYTC_SET_FUNCTION_BIT) |              \
     (((uint32_t)(mode) & 0xFu) << RB_DYTC_SET_MODE_BIT) |                  \
     (((uint32_t)(on)   & 0x1u) << RB_DYTC_SET_VALID_BIT))

#define RB_DYTC_DISABLE_CQL      RB_DYTC_SET_CMD(RB_DYTC_FUNC_CQL, RB_DYTC_MODE_BALANCE, 0u) /* 0x000F1001 */
#define RB_DYTC_ENABLE_CQL       RB_DYTC_SET_CMD(RB_DYTC_FUNC_CQL, RB_DYTC_MODE_BALANCE, 1u) /* 0x001F1001 */
#define RB_DYTC_SET_QUIET        RB_DYTC_SET_CMD(RB_DYTC_FUNC_MMC, RB_DYTC_MODE_LOW_POWER, 1u) /* 0x0013B001 */
#define RB_DYTC_SET_PERFORM      RB_DYTC_SET_CMD(RB_DYTC_FUNC_MMC, RB_DYTC_MODE_PERFORM, 1u)   /* 0x0012B001 */
#define RB_DYTC_SET_BALANCED_ALT RB_DYTC_SET_CMD(RB_DYTC_FUNC_MMC, RB_DYTC_MODE_BALANCE, 0u)   /* 0x000FB001 */

/* GBMD read-only battery mode bits & SBMC control commands (ideapad-laptop.c). */
#define RB_GBMD_RAPID_CHARGE_BIT    2u
#define RB_GBMD_CONSERVATION_BIT    5u
#define RB_GBMD_RAPID_SUPPORTED_BIT 17u

#define RB_SBMC_CONSERVATION_ON     3u
#define RB_SBMC_CONSERVATION_OFF    5u
#define RB_SBMC_RAPID_CHARGE_ON     7u
#define RB_SBMC_RAPID_CHARGE_OFF    8u

struct rb_dytc_query {
    uint8_t  enabled;
    uint8_t  rev;
    uint16_t subrev;
    uint8_t  supported;
};

struct rb_dytc_seq {
    uint32_t cmds[3];
    uint32_t count;      /* 0..3 commands to issue in order */
    uint32_t target_idx; /* index whose output carries the primary command result */
};

static inline void rb_dytc_parse_query(uint32_t raw, struct rb_dytc_query *out)
{
    if (!out) {
        return;
    }
    if (raw == 0u || raw == 0xFFFFFFFFu) {
        out->enabled   = 0u;
        out->rev       = 0u;
        out->subrev    = 0u;
        out->supported = 0u;
        return;
    }
    out->enabled   = (uint8_t)((raw >> RB_DYTC_QUERY_ENABLE_BIT) & 0x1u);
    out->subrev    = (uint16_t)((raw >> RB_DYTC_QUERY_SUBREV_BIT) & 0xFFFu);
    out->rev       = (uint8_t)((raw >> RB_DYTC_QUERY_REV_BIT) & 0xFu);
    out->supported = (out->enabled && out->rev >= 4u) ? 1u : 0u;
}

static inline void rb_dytc_parse_get(uint32_t raw, uint32_t *func_out, uint32_t *mode_out)
{
    if (func_out) {
        *func_out = (raw >> RB_DYTC_GET_FUNCTION_BIT) & 0xFu;
    }
    if (mode_out) {
        *mode_out = (raw >> RB_DYTC_GET_MODE_BIT) & 0xFu;
    }
}

static inline uint32_t rb_dytc_mode_to_profile(uint32_t dytc_mode)
{
    switch (dytc_mode) {
    case RB_DYTC_MODE_LOW_POWER: return RB_EC_PROF_QUIET;
    case RB_DYTC_MODE_BALANCE:   return RB_EC_PROF_BALANCED;
    case RB_DYTC_MODE_PERFORM:   return RB_EC_PROF_PERFORMANCE;
    default:                     return RB_EC_PROF_UNKNOWN;
    }
}

static inline uint32_t rb_dytc_profile_to_mode(uint32_t profile)
{
    switch (profile) {
    case RB_EC_PROF_QUIET:       return RB_DYTC_MODE_LOW_POWER;
    case RB_EC_PROF_BALANCED:    return RB_DYTC_MODE_BALANCE;
    case RB_EC_PROF_PERFORMANCE: return RB_DYTC_MODE_PERFORM;
    default:                     return 0u;
    }
}

/* Build the follow-up command sequence for DYTC_CMD_GET after the initial GET
 * reported `cur_func`. If not in CQL (lap mode), count == 0 and the initial
 * GET output is already valid; if in CQL, returns [DISABLE_CQL, GET, ENABLE_CQL]. */
static inline void rb_dytc_build_get_seq(uint32_t cur_func, struct rb_dytc_seq *seq)
{
    if (!seq) {
        return;
    }
    seq->cmds[0] = 0u;
    seq->cmds[1] = 0u;
    seq->cmds[2] = 0u;
    seq->target_idx = 0u;
    if (cur_func == RB_DYTC_FUNC_CQL) {
        seq->cmds[0] = RB_DYTC_DISABLE_CQL;
        seq->cmds[1] = RB_DYTC_CMD_GET;
        seq->cmds[2] = RB_DYTC_ENABLE_CQL;
        seq->count = 3u;
        seq->target_idx = 1u;
    } else {
        seq->count = 0u;
    }
}

/* Build the DYTC command sequence to switch to `profile` (1..3), given the
 * current function mode `cur_func` read from DYTC_CMD_GET.
 * Returns 0 on success, -1 on invalid profile. */
static inline int rb_dytc_build_set_seq(uint32_t profile, uint32_t cur_func,
                                        struct rb_dytc_seq *seq)
{
    if (!seq) {
        return -1;
    }
    seq->cmds[0] = 0u;
    seq->cmds[1] = 0u;
    seq->cmds[2] = 0u;
    seq->count = 0u;
    seq->target_idx = 0u;

    if (profile == RB_EC_PROF_BALANCED) {
        /* Linux ideapad-laptop.c: reset returns cleanly to Intelligent Cooling. */
        seq->cmds[0] = RB_DYTC_CMD_RESET;
        seq->count = 1u;
        seq->target_idx = 0u;
        return 0;
    }

    const uint32_t mode = rb_dytc_profile_to_mode(profile);
    if (mode == 0u) {
        return -1;
    }
    const uint32_t cmd = RB_DYTC_SET_CMD(RB_DYTC_FUNC_MMC, mode, 1u);
    if (cur_func == RB_DYTC_FUNC_CQL) {
        seq->cmds[0] = RB_DYTC_DISABLE_CQL;
        seq->cmds[1] = cmd;
        seq->cmds[2] = RB_DYTC_ENABLE_CQL;
        seq->count = 3u;
        seq->target_idx = 1u;
    } else {
        seq->cmds[0] = cmd;
        seq->count = 1u;
        seq->target_idx = 0u;
    }
    return 0;
}

/* Build fallback explicit Balanced command (0x000FB001) if DYTC_CMD_RESET
 * left a BIOS revision out of DYTC_MODE_BALANCE. */
static inline void rb_dytc_build_balanced_alt_seq(uint32_t cur_func,
                                                  struct rb_dytc_seq *seq)
{
    if (!seq) {
        return;
    }
    if (cur_func == RB_DYTC_FUNC_CQL) {
        seq->cmds[0] = RB_DYTC_DISABLE_CQL;
        seq->cmds[1] = RB_DYTC_SET_BALANCED_ALT;
        seq->cmds[2] = RB_DYTC_ENABLE_CQL;
        seq->count = 3u;
        seq->target_idx = 1u;
    } else {
        seq->cmds[0] = RB_DYTC_SET_BALANCED_ALT;
        seq->cmds[1] = 0u;
        seq->cmds[2] = 0u;
        seq->count = 1u;
        seq->target_idx = 0u;
    }
}

static inline uint32_t rb_gbmd_conservation(uint32_t raw)
{
    return (raw >> RB_GBMD_CONSERVATION_BIT) & 0x1u;
}

static inline uint32_t rb_gbmd_rapid_charge(uint32_t raw)
{
    return (raw >> RB_GBMD_RAPID_CHARGE_BIT) & 0x1u;
}

static inline uint32_t rb_gbmd_rapid_supported(uint32_t raw)
{
    return (raw >> RB_GBMD_RAPID_SUPPORTED_BIT) & 0x1u;
}

/* Build SBMC command sequence for Battery Conservation Mode (ideapad-laptop.c):
 * Conservation and Rapid Charge are mutually exclusive — when enabling
 * Conservation on hardware that supports Rapid Charge, disable Rapid Charge
 * first. Disabling Conservation never touches Rapid Charge. */
static inline void rb_sbmc_build_conservation_seq(uint32_t enable,
                                                  uint32_t rapid_supported,
                                                  uint32_t cmds[2],
                                                  uint32_t *count)
{
    if (!cmds || !count) {
        return;
    }
    cmds[0] = 0u;
    cmds[1] = 0u;
    if (enable) {
        if (rapid_supported) {
            cmds[0] = RB_SBMC_RAPID_CHARGE_OFF;
            cmds[1] = RB_SBMC_CONSERVATION_ON;
            *count = 2u;
        } else {
            cmds[0] = RB_SBMC_CONSERVATION_ON;
            *count = 1u;
        }
    } else {
        cmds[0] = RB_SBMC_CONSERVATION_OFF;
        *count = 1u;
    }
}

/* Build SBMC command sequence for Rapid Charge (mutually exclusive with Conservation). */
static inline void rb_sbmc_build_rapid_seq(uint32_t enable,
                                           uint32_t cmds[2],
                                           uint32_t *count)
{
    if (!cmds || !count) {
        return;
    }
    cmds[0] = 0u;
    cmds[1] = 0u;
    if (enable) {
        cmds[0] = RB_SBMC_CONSERVATION_OFF;
        cmds[1] = RB_SBMC_RAPID_CHARGE_ON;
        *count = 2u;
    } else {
        cmds[0] = RB_SBMC_RAPID_CHARGE_OFF;
        *count = 1u;
    }
}

#ifdef __cplusplus
}
#endif

#endif /* RB_EC_DYTC_H */
