/* SPDX-License-Identifier: MIT */
/*
 * OTG0 hardware scanout phase-locking for the software VBL thread_call, plus
 * read-only DCN 3.1.2 CURSOR0 / CNVC_CUR0 register definitions.
 *
 * Register offsets and bitmasks are taken verbatim from Linux v6.6:
 *   drivers/gpu/drm/amd/include/asic_reg/dcn/dcn_3_1_2_offset.h
 *   drivers/gpu/drm/amd/include/asic_reg/dcn/dcn_3_1_2_sh_mask.h
 * All offsets live in DMU BASE_IDX 2 (segment base 0x34c0 on Rembrandt).
 *
 * Why phase-lock armVBL():
 *   The existing VBL thread_call walks a free-running deadline lattice with no
 *   knowledge of OTG0's live vertical scanline counter. On a 59.916 Hz panel
 *   the lattice drifts out of phase with hardware VUPDATE, so WindowServer
 *   frequently submits flips right after VUPDATE and sits in kIOReturnNotReady
 *   for ~15.9 ms (~0.95 vblanks), dropping effective desktop rate to ~50-52/s.
 *
 *   Reading OTG0_OTG_STATUS_POSITION (0x1b4a, read-only) gives the exact live
 *   (h_pos, v_pos) beam position. Steering the next VBL deadline to wake right
 *   at the start of active display (v_blank_end, immediately after VUPDATE has
 *   latched the previous flip) eliminates drift and keeps HUBP flip-latch wait
 *   aligned to the real panel refresh with zero display-engine writes.
 */
#ifndef RB_VBL_LOCK_H
#define RB_VBL_LOCK_H

#include <stdint.h>

/* DMU BASE_IDX 2 dword offsets (dcn_3_1_2_offset.h, Linux v6.6). */
#define RB_OTG0_DW_STATUS           0x1b49u
#define RB_OTG0_DW_STATUS_POSITION  0x1b4au

/* OTG0_OTG_STATUS_POSITION bitfields (dcn_3_1_2_sh_mask.h, Linux v6.6). */
#define RB_OTG_POS_V_MASK           0x00007FFFu
#define RB_OTG_POS_H_SHIFT          16u
#define RB_OTG_POS_H_MASK           0x00007FFFu

/* Read-only DCN 3.1.2 CURSOR0_0 / CNVC_CUR0 offsets (DMU BASE_IDX 2).
 * Sampled for hardware verification before any cursor write is introduced. */
#define RB_CUR0_DW_CONTROL          0x0678u
#define RB_CUR0_DW_ADDR_LO          0x0679u
#define RB_CUR0_DW_ADDR_HI          0x067au
#define RB_CUR0_DW_SIZE             0x067bu
#define RB_CUR0_DW_POSITION         0x067cu
#define RB_CUR0_DW_HOT_SPOT         0x067du
#define RB_CUR0_DW_DST_OFFSET       0x067fu
#define RB_CNVC_CUR0_DW_CONTROL     0x0cf1u

/* Plausible raster total bounds for OTG0 scanout sanity checks. */
#define RB_VBL_LOCK_LINES_MIN       200u
#define RB_VBL_LOCK_LINES_MAX       16384u
#define RB_VBL_LOCK_PHASE_MAX       999u

static inline int rb_vbl_lock_phase_ok(long pm)
{
    return (pm >= 0 && pm <= (long)RB_VBL_LOCK_PHASE_MAX) ? 1 : 0;
}

/* Compute the target scanline in [0, v_total - 1] from OTG0_V_BLANK_START_END
 * and an optional phase offset in per-mille of the frame (0..999).
 *
 * Base target is v_blank_end = min(lo13, hi13), which is the first active line
 * immediately after VBlank / VUPDATE finishes. phase_pm = 0 targets that line
 * directly; phase_pm > 0 shifts later into the frame.
 *
 * Returns 1 on success (writing *target_out), 0 on invalid inputs. */
