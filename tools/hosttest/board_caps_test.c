/* SPDX-License-Identifier: MIT */
/* Unit tests for rb_board_caps.h (Stage 7D: Multi-board ATOMBIOS & portability). */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "rb_board_caps.h"

static void put16(uint8_t *b, size_t off, uint16_t v)
{
    b[off] = (uint8_t)(v & 0xFFu);
    b[off + 1u] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *b, size_t off, uint32_t v)
{
    b[off]      = (uint8_t)(v & 0xFFu);
    b[off + 1u] = (uint8_t)((v >> 8) & 0xFFu);
    b[off + 2u] = (uint8_t)((v >> 16) & 0xFFu);
    b[off + 3u] = (uint8_t)((v >> 24) & 0xFFu);
}

/* Build a minimal valid ATOMBIOS v1.4 ROM with 3 display paths (eDP, HDMI-A, USB-C DP). */
static size_t build_test_rom(uint8_t *rom, size_t cap,
                             uint16_t hdmi_enc_obj, uint8_t hdmi_pin, uint8_t hdmi_i2c,
                             uint32_t hdmi_caps)
{
    memset(rom, 0, cap);
    rom[0] = 0x55; rom[1] = 0xAA;
    put16(rom, 0x48, 0x0100);                  /* rom_hdr = 0x100 */
    rom[0x104] = 'A'; rom[0x105] = 'T'; rom[0x106] = 'O'; rom[0x107] = 'M';
    put16(rom, 0x120, 0x0140);                 /* masterdatatable_offset = 0x140 */
    put16(rom, 0x140 + 4 + 22 * 2, 0x0200);    /* displayobjectinfo = 0x200 */

    /* display_object_info_table_v1_4 at 0x200 */
    put16(rom, 0x200, 200);
    rom[0x202] = 1; rom[0x203] = 4;            /* rev 1.4 */
    put16(rom, 0x204, 0x008A);
    rom[0x206] = 3;                            /* 3 paths */

    /* Path 0: eDP on UNIPHY_A (0x211E), HPD pin 1, DDC 0x90 */
    put16(rom, 0x208 + 0,  0x3114);            /* CONNECTOR(3) enum 1 eDP(0x14) */
    put16(rom, 0x208 + 2,  0x0040);            /* rec_off = 0x40 -> 0x240 */
    put16(rom, 0x208 + 4,  0x211E);            /* UNIPHY enum 1 -> PHY0 (A) */
    put16(rom, 0x208 + 8,  0x0050);            /* enc_rec_off -> 0x250 */

    /* Path 1: HDMI_TYPE_A on caller's encoder/pin/i2c */
    put16(rom, 0x218 + 0,  0x320C);            /* CONNECTOR(3) enum 2 HDMI(0x0C) */
    put16(rom, 0x218 + 2,  0x0060);            /* rec_off -> 0x260 */
    put16(rom, 0x218 + 4,  hdmi_enc_obj);
    put16(rom, 0x218 + 8,  0x0070);            /* enc_rec_off -> 0x270 */

    /* Path 2: USB-C DP on UNIPHY1 enum 1 (0x2120 -> PHY2 C), HPD pin 3, AUX 0x92 */
    put16(rom, 0x228 + 0,  0x3113);            /* CONNECTOR(3) enum 1 DP(0x13) */
    put16(rom, 0x228 + 2,  0x0080);            /* rec_off -> 0x280 */
    put16(rom, 0x228 + 4,  0x2120);            /* UNIPHY1 enum 1 -> PHY2 (C) */
    put16(rom, 0x228 + 8,  0x0090);            /* enc_rec_off -> 0x290 */

    /* Records for Path 0 (0x240, 0x250) */
    rom[0x240] = RB_ATOM_REC_HPD; rom[0x241] = 4; rom[0x242] = 1;
    rom[0x244] = RB_ATOM_REC_I2C; rom[0x245] = 4; rom[0x246] = 0x90;
    rom[0x248] = RB_ATOM_REC_END; rom[0x249] = 0;
    rom[0x250] = RB_ATOM_REC_ENC_CAPS; rom[0x251] = 6; put32(rom, 0x252, 0x0000000Fu);
    rom[0x256] = RB_ATOM_REC_END;

    /* Records for Path 1 (0x260, 0x270) */
    rom[0x260] = RB_ATOM_REC_HPD; rom[0x261] = 4; rom[0x262] = hdmi_pin;
    rom[0x264] = RB_ATOM_REC_I2C; rom[0x265] = 4; rom[0x266] = hdmi_i2c;
    rom[0x268] = RB_ATOM_REC_END;
    rom[0x270] = RB_ATOM_REC_ENC_CAPS; rom[0x271] = 6; put32(rom, 0x272, hdmi_caps);
    rom[0x276] = RB_ATOM_REC_END;

    /* Records for Path 2 (0x280, 0x290) */
    rom[0x280] = RB_ATOM_REC_HPD; rom[0x281] = 4; rom[0x282] = 3;
    rom[0x284] = RB_ATOM_REC_I2C; rom[0x285] = 4; rom[0x286] = 0x92;
    rom[0x288] = RB_ATOM_REC_END;
    rom[0x290] = RB_ATOM_REC_ENC_CAPS; rom[0x291] = 6; put32(rom, 0x292, 0x0000011Bu);
    rom[0x296] = RB_ATOM_REC_END;

    return 0x300;
}

