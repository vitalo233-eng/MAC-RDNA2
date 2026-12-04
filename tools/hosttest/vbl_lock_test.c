/* SPDX-License-Identifier: MIT */
/* Host unit tests for src/common/rb_vbl_lock.h (OTG0 hardware VBlank lock). */
#include <stdio.h>
#include <stdint.h>

#include "rb_vbl_lock.h"
#include "rb_regs.h"

static int fail_count;
#define CHECK(c) do { \
    if (!(c)) { \
        printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
        fail_count++; \
    } \
} while (0)

static uint32_t pack_pos(uint32_t h, uint32_t v)
{
    return ((h & RB_OTG_POS_H_MASK) << RB_OTG_POS_H_SHIFT) |
           (v & RB_OTG_POS_V_MASK);
}

int vbl_lock_tests(void)
{
    fail_count = 0;

    /* Cross-check OTG0 status offsets against rb_regs.h. */
    CHECK(RB_OTG0_DW_STATUS == 0x1b49u);
    CHECK(RB_OTG0_DW_STATUS_POSITION == 0x1b4au);

    /* Phase bounds check. */
    CHECK(rb_vbl_lock_phase_ok(0) == 1);
    CHECK(rb_vbl_lock_phase_ok(500) == 1);
    CHECK(rb_vbl_lock_phase_ok(999) == 1);
    CHECK(rb_vbl_lock_phase_ok(-1) == 0);
    CHECK(rb_vbl_lock_phase_ok(1000) == 0);

    /* Target line derivation on Lenovo 1920x1200 @ 59.916 Hz:
     * v_total = 1235, h_total = 2079, v_blank_se = 0x001a04ca (26..1226). */
    const uint32_t vt60 = 1235u;
    const uint32_t ht60 = 2079u;
    const uint32_t vb60 = 0x001a04cau;
    const uint64_t p60  = 16690032ull;

    uint32_t tgt = 9999u;
    CHECK(rb_vbl_lock_target_line(vt60, vb60, 0u, &tgt) == 1);
    CHECK(tgt == 26u);

    /* Phase shift moves target forward modulo v_total. */
    uint32_t tgt_half = 0u;
    CHECK(rb_vbl_lock_target_line(vt60, vb60, 500u, &tgt_half) == 1);
    CHECK(tgt_half == (26u + (1235u * 500u) / 1000u) % 1235u);

    /* Order-agnostic v_blank_se (hi in low 16 bits, lo in high 16 bits). */
    uint32_t tgt_swap = 0u;
    CHECK(rb_vbl_lock_target_line(vt60, 0x04ca001au, 0u, &tgt_swap) == 1);
    CHECK(tgt_swap == 26u);

    /* Reference 1080p 144 Hz panel (v_total=1129, v_blank_se=0x0014044c). */
    uint32_t tgt144 = 0u;
    CHECK(rb_vbl_lock_target_line(1129u, 0x0014044cu, 0u, &tgt144) == 1);
    CHECK(tgt144 == 20u);

    /* Refusals on bad inputs. */
    CHECK(rb_vbl_lock_target_line(0u, vb60, 0u, &tgt) == 0);
    CHECK(rb_vbl_lock_target_line(100u, vb60, 0u, &tgt) == 0);
    CHECK(rb_vbl_lock_target_line(vt60, 0u, 0u, &tgt) == 0);
    CHECK(rb_vbl_lock_target_line(vt60, vb60, 1000u, &tgt) == 0);
    CHECK(rb_vbl_lock_target_line(vt60, vb60, 0u, NULL) == 0);

    /* 1. Exact on-target wake at v_pos=26, h_pos=0 -> full period. */
    uint32_t vp = 0u;
    int32_t err = 999;
    uint64_t rem = rb_vbl_lock_next_ns(pack_pos(0u, 26u), vt60, ht60, 26u, p60,
                                       &vp, &err);
    CHECK(vp == 26u && err == 0);
    CHECK(rem == p60);

    /* 2. Slightly LATE wake (15 lines past target, v_pos=41) -> shorter next
     *    wait to pull back onto line 26. */
    rem = rb_vbl_lock_next_ns(pack_pos(0u, 41u), vt60, ht60, 26u, p60,
                              &vp, &err);
    CHECK(vp == 41u && err == 15);
    CHECK(rem < p60 && rem > (p60 * 98ull) / 100ull);

    /* 3. Slightly EARLY wake (15 lines before target, v_pos=11) -> MUST NOT
     *    double-fire in 0.2 ms; adds one frame to hit next frame's line 26. */
    rem = rb_vbl_lock_next_ns(pack_pos(0u, 11u), vt60, ht60, 26u, p60,
                              &vp, &err);
    CHECK(vp == 11u && err == -15);
    CHECK(rem > p60 && rem < (p60 * 102ull) / 100ull);

    /* 4. Early wake across wraparound (v_pos=1230, 31 lines before target=26). */
    rem = rb_vbl_lock_next_ns(pack_pos(0u, 1230u), vt60, ht60, 26u, p60,
                              &vp, &err);
    CHECK(vp == 1230u && err == -31);
    CHECK(rem > p60 && rem < (p60 * 104ull) / 100ull);

    /* 5. Very late wake (600 lines late, v_pos=626) -> catches next VBlank
     *    without skipping a full frame. */
    rem = rb_vbl_lock_next_ns(pack_pos(0u, 626u), vt60, ht60, 26u, p60,
                              &vp, &err);
    CHECK(vp == 626u && err == 600);
    CHECK(rem > (p60 * 50ull) / 100ull && rem < (p60 * 53ull) / 100ull);

    /* 6. Sub-line horizontal interpolation strictly decreases remaining time. */
    uint64_t r_h0 = rb_vbl_lock_next_ns(pack_pos(0u, 26u), vt60, ht60, 26u, p60,
                                        NULL, NULL);
    uint64_t r_hm = rb_vbl_lock_next_ns(pack_pos(1040u, 26u), vt60, ht60, 26u, p60,
                                        NULL, NULL);
    uint64_t r_he = rb_vbl_lock_next_ns(pack_pos(2078u, 26u), vt60, ht60, 26u, p60,
                                        NULL, NULL);
    CHECK(r_h0 > r_hm && r_hm > r_he);
    /* One line at 59.916 Hz / 1235 lines is ~13514 ns. */
    CHECK((r_h0 - r_he) > 12000ull && (r_h0 - r_he) < 15000ull);

    /* 7. Fallback to coarse line-only math if h_total is 0. */
    uint64_t r_noh = rb_vbl_lock_next_ns(pack_pos(500u, 26u), vt60, 0u, 26u, p60,
                                         NULL, NULL);
    CHECK(r_noh == p60);

    /* 8. Invalid register values (dead BAR 0xffffffff, out-of-range v_pos,
     *    zero period) MUST return 0 so caller falls back to software lattice. */
    CHECK(rb_vbl_lock_next_ns(0xffffffffu, vt60, ht60, 26u, p60, NULL, NULL) == 0ull);
    CHECK(rb_vbl_lock_next_ns(pack_pos(0u, vt60), vt60, ht60, 26u, p60, NULL, NULL) == 0ull);
    CHECK(rb_vbl_lock_next_ns(pack_pos(0u, 26u), 0u, ht60, 26u, p60, NULL, NULL) == 0ull);
    CHECK(rb_vbl_lock_next_ns(pack_pos(0u, 26u), vt60, ht60, 26u, 0ull, NULL, NULL) == 0ull);

    if (fail_count == 0) {
        printf("vbl_lock: passed\n");
    }
    return fail_count;
}
