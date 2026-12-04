/* SPDX-License-Identifier: MIT */
/* Host unit tests for src/common/rb_cursor.h (DCN 3.1.2 hardware cursor). */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "rb_cursor.h"
#include "rb_dcn_deny.h"

static int fail_count;
#define CHECK(c) do { \
    if (!(c)) { \
        printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
        fail_count++; \
    } \
} while (0)

int cursor_tests(void)
{
    fail_count = 0;

    /* Verify no cursor register we write is on the DCN 3.1.2 denylist. */
    CHECK(!rb_dcn_is_denied(RB_CUR_DW_SETTINGS));
    CHECK(!rb_dcn_is_denied(RB_CUR_DW_CONTROL));
    CHECK(!rb_dcn_is_denied(RB_CUR_DW_ADDR_LO));
    CHECK(!rb_dcn_is_denied(RB_CUR_DW_ADDR_HI));
    CHECK(!rb_dcn_is_denied(RB_CUR_DW_SIZE));
    CHECK(!rb_dcn_is_denied(RB_CUR_DW_POSITION));
    CHECK(!rb_dcn_is_denied(RB_CUR_DW_HOT_SPOT));
    CHECK(!rb_dcn_is_denied(RB_CUR_DW_DST_OFFSET));
    CHECK(!rb_dcn_is_denied(RB_CUR_DW_CNVC_CTL));

    /* Mode validation. */
    CHECK(rb_cur_mode_ok(RB_CUR_MODE_PREMUL_ARGB) == 1);
    CHECK(rb_cur_mode_ok(RB_CUR_MODE_UNPREMUL_ARGB) == 1);
    CHECK(rb_cur_mode_ok(0) == 0);
    CHECK(rb_cur_mode_ok(4) == 0);

    /* BAR0 slot choice: 256 MB BAR0, 1920x1200 GOP (9216000 B), 16 MB ATY. */
    uint64_t off = 0;
    CHECK(rb_cur_choose_offset(256ull << 20, 9216000u, 16ull << 20, &off) == 1);
    CHECK(off == (16ull << 20) - RB_CUR_BUF_BYTES);
    CHECK((off & 0xffull) == 0ull);
    CHECK(off >= 9216000u && off + RB_CUR_BUF_BYTES <= (16ull << 20));

    /* Refuse if GOP aperture fills the entire pre-ATY window (e.g. 2880x1800 > 16 MB). */
    CHECK(rb_cur_choose_offset(256ull << 20, 2880u * 1800u * 4u, 16ull << 20, &off) == 0);
    CHECK(rb_cur_choose_offset(0, 9216000u, 16ull << 20, &off) == 0);

    /* Pitch & lines-per-chunk selection. */
    CHECK(rb_cur_pitch_px(0) == 0);
    CHECK(rb_cur_pitch_px(16) == 64);
    CHECK(rb_cur_pitch_px(32) == 64);
    CHECK(rb_cur_pitch_px(64) == 64);
    CHECK(rb_cur_pitch_px(65) == 128);
    CHECK(rb_cur_pitch_px(128) == 128);
    CHECK(rb_cur_pitch_px(129) == 0);

    CHECK(rb_cur_lines_per_chunk(16) == RB_CUR_LPC_16);
    CHECK(rb_cur_lines_per_chunk(32) == RB_CUR_LPC_16);
    CHECK(rb_cur_lines_per_chunk(64) == RB_CUR_LPC_8);
    CHECK(rb_cur_lines_per_chunk(128) == RB_CUR_LPC_4);

    /* Control encoding preserves unowned bits (live reset read 0x01000000 / 0x84). */
    uint32_t ctl = rb_cur_encode_control(0x01000000u, RB_CUR_MODE_UNPREMUL_ARGB,
                                         32u, 64u, 1);
    CHECK((ctl & RB_CUR_CTL_ENABLE_MASK) == 1u);
    CHECK(((ctl & RB_CUR_CTL_MODE_MASK) >> RB_CUR_CTL_MODE_SHIFT) == 3u);
    CHECK(((ctl & RB_CUR_CTL_PITCH_MASK) >> RB_CUR_CTL_PITCH_SHIFT) == RB_CUR_HW_PITCH_64);
    CHECK(((ctl & RB_CUR_CTL_LPC_MASK) >> RB_CUR_CTL_LPC_SHIFT) == RB_CUR_LPC_16);

    uint32_t cnvc = rb_cur_encode_cnvc(0x00000084u, RB_CUR_MODE_UNPREMUL_ARGB, 1);
    CHECK((cnvc & RB_CNVC_CUR_ENABLE_MASK) == 1u);
    CHECK(((cnvc & RB_CNVC_CUR_MODE_MASK) >> RB_CNVC_CUR_MODE_SHIFT) == 3u);
    CHECK((cnvc & 0x84u) == 0x84u);  /* PIXEL_ALPHA_MOD_EN & PIX_INV_MODE preserved */

    /* Size encoding. */
    CHECK(rb_cur_encode_size(32u, 64u) == ((32u << 16) | 64u));

    /* Position & negative-edge clipping. */
    struct rb_cur_pos_regs pr;
    rb_cur_compute_pos(500, 300, 1, 32, 32, 1920, 1200, 153838, &pr);
    CHECK(pr.enable == 1u);
    CHECK(pr.pos_x == 500u && pr.pos_y == 300u);
    CHECK(pr.hot_x == 0u && pr.hot_y == 0u);
    CHECK(pr.reg_pos == ((500u << 16) | 300u));
    CHECK(pr.reg_hot == 0u);
    CHECK(pr.dst_x_offset == (uint32_t)((500ull * 48000ull) / 153838ull));

    /* Left/top edge clipping uses hotspot for negative coordinates. */
    rb_cur_compute_pos(-7, -12, 1, 32, 32, 1920, 1200, 153838, &pr);
    CHECK(pr.enable == 1u);
    CHECK(pr.pos_x == 0u && pr.pos_y == 0u);
    CHECK(pr.hot_x == 7u && pr.hot_y == 12u);
    CHECK(pr.reg_hot == ((7u << 16) | 12u));
    CHECK(pr.dst_x_offset == 0u);

    /* Completely off-screen disables hardware cursor. */
    rb_cur_compute_pos(-32, 100, 1, 32, 32, 1920, 1200, 153838, &pr);
    CHECK(pr.enable == 0u);
    rb_cur_compute_pos(1920, 100, 1, 32, 32, 1920, 1200, 153838, &pr);
    CHECK(pr.enable == 0u);
    rb_cur_compute_pos(100, 1200, 1, 32, 32, 1920, 1200, 153838, &pr);
    CHECK(pr.enable == 0u);
    rb_cur_compute_pos(100, 100, 0, 32, 32, 1920, 1200, 153838, &pr);
    CHECK(pr.enable == 0u);

    /* ARGB32 repacking from tightly packed 32x2 into 64-px pitch. */
    uint32_t src[64];
    uint32_t dst[128];
    for (uint32_t i = 0; i < 64; i++) { src[i] = 0xff112200u + i; }
    memset(dst, 0xaa, sizeof(dst));
    rb_cur_repack_argb32(src, 32u, 2u, dst, 64u);
    CHECK(dst[0] == 0xff112200u && dst[31] == 0xff11221fu);
    CHECK(dst[32] == 0u && dst[63] == 0u);
    CHECK(dst[64] == 0xff112220u && dst[95] == 0xff11223fu);
    CHECK(dst[96] == 0u && dst[127] == 0u);

    if (fail_count == 0) {
        printf("cursor: passed\n");
    }
    return fail_count;
}