int run_board_caps_tests(void)
{
    uint8_t rom[0x300];
    struct rb_board_topology topo;
    size_t len;

    /* 1. IdeaPad-style layout: HDMI on UNIPHY_B (phy 1), HPD1 (pin 2), DDC2 (0x91) */
    len = build_test_rom(rom, sizeof(rom), 0x221Eu, 2u, 0x91u, 0x00000007u);
    assert(rb_board_parse_dispobj(rom, len, &topo) == 1);
    assert(topo.valid == 1 && topo.path_count == 3);
    assert(topo.edp.present == 1 && topo.edp.phy_id == 0 && topo.edp.hpd_inst == 0 && topo.edp.ddc_idx == 0);
    assert(topo.hdmi.present == 1 && topo.hdmi.phy_id == 1 && topo.hdmi.hpd_inst == 1 &&
           topo.hdmi.hpd_sel == 2 && topo.hdmi.ddc_idx == 1 && topo.hdmi.hdmi_6gbps == 1);
    assert(topo.dp.present == 1 && topo.dp.phy_id == 2 && topo.dp.hpd_inst == 2 &&
           topo.dp.ddc_idx == 2 && topo.dp.is_usbc == 1);

    /* 2. Alternate board (e.g. mini-PC / ASUS) with HDMI on UNIPHY_D (phy 3), HPD3 (pin 4), DDC4 (0x93) */
    len = build_test_rom(rom, sizeof(rom), 0x2220u, 4u, 0x93u, 0x00000007u);
    assert(rb_board_parse_dispobj(rom, len, &topo) == 1);
    assert(topo.hdmi.present == 1 && topo.hdmi.phy_id == 3 && topo.hdmi.hpd_inst == 3 &&
           topo.hdmi.hpd_sel == 4 && topo.hdmi.ddc_idx == 3);

    /* 3. Refusal on NULL, short, bad magic, bad rev */
    assert(rb_board_parse_dispobj(NULL, 0, &topo) == 0);
    assert(rb_board_parse_dispobj(rom, 64, &topo) == 0);
    rom[0] = 0x00;
    assert(rb_board_parse_dispobj(rom, len, &topo) == 0);
    rom[0] = 0x55; rom[0x203] = 3; /* unsupported rev 1.3 */
    assert(rb_board_parse_dispobj(rom, len, &topo) == 0);

    /* 4. Carve-out VRAM buckets (512 MB .. 8 GB) */
    assert(rb_board_vram_bucket_mb(512ull << 20)  == 512u);
    assert(rb_board_vram_bucket_mb(1024ull << 20) == 1024u);
    assert(rb_board_vram_bucket_mb(2048ull << 20) == 2048u);
    assert(rb_board_vram_bucket_mb(4096ull << 20) == 4096u);
    assert(rb_board_vram_bucket_mb(64ull << 20)   == 0u);

    /* 5. High-refresh DRR eligibility */
    assert(rb_board_drr_eligible(59916u)  == 0); /* 60 Hz fixed panel */
    assert(rb_board_drr_eligible(120000u) == 1); /* 120 Hz panel      */
    assert(rb_board_drr_eligible(143836u) == 1); /* 144 Hz TUF panel  */
    assert(rb_board_drr_eligible(165000u) == 1); /* 165 Hz panel      */

    printf("board_caps: ATOMBIOS v1.4 topology, multi-board HDMI/DP wiring, VRAM & DRR: passed\n");
    return 0;
}
