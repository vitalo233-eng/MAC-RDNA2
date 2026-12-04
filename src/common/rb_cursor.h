/* SPDX-License-Identifier: MIT */
/*
 * DCN 3.1.2 hardware cursor (HUBP0 CURSOR0_0 + DPP0 CNVC_CUR0) pure logic.
 *
 * Register offsets and bitfields are taken verbatim from Linux v6.6:
 *   drivers/gpu/drm/amd/include/asic_reg/dcn/dcn_3_1_2_offset.h
 *   drivers/gpu/drm/amd/include/asic_reg/dcn/dcn_3_1_2_sh_mask.h
 *   drivers/gpu/drm/amd/display/dc/dcn20/dcn20_hubp.c (hubp2_cursor_set_*)
 *   drivers/gpu/drm/amd/display/dc/dcn30/dcn30_dpp.c  (dpp3_set_cursor_*)
 *   drivers/gpu/drm/amd/display/dc/dcn10/dcn10_dpp.c  (dpp1_set_cursor_*)
 *
 * All registers live in DMU BASE_IDX 2 (segment base 0x34c0 on Rembrandt).
 * Pure C header with zero kernel dependencies so hosttest verifies every
 * encoding, clipping edge case, and BAR0 carve-out slot calculation first.
 */
#ifndef RB_CURSOR_H
#define RB_CURSOR_H

#include <stdint.h>
#include <stddef.h>

/* DMU BASE_IDX 2 dword offsets (dcn_3_1_2_offset.h, Linux v6.6). */
#define RB_CUR_DW_SETTINGS      0x065cu   /* HUBPREQ0_CURSOR_SETTINGS         */
#define RB_CUR_DW_CONTROL       0x0678u   /* CURSOR0_0_CURSOR_CONTROL         */
#define RB_CUR_DW_ADDR_LO       0x0679u   /* CURSOR0_0_CURSOR_SURFACE_ADDRESS */
#define RB_CUR_DW_ADDR_HI       0x067au   /* CURSOR0_0_CURSOR_SURFACE_ADDRESS_HIGH */
#define RB_CUR_DW_SIZE          0x067bu   /* CURSOR0_0_CURSOR_SIZE            */
#define RB_CUR_DW_POSITION      0x067cu   /* CURSOR0_0_CURSOR_POSITION        */
#define RB_CUR_DW_HOT_SPOT      0x067du   /* CURSOR0_0_CURSOR_HOT_SPOT        */
#define RB_CUR_DW_DST_OFFSET    0x067fu   /* CURSOR0_0_CURSOR_DST_OFFSET      */
#define RB_CUR_DW_CNVC_CTL      0x0cf1u   /* CNVC_CUR0_CURSOR0_CONTROL        */

/* CURSOR0_0_CURSOR_CONTROL bitfields (dcn_3_1_2_sh_mask.h). */
#define RB_CUR_CTL_ENABLE_MASK      0x00000001u
#define RB_CUR_CTL_2X_MAG_MASK      0x00000010u
#define RB_CUR_CTL_MODE_SHIFT       8u
#define RB_CUR_CTL_MODE_MASK        0x00000700u
#define RB_CUR_CTL_PITCH_SHIFT      16u
#define RB_CUR_CTL_PITCH_MASK       0x00030000u
#define RB_CUR_CTL_LPC_SHIFT        24u
#define RB_CUR_CTL_LPC_MASK         0x1F000000u

/* CNVC_CUR0_CURSOR0_CONTROL bitfields (dcn_3_1_2_sh_mask.h). */
#define RB_CNVC_CUR_ENABLE_MASK     0x00000001u
#define RB_CNVC_CUR_EXP_MASK        0x00000002u
#define RB_CNVC_CUR_ROM_EN_MASK     0x00000008u
#define RB_CNVC_CUR_MODE_SHIFT      4u
#define RB_CNVC_CUR_MODE_MASK       0x00000070u

/* HUBPREQ0_CURSOR_SETTINGS (dcn20_hubp.c:615):
 * CURSOR0_DST_Y_OFFSET = 0, CURSOR0_CHUNK_HDL_ADJUST = 3 (shift 8). */
#define RB_CUR_SETTINGS_DEFAULT     0x00000300u

/* enum dc_cursor_color_format (dc_hw_types.h). */
#define RB_CUR_MODE_PREMUL_ARGB     2u
#define RB_CUR_MODE_UNPREMUL_ARGB   3u

/* enum cursor_pitch (hubp.h). */
#define RB_CUR_HW_PITCH_64          0u
#define RB_CUR_HW_PITCH_128         1u
#define RB_CUR_HW_PITCH_256         2u

/* enum cursor_lines_per_chunk (hubp.h). */
#define RB_CUR_LPC_2                1u
#define RB_CUR_LPC_4                2u
#define RB_CUR_LPC_8                3u
#define RB_CUR_LPC_16               4u