static inline int rb_vbl_lock_target_line(uint32_t v_total, uint32_t v_blank_se,
                                          uint32_t phase_pm,
                                          uint32_t *target_out)
{
    if (!target_out) { return 0; }
    const uint32_t vt = v_total & 0x7fffu;
    if (vt < RB_VBL_LOCK_LINES_MIN || vt > RB_VBL_LOCK_LINES_MAX) { return 0; }
    if (phase_pm > RB_VBL_LOCK_PHASE_MAX) { return 0; }

    const uint32_t a = v_blank_se & 0x1fffu;
    const uint32_t b = (v_blank_se >> 16) & 0x1fffu;
    const uint32_t v_blank_end = (a < b) ? a : b;
    const uint32_t v_blank_start = (a < b) ? b : a;
    if (v_blank_start <= v_blank_end || v_blank_start > vt) { return 0; }

    const uint32_t shift = (uint32_t)(((uint64_t)vt * phase_pm) / 1000ull);
    *target_out = (v_blank_end + shift) % vt;
    return 1;
}

/* Given a live read of OTG0_OTG_STATUS_POSITION, compute the delay in
 * nanoseconds until the NEXT occurrence of `target_line`.
 *
 * Early-wake guard: if the forward distance to `target_line` is less than
 * v_total / 4 (meaning this thread_call woke slightly early for the current
 * frame's target), advance by one full frame (+v_total) so we never double-fire
 * within the same vblank.
 *
 * Output is strictly clamped to [period_ns / 4, period_ns + period_ns / 2] so
 * a transient or noisy register read can never spin or stall the frame clock.
 *
 * Returns 0 on any invalid input (caller falls back to software lattice). */
static inline uint64_t rb_vbl_lock_next_ns(uint32_t status_pos,
                                           uint32_t v_total,
                                           uint32_t h_total,
                                           uint32_t target_line,
                                           uint64_t period_ns,
                                           uint32_t *v_pos_out,
                                           int32_t *err_lines_out)
{
    if (!period_ns) { return 0ull; }
    const uint32_t vt = v_total & 0x7fffu;
    if (vt < RB_VBL_LOCK_LINES_MIN || vt > RB_VBL_LOCK_LINES_MAX) {
        return 0ull;
    }
    if (target_line >= vt) { return 0ull; }

    const uint32_t v_pos = status_pos & RB_OTG_POS_V_MASK;
    const uint32_t h_pos = (status_pos >> RB_OTG_POS_H_SHIFT) & RB_OTG_POS_H_MASK;
    if (v_pos >= vt) { return 0ull; }

    if (v_pos_out) { *v_pos_out = v_pos; }

    /* Signed shortest wrapped phase error at wake:
     * > 0 means we woke AFTER target_line (late), < 0 means BEFORE (early). */
    if (err_lines_out) {
        int32_t diff = (int32_t)v_pos - (int32_t)target_line;
        const int32_t half = (int32_t)(vt / 2u);
        if (diff > half)  { diff -= (int32_t)vt; }
        if (diff < -half) { diff += (int32_t)vt; }
        *err_lines_out = diff;
    }

    uint32_t lines_rem;
    if (v_pos < target_line) {
        lines_rem = target_line - v_pos;
    } else {
        lines_rem = (vt - v_pos) + target_line;
    }

    /* Early-wake guard: prevent double-fire if we woke slightly before target. */
    const uint32_t min_lines = vt / 4u;
    if (lines_rem < min_lines) {
        lines_rem += vt;
    }

    const uint32_t ht = h_total & 0x7fffu;
    uint64_t rem_ns;
    if (ht >= RB_VBL_LOCK_LINES_MIN && ht <= RB_VBL_LOCK_LINES_MAX &&
        h_pos < ht) {
        const uint64_t total_px = (uint64_t)vt * (uint64_t)ht;
        uint64_t rem_px = (uint64_t)lines_rem * (uint64_t)ht;
        if (rem_px > (uint64_t)h_pos) {
            rem_px -= (uint64_t)h_pos;
        }
        rem_ns = (rem_px * period_ns) / total_px;
    } else {
        rem_ns = ((uint64_t)lines_rem * period_ns) / (uint64_t)vt;
    }

    const uint64_t lo = period_ns / 4ull;
    const uint64_t hi = period_ns + (period_ns / 2ull);
    if (rem_ns < lo) { rem_ns = lo; }
    if (rem_ns > hi) { rem_ns = hi; }
    return rem_ns;
}

#endif /* RB_VBL_LOCK_H */
