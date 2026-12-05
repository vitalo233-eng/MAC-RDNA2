/* SPDX-License-Identifier: MIT */
/*
 * rb_board_caps.h - Stage 7D: Multi-board Rembrandt/Yellow Carp portability.
 *
 * Pure freestanding C (zero kernel dependencies, host-tested in board_caps_test.c):
 *   1. Bounds-checked ATOMBIOS v1.4 DisplayObjectInfo parser: discovers each
 *      board's exact eDP, HDMI_TYPE_A, and USB-C/DisplayPort PHY/HPD/DDC/AUX
 *      wiring directly from `ATY,bin_image` (works across Lenovo IdeaPad,
 *      ThinkPad, ASUS TUF/ROG, HP, Beelink/Minisforum mini-PCs).
 *   2. Carve-out VRAM bucket classifier (512 MB .. 8192 MB).
 *   3. High-refresh eDP DRR eligibility classifier (60 Hz vs 120/144/165 Hz).
 */
#ifndef RB_BOARD_CAPS_H
#define RB_BOARD_CAPS_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RB_BOARD_MAX_PATHS          8u

/* ATOM ObjectID.h constants (verified against Linux v6.6 atomfirmware.h). */
#define RB_ATOM_OBJ_TYPE_CONNECTOR  3u
#define RB_ATOM_CONN_HDMI_TYPE_A    0x0Cu
#define RB_ATOM_CONN_DISPLAYPORT    0x13u
#define RB_ATOM_CONN_EDP            0x14u
#define RB_ATOM_CONN_USBC           0x17u

#define RB_ATOM_ENC_UNIPHY          0x1Eu
#define RB_ATOM_ENC_UNIPHY1         0x20u
#define RB_ATOM_ENC_UNIPHY2         0x21u
#define RB_ATOM_ENC_UNIPHY3         0x25u

#define RB_ATOM_REC_I2C             1u
#define RB_ATOM_REC_HPD             2u
#define RB_ATOM_REC_ENC_CAPS        20u
#define RB_ATOM_REC_END             0xFFu

#define RB_ATOM_CAP_HDMI_6GBPS      0x004u
#define RB_ATOM_CAP_USBC_TYPE       0x100u

struct rb_board_port {
    uint8_t  present;
    uint8_t  conn_id;      /* RB_ATOM_CONN_*                           */
    uint8_t  phy_id;       /* 0=UNIPHY_A .. 6=UNIPHY_G, 0xFF=unknown   */
    uint8_t  enc_obj_id;   /* ATOM encoder id (e.g. 0x1E)              */
    uint8_t  hpd_inst;     /* DCN HPD instance 0..5, 0xFF=none         */
    uint8_t  hpd_sel;      /* ATOM HPD pin_id (hpd_inst + 1), 0=none   */
    uint8_t  ddc_idx;      /* DCN DDC/AUX engine 0..4, 0xFF=none       */
    uint8_t  is_usbc;      /* 1 if ATOM_ENCODER_CAP USB_C_TYPE set     */
    uint8_t  hdmi_6gbps;   /* 1 if HDMI 2.0 6 Gbps TMDS supported      */
    uint32_t enc_caps;
};

struct rb_board_topology {
    uint32_t valid;
    uint32_t path_count;
    struct rb_board_port edp;
    struct rb_board_port hdmi;
    struct rb_board_port dp;
    struct rb_board_port paths[RB_BOARD_MAX_PATHS];
};

static inline uint16_t rb_bc_u16(const uint8_t *p, size_t off)
{
    return (uint16_t)((uint16_t)p[off] | ((uint16_t)p[off + 1u] << 8));
}

static inline uint32_t rb_bc_u32(const uint8_t *p, size_t off)
{
    return (uint32_t)p[off]
         | ((uint32_t)p[off + 1u] << 8)
         | ((uint32_t)p[off + 2u] << 16)
         | ((uint32_t)p[off + 3u] << 24);
}