/* Maximum hardware cursor dimensions supported by our 64 KB BAR0 slot
 * (128 * 128 * 4 = 65536 bytes). */
#define RB_CUR_MAX_DIM              128u
#define RB_CUR_BUF_BYTES            (RB_CUR_MAX_DIM * RB_CUR_MAX_DIM * 4u)
#define RB_CUR_ALIGN_BYTES          65536ull

/* DCN 3.1.2 XTAL / DCHUB reference clock in kHz (48 MHz on Rembrandt). */
#define RB_CUR_REF_CLK_KHZ          48000u

struct rb_cur_pos_regs {
    uint32_t enable;       /* 1 if visible & overlapping viewport, else 0 */
    uint32_t pos_x;
    uint32_t pos_y;
    uint32_t hot_x;
    uint32_t hot_y;
    uint32_t dst_x_offset;
    uint32_t reg_pos;      /* CURSOR0_0_CURSOR_POSITION   */
    uint32_t reg_hot;      /* CURSOR0_0_CURSOR_HOT_SPOT   */
    uint32_t reg_dst_off;  /* CURSOR0_0_CURSOR_DST_OFFSET */
};

static inline int rb_cur_mode_ok(long m)
{
    return (m == (long)RB_CUR_MODE_PREMUL_ARGB ||
            m == (long)RB_CUR_MODE_UNPREMUL_ARGB) ? 1 : 0;
}

/* Choose a 64 KB-aligned offset inside BAR0 strictly clear of both the GOP
 * framebuffer [0, geo_aper) and the accelerator's VRAM region [aty_offset, ..).
 * Returns 1 and writes *off_out on success, 0 if no safe slot fits. */
static inline int rb_cur_choose_offset(uint64_t bar0_len,
                                       uint32_t geo_aper,
                                       uint64_t aty_offset,
                                       uint64_t *off_out)
{
    if (!off_out || !bar0_len || !geo_aper) { return 0; }
    uint64_t ceiling = bar0_len;
    if (aty_offset > 0 && aty_offset < ceiling) {
        ceiling = aty_offset;
    }
    if (ceiling < RB_CUR_BUF_BYTES) { return 0; }

    /* Place at the top of the reserved pre-ATY window, 64 KB aligned. */
    uint64_t cand = (ceiling - RB_CUR_BUF_BYTES) & ~(RB_CUR_ALIGN_BYTES - 1ull);
    const uint64_t floor = ((uint64_t)geo_aper + (RB_CUR_ALIGN_BYTES - 1ull))
                           & ~(RB_CUR_ALIGN_BYTES - 1ull);
    if (cand < floor) { return 0; }
    if (cand + RB_CUR_BUF_BYTES > bar0_len) { return 0; }

    *off_out = cand;
    return 1;
}

/* Select hardware cursor pitch in pixels (DCN only allows 64/128/256). */
static inline uint32_t rb_cur_pitch_px(uint32_t width)
{
    if (width == 0u || width > RB_CUR_MAX_DIM) { return 0u; }
    return (width <= 64u) ? 64u : 128u;
}

static inline uint32_t rb_cur_hw_pitch(uint32_t pitch_px)
{
    if (pitch_px == 64u)  { return RB_CUR_HW_PITCH_64; }
    if (pitch_px == 128u) { return RB_CUR_HW_PITCH_128; }
    if (pitch_px == 256u) { return RB_CUR_HW_PITCH_256; }
    return RB_CUR_HW_PITCH_64;
}

/* hubp2_get_lines_per_chunk() for 32-bit colour formats (dcn20_hubp.c:553). */
static inline uint32_t rb_cur_lines_per_chunk(uint32_t width)
{
    if (width <= 32u)  { return RB_CUR_LPC_16; }
    if (width <= 64u)  { return RB_CUR_LPC_8; }
    if (width <= 128u) { return RB_CUR_LPC_4; }
    return RB_CUR_LPC_2;
}

/* Encode CURSOR0_0_CURSOR_SIZE (width in [24:16], height in [8:0]). */
static inline uint32_t rb_cur_encode_size(uint32_t width, uint32_t height)
{
    return ((width & 0x1ffu) << 16) | (height & 0x1ffu);
}