/* link_factory.c:translate_encoder_to_transmitter() composed with ObjectID.h. */
static inline uint8_t rb_board_enc_to_phy(uint8_t enc_id, uint8_t enc_enum)
{
    if (enc_id == RB_ATOM_ENC_UNIPHY  && enc_enum == 1u) { return 0u; } /* A */
    if (enc_id == RB_ATOM_ENC_UNIPHY  && enc_enum == 2u) { return 1u; } /* B */
    if (enc_id == RB_ATOM_ENC_UNIPHY1 && enc_enum == 1u) { return 2u; } /* C */
    if (enc_id == RB_ATOM_ENC_UNIPHY1 && enc_enum == 2u) { return 3u; } /* D */
    if (enc_id == RB_ATOM_ENC_UNIPHY2 && enc_enum == 1u) { return 4u; } /* E */
    if (enc_id == RB_ATOM_ENC_UNIPHY2 && enc_enum == 2u) { return 5u; } /* F */
    if (enc_id == RB_ATOM_ENC_UNIPHY3 && enc_enum == 1u) { return 6u; } /* G */
    return 0xFFu;
}

static inline void rb_board_port_zero(struct rb_board_port *pt)
{
    pt->present    = 0u;
    pt->conn_id    = 0u;
    pt->phy_id     = 0xFFu;
    pt->enc_obj_id = 0u;
    pt->hpd_inst   = 0xFFu;
    pt->hpd_sel    = 0u;
    pt->ddc_idx    = 0xFFu;
    pt->is_usbc    = 0u;
    pt->hdmi_6gbps = 0u;
    pt->enc_caps   = 0u;
}

/* Parse ATOMBIOS v1.4 DisplayObjectInfo from a VBIOS ROM buffer.
 * Returns 1 on valid parse, 0 on refusal (truncated/corrupt/unsupported rev). */
static inline int rb_board_parse_dispobj(const uint8_t *rom, size_t len,
                                         struct rb_board_topology *topo)
{
    uint16_t rom_hdr, mdt, doi;
    uint8_t cont_rev, n_path, i;

    if (!topo) { return 0; }
    topo->valid      = 0u;
    topo->path_count = 0u;
    rb_board_port_zero(&topo->edp);
    rb_board_port_zero(&topo->hdmi);
    rb_board_port_zero(&topo->dp);
    for (i = 0u; i < RB_BOARD_MAX_PATHS; i++) {
        rb_board_port_zero(&topo->paths[i]);
    }

    if (!rom || len < 0x50u || rom[0] != 0x55u || rom[1] != 0xAAu) {
        return 0;
    }
    rom_hdr = rb_bc_u16(rom, 0x48u);
    if ((size_t)rom_hdr + 0x24u > len) { return 0; }
    if (rom[rom_hdr + 4u] != 'A' || rom[rom_hdr + 5u] != 'T' ||
        rom[rom_hdr + 6u] != 'O' || rom[rom_hdr + 7u] != 'M') {
        return 0;
    }

    /* masterdatatable_offset is at rom_hdr + 0x20 (atom_rom_header_v2_2). */
    mdt = rb_bc_u16(rom, (size_t)rom_hdr + 0x20u);
    if ((size_t)mdt + 4u + 23u * 2u > len) { return 0; }

    /* displayobjectinfo is index 22 of atom_master_list_of_data_tables_v2_1. */
    doi = rb_bc_u16(rom, (size_t)mdt + 4u + 22u * 2u);
    if (doi == 0u || (size_t)doi + 8u > len) { return 0; }

    cont_rev = rom[doi + 3u];
    if (cont_rev != 4u) { return 0; }

    n_path = rom[doi + 6u];
    if (n_path == 0u) { return 0; }
    if (n_path > RB_BOARD_MAX_PATHS) { n_path = (uint8_t)RB_BOARD_MAX_PATHS; }
    if ((size_t)doi + 8u + (size_t)n_path * 16u > len) { return 0; }

    for (i = 0u; i < n_path; i++) {
        const size_t p = (size_t)doi + 8u + (size_t)i * 16u;
        const uint16_t disp_objid  = rb_bc_u16(rom, p + 0u);
        const uint16_t rec_off     = rb_bc_u16(rom, p + 2u);
        const uint16_t enc_objid   = rb_bc_u16(rom, p + 4u);
        const uint16_t enc_rec_off = rb_bc_u16(rom, p + 8u);

        const uint8_t cid   = (uint8_t)(disp_objid & 0xFFu);
        const uint8_t ctype = (uint8_t)((disp_objid >> 12) & 0x0Fu);
        const uint8_t eid   = (uint8_t)(enc_objid & 0xFFu);
        const uint8_t eenum = (uint8_t)((enc_objid >> 8) & 0x0Fu);

        struct rb_board_port *pt = &topo->paths[i];
        pt->conn_id    = cid;
        pt->enc_obj_id = eid;
        pt->phy_id     = rb_board_enc_to_phy(eid, eenum);

        /* Walk display object records (HPD + I2C/DDC). */
        if (rec_off > 0u) {
            size_t off = (size_t)doi + (size_t)rec_off;
            unsigned guard = 0u;
            while (off + 2u <= len && guard++ < 32u) {
                uint8_t rtype = rom[off];
                uint8_t rsize = rom[off + 1u];
                if (rtype == RB_ATOM_REC_END || rsize < 2u || off + rsize > len) {
                    break;
                }
                if (rtype == RB_ATOM_REC_HPD && rsize >= 4u) {
                    uint8_t pin = rom[off + 2u];
                    if (pin >= 1u && pin <= 6u) {
                        pt->hpd_sel  = pin;
                        pt->hpd_inst = (uint8_t)(pin - 1u);
                    }
                } else if (rtype == RB_ATOM_REC_I2C && rsize >= 4u) {
                    uint8_t iid = rom[off + 2u];
                    if ((iid & 0x0Fu) < 5u) {
                        pt->ddc_idx = (uint8_t)(iid & 0x0Fu);
                    }
                }
                off += rsize;
            }
        }

        /* Walk encoder capability records (HDMI 6Gbps + USB-C DP flag). */
        if (enc_rec_off > 0u) {
            size_t off = (size_t)doi + (size_t)enc_rec_off;
            unsigned guard = 0u;
            while (off + 2u <= len && guard++ < 32u) {
                uint8_t rtype = rom[off];
                uint8_t rsize = rom[off + 1u];
                if (rtype == RB_ATOM_REC_END || rsize < 2u || off + rsize > len) {
                    break;
                }
                if (rtype == RB_ATOM_REC_ENC_CAPS && rsize >= 6u) {
                    pt->enc_caps   = rb_bc_u32(rom, off + 2u);
                    pt->hdmi_6gbps = (pt->enc_caps & RB_ATOM_CAP_HDMI_6GBPS) ? 1u : 0u;
                    pt->is_usbc    = (pt->enc_caps & RB_ATOM_CAP_USBC_TYPE)  ? 1u : 0u;
                }
                off += rsize;
            }
        }

        if (ctype == RB_ATOM_OBJ_TYPE_CONNECTOR && pt->phy_id != 0xFFu) {
            pt->present = 1u;
            if (cid == RB_ATOM_CONN_EDP && !topo->edp.present) {
                topo->edp = *pt;
            } else if (cid == RB_ATOM_CONN_HDMI_TYPE_A && !topo->hdmi.present) {
                topo->hdmi = *pt;
            } else if ((cid == RB_ATOM_CONN_DISPLAYPORT || cid == RB_ATOM_CONN_USBC) &&
                       !topo->dp.present) {
                topo->dp = *pt;
            }
        }
    }

    topo->path_count = n_path;
    topo->valid      = 1u;
    return 1;
}

/* Classify BIOS VRAM carve-out bytes into a clean MB bucket (512..8192 MB). */
static inline uint32_t rb_board_vram_bucket_mb(uint64_t fb_bytes)
{
    uint64_t mb = fb_bytes >> 20;
    if (mb < 256ull)   { return 0u; }
    if (mb <= 640ull)  { return 512u; }
    if (mb <= 1280ull) { return 1024u; }
    if (mb <= 2560ull) { return 2048u; }
    if (mb <= 4608ull) { return 4096u; }
    if (mb <= 8704ull) { return 8192u; }
    return (uint32_t)mb;
}

/* Returns 1 if the panel's native refresh rate (in milli-Hz, e.g. 143836 for 144 Hz)
 * qualifies for high-refresh DRR switching down to 60 Hz (battery savings). */
static inline int rb_board_drr_eligible(uint32_t native_mhz)
{
    return (native_mhz >= 100000u && native_mhz <= 360000u) ? 1 : 0;
}

#ifdef __cplusplus
}
#endif

#endif /* RB_BOARD_CAPS_H */