/* Encode CURSOR0_0_CURSOR_CONTROL preserving unowned bits. */
static inline uint32_t rb_cur_encode_control(uint32_t old_ctl,
                                             uint32_t mode,
                                             uint32_t width,
                                             uint32_t pitch_px,
                                             int enable)
{
    const uint32_t clear = RB_CUR_CTL_ENABLE_MASK | RB_CUR_CTL_2X_MAG_MASK |
                           RB_CUR_CTL_MODE_MASK | RB_CUR_CTL_PITCH_MASK |
                           RB_CUR_CTL_LPC_MASK;
    uint32_t v = old_ctl & ~clear;
    if (enable) { v |= RB_CUR_CTL_ENABLE_MASK; }
    v |= ((mode & 0x7u) << RB_CUR_CTL_MODE_SHIFT) & RB_CUR_CTL_MODE_MASK;
    v |= (rb_cur_hw_pitch(pitch_px) << RB_CUR_CTL_PITCH_SHIFT) & RB_CUR_CTL_PITCH_MASK;
    v |= (rb_cur_lines_per_chunk(width) << RB_CUR_CTL_LPC_SHIFT) & RB_CUR_CTL_LPC_MASK;
    return v;
}

/* Encode CNVC_CUR0_CURSOR0_CONTROL preserving unowned bits. */
static inline uint32_t rb_cur_encode_cnvc(uint32_t old_cnvc,
                                          uint32_t mode,
                                          int enable)
{
    const uint32_t clear = RB_CNVC_CUR_ENABLE_MASK | RB_CNVC_CUR_EXP_MASK |
                           RB_CNVC_CUR_ROM_EN_MASK | RB_CNVC_CUR_MODE_MASK;
    uint32_t v = old_cnvc & ~clear;
    if (enable) { v |= RB_CNVC_CUR_ENABLE_MASK; }
    v |= ((mode & 0x7u) << RB_CNVC_CUR_MODE_SHIFT) & RB_CNVC_CUR_MODE_MASK;
    return v;
}

/* Compute HUBP0 CURSOR0_0 position, hotspot (for negative top/left clipping),
 * visibility against viewport bounds, and CURSOR_DST_X_OFFSET.
 *
 * (x, y) is the TOP-LEFT corner of the cursor bitmap in screen pixels (which
 * is what IOFramebuffer::_setCursorState passes to setCursorState). */
static inline void rb_cur_compute_pos(int32_t x, int32_t y, int visible,
                                      uint32_t cur_w, uint32_t cur_h,
                                      uint32_t screen_w, uint32_t screen_h,
                                      uint32_t pix_clk_khz,
                                      struct rb_cur_pos_regs *out)
{
    if (!out) { return; }
    out->enable = 0u;
    out->pos_x = 0u;
    out->pos_y = 0u;
    out->hot_x = 0u;
    out->hot_y = 0u;
    out->dst_x_offset = 0u;
    out->reg_pos = 0u;
    out->reg_hot = 0u;
    out->reg_dst_off = 0u;

    if (!visible || !cur_w || !cur_h || !screen_w || !screen_h) {
        return;
    }
    if (x >= (int32_t)screen_w || y >= (int32_t)screen_h) {
        return;
    }
    if (x + (int32_t)cur_w <= 0 || y + (int32_t)cur_h <= 0) {
        return;
    }

    uint32_t px, hx, py, hy;
    if (x >= 0) {
        px = (uint32_t)x;
        hx = 0u;
    } else {
        px = 0u;
        hx = (uint32_t)(-x);
        if (hx > 255u) { return; }
    }
    if (y >= 0) {
        py = (uint32_t)y;
        hy = 0u;
    } else {
        py = 0u;
        hy = (uint32_t)(-y);
        if (hy > 255u) { return; }
    }

    uint32_t dst_x = 0u;
    if (px > 0u && pix_clk_khz > 0u) {
        dst_x = (uint32_t)(((uint64_t)px * (uint64_t)RB_CUR_REF_CLK_KHZ) /
                           (uint64_t)pix_clk_khz);
        if (dst_x > 0x1fffu) { dst_x = 0x1fffu; }
    }

    out->enable = 1u;
    out->pos_x = px;
    out->pos_y = py;
    out->hot_x = hx;
    out->hot_y = hy;
    out->dst_x_offset = dst_x;
    out->reg_pos = ((px & 0x3fffu) << 16) | (py & 0x3fffu);
    out->reg_hot = ((hx & 0xffu) << 16) | (hy & 0xffu);
    out->reg_dst_off = dst_x & 0x1fffu;
}

/* Copy tightly packed (w x h) 32-bit cursor image into a pitch_px-strided
 * destination buffer, zeroing any right-side row padding. */
static inline void rb_cur_repack_argb32(const uint32_t *src,
                                        uint32_t w, uint32_t h,
                                        volatile uint32_t *dst,
                                        uint32_t pitch_px)
{
    if (!src || !dst || !w || !h || pitch_px < w) { return; }
    for (uint32_t row = 0; row < h; row++) {
        const uint32_t *srow = src + (size_t)row * w;
        volatile uint32_t *drow = dst + (size_t)row * pitch_px;
        for (uint32_t col = 0; col < w; col++) {
            drow[col] = srow[col];
        }
        for (uint32_t col = w; col < pitch_px; col++) {
            drow[col] = 0u;
        }
    }
}

#endif /* RB_CURSOR_H */
