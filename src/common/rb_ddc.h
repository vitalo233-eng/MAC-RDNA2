/* SPDX-License-Identifier: MIT */
/* Stage 6B: DCN 3.1.2 HW I2C / DDC engine registers & pure EDID 1.4 parser.
 *
 * Register offsets verified against Linux v6.6:
 *   drivers/gpu/drm/amd/include/asic_reg/dcn/dcn_3_1_2_offset.h (BASE_IDX 2)
 *   drivers/gpu/drm/amd/include/asic_reg/dcn/dcn_3_1_2_sh_mask.h
 *   drivers/gpu/drm/amd/display/dc/dce/dce_i2c_hw.c
 *
 * All dword offsets below are relative to DMU segment 2 (0x34c0 on Rembrandt).
 * Pure freestanding C: zero kernel dependencies, host-tested in ddc_test.c.
 */
#ifndef RB_DDC_H
#define RB_DDC_H

#include <stdint.h>
#include <stddef.h>

/* DCN 3.1.2 DC_I2C_* register dword offsets (BASE_IDX 2). */
#define RB_DDC_REG_CONTROL              0x1e98u
#define RB_DDC_REG_ARBITRATION          0x1e99u
#define RB_DDC_REG_INT_CONTROL          0x1e9au
#define RB_DDC_REG_SW_STATUS            0x1e9bu
#define RB_DDC_REG_DDC1_HW_STATUS       0x1e9cu
#define RB_DDC_REG_DDC1_SPEED           0x1ea2u
#define RB_DDC_REG_DDC1_SETUP           0x1ea3u
#define RB_DDC_REG_TRANSACTION0         0x1eaeu
#define RB_DDC_REG_TRANSACTION1         0x1eafu
#define RB_DDC_REG_TRANSACTION2         0x1eb0u
#define RB_DDC_REG_TRANSACTION3         0x1eb1u
#define RB_DDC_REG_DATA                 0x1eb2u
#define RB_DDC_REG_DIO_MEM_PWR_STATUS   0x1eddu
#define RB_DDC_REG_DIO_MEM_PWR_CTRL     0x1edeu

#define RB_DDC_DIO_I2C_MEM_PWR_STATE    (1u << 0)
#define RB_DDC_DIO_I2C_LIGHT_SLEEP_FRC  (1u << 0)

#define RB_DDC_COUNT                    5u   /* DDC1..DDC5 (idx 0..4) */

static inline uint32_t rb_ddc_speed_dw(uint32_t idx)
{
    if (idx >= RB_DDC_COUNT) { return 0u; }
    return RB_DDC_REG_DDC1_SPEED + idx * 2u;
}

static inline uint32_t rb_ddc_setup_dw(uint32_t idx)
{
    if (idx >= RB_DDC_COUNT) { return 0u; }
    return RB_DDC_REG_DDC1_SETUP + idx * 2u;
}

/* DC_I2C_CONTROL fields (dcn_3_1_2_sh_mask.h). */
#define RB_DDC_CTRL_GO                  (1u << 0)
#define RB_DDC_CTRL_SOFT_RESET          (1u << 1)
#define RB_DDC_CTRL_SEND_RESET          (1u << 2)
#define RB_DDC_CTRL_SW_STATUS_RESET     (1u << 3)
#define RB_DDC_CTRL_DDC_SELECT_SHIFT    8u
#define RB_DDC_CTRL_DDC_SELECT_MASK     0x00000700u
#define RB_DDC_CTRL_XFER_COUNT_SHIFT    20u
#define RB_DDC_CTRL_XFER_COUNT_MASK     0x00300000u

/* DC_I2C_ARBITRATION fields. */
#define RB_DDC_ARB_RW_STATUS_SHIFT      2u
#define RB_DDC_ARB_RW_STATUS_MASK       0x0000000Cu
#define RB_DDC_ARB_SW_USE_REQ           (1u << 20)
#define RB_DDC_ARB_SW_DONE_USING        (1u << 21)
#define RB_DDC_ARB_DMCU_USE_REQ         (1u << 24)

/* DC_I2C_SW_STATUS fields. */
#define RB_DDC_STAT_SW_STATUS_MASK      0x00000003u
#define RB_DDC_STAT_USED_BY_SW          1u
#define RB_DDC_STAT_DONE                (1u << 2)
#define RB_DDC_STAT_ABORTED             (1u << 4)
#define RB_DDC_STAT_TIMEOUT             (1u << 5)
#define RB_DDC_STAT_INTERRUPTED         (1u << 6)
#define RB_DDC_STAT_OVERFLOW            (1u << 7)
#define RB_DDC_STAT_STOPPED_ON_NACK     (1u << 8)

/* DC_I2C_INTERRUPT_CONTROL fields. */
#define RB_DDC_INT_SW_DONE_ACK          (1u << 1)

/* DC_I2C_DDCn_SETUP fields. */
#define RB_DDC_SETUP_DATA_DRIVE_EN      (1u << 0)
#define RB_DDC_SETUP_DATA_DRIVE_SEL     (1u << 1)
#define RB_DDC_SETUP_SEND_RESET_LEN     (1u << 2)
#define RB_DDC_SETUP_ENABLE             (1u << 6)
#define RB_DDC_SETUP_CLK_DRIVE_EN       (1u << 7)
#define RB_DDC_SETUP_TIME_LIMIT_SHIFT   24u
#define RB_DDC_SETUP_TIME_LIMIT_MASK    0xFF000000u

/* DC_I2C_DDCn_SPEED fields. */
#define RB_DDC_SPEED_PRESCALE_SHIFT     16u
#define RB_DDC_SPEED_PRESCALE_MASK      0xFFFF0000u
#define RB_DDC_SPEED_THRESHOLD_MASK     0x00000003u
#define RB_DDC_SPEED_START_STOP_SHIFT   8u

/* DC_I2C_TRANSACTIONn fields. */
#define RB_DDC_XACT_RW_READ             (1u << 0)
#define RB_DDC_XACT_STOP_ON_NACK        (1u << 8)
#define RB_DDC_XACT_START               (1u << 12)
#define RB_DDC_XACT_STOP                (1u << 13)
#define RB_DDC_XACT_COUNT_SHIFT         16u
#define RB_DDC_XACT_COUNT_MASK          0x03FF0000u

/* DC_I2C_DATA fields. */
#define RB_DDC_DATA_RW_READ             (1u << 0)
#define RB_DDC_DATA_BYTE_SHIFT          8u
#define RB_DDC_DATA_BYTE_MASK           0x0000FF00u
#define RB_DDC_DATA_INDEX_SHIFT         16u
#define RB_DDC_DATA_INDEX_MASK          0x03FF0000u
#define RB_DDC_DATA_INDEX_WRITE         (1u << 31)

/* Standard I2C EDID 7-bit addresses (shifted left 1 for wire byte). */
#define RB_EDID_I2C_ADDR_7BIT           0x50u
#define RB_EDID_SEG_ADDR_7BIT           0x30u

/* May SW safely acquire the shared DCN I2C engine?
 * Mirrors dce_i2c_hw.c: decline if DMCU holds a live request or ownership
 * status indicates DMCU (value 2) is active. */
static inline int rb_ddc_may_acquire(uint32_t arb_val)
{
    uint32_t owner = (arb_val & RB_DDC_ARB_RW_STATUS_MASK) >> RB_DDC_ARB_RW_STATUS_SHIFT;
    if (arb_val & RB_DDC_ARB_DMCU_USE_REQ) {
        return 0;
    }
    if (owner == 2u) {
        return 0;
    }
    return 1;
}

static inline uint32_t rb_ddc_ctrl_word(uint32_t ddc_idx, uint32_t xact_count,
                                        int go, int sw_status_reset)
{
    uint32_t w = ((ddc_idx & 0x7u) << RB_DDC_CTRL_DDC_SELECT_SHIFT);
    if (xact_count > 0u) {
        w |= (((xact_count - 1u) & 0x3u) << RB_DDC_CTRL_XFER_COUNT_SHIFT);
    }
    if (sw_status_reset) { w |= RB_DDC_CTRL_SW_STATUS_RESET; }
    if (go)              { w |= RB_DDC_CTRL_GO; }
    return w;
}

static inline uint32_t rb_ddc_xact_word(int is_read, uint32_t count,
                                        int start, int stop, int stop_on_nack)
{
    uint32_t w = ((count & 0x3FFu) << RB_DDC_XACT_COUNT_SHIFT);
    if (is_read)      { w |= RB_DDC_XACT_RW_READ; }
    if (start)        { w |= RB_DDC_XACT_START; }
    if (stop)         { w |= RB_DDC_XACT_STOP; }
    if (stop_on_nack) { w |= RB_DDC_XACT_STOP_ON_NACK; }
    return w;
}

static inline uint32_t rb_ddc_data_write_word(uint8_t byte, int set_index,
                                              uint32_t index)
{
    uint32_t w = ((uint32_t)byte << RB_DDC_DATA_BYTE_SHIFT);
    if (set_index) {
        w |= RB_DDC_DATA_INDEX_WRITE | ((index & 0x3FFu) << RB_DDC_DATA_INDEX_SHIFT);
    }
    return w;
}

static inline uint32_t rb_ddc_data_read_setup_word(uint32_t index)
{
    return RB_DDC_DATA_RW_READ | RB_DDC_DATA_INDEX_WRITE |
           ((index & 0x3FFu) << RB_DDC_DATA_INDEX_SHIFT);
}

static inline uint8_t rb_ddc_data_byte(uint32_t reg_val)
{
    return (uint8_t)((reg_val & RB_DDC_DATA_BYTE_MASK) >> RB_DDC_DATA_BYTE_SHIFT);
}

/* Status classification matching dce_i2c_hw.c get_channel_status(). */
enum rb_ddc_status {
    RB_DDC_ST_OK       = 0,
    RB_DDC_ST_BUSY     = 1,
    RB_DDC_ST_NACK     = 2,
    RB_DDC_ST_TIMEOUT  = 3,
    RB_DDC_ST_ABORTED  = 4,
    RB_DDC_ST_OTHER    = 5,
};

static inline enum rb_ddc_status rb_ddc_classify_status(uint32_t sw_status)
{
    if ((sw_status & RB_DDC_STAT_SW_STATUS_MASK) == RB_DDC_STAT_USED_BY_SW) {
        return RB_DDC_ST_BUSY;
    }
    if (sw_status & RB_DDC_STAT_STOPPED_ON_NACK) {
        return RB_DDC_ST_NACK;
    }
    if (sw_status & RB_DDC_STAT_TIMEOUT) {
        return RB_DDC_ST_TIMEOUT;
    }
    if (sw_status & RB_DDC_STAT_ABORTED) {
        return RB_DDC_ST_ABORTED;
    }
    if (sw_status & RB_DDC_STAT_DONE) {
        return RB_DDC_ST_OK;
    }
    return RB_DDC_ST_OTHER;
}

/* ----------------------------------------------------------- EDID 1.4 --- */

struct rb_edid_summary {
    uint8_t  valid;
    uint8_t  digital;
    char     mfg[4];           /* 3-letter PNP ID + NUL */
    uint16_t product_code;
    uint8_t  edid_ver;
    uint8_t  edid_rev;
    uint8_t  ext_blocks;
    uint32_t pix_khz;          /* Preferred DTD pixel clock (kHz) */
    uint16_t h_active;
    uint16_t v_active;
    uint16_t h_blank;
    uint16_t v_blank;
    uint32_t refresh_mhz;      /* Refresh rate in millihertz (e.g. 60000) */
    char     name[14];         /* Monitor Name descriptor (0xFC), trimmed */
};

static inline int rb_edid_header_ok(const uint8_t *edid, size_t len)
{
    if (!edid || len < 128u) { return 0; }
    return edid[0] == 0x00u && edid[1] == 0xFFu && edid[2] == 0xFFu &&
           edid[3] == 0xFFu && edid[4] == 0xFFu && edid[5] == 0xFFu &&
           edid[6] == 0xFFu && edid[7] == 0x00u;
}

static inline int rb_edid_checksum_ok(const uint8_t *edid, size_t len)
{
    if (!edid || len < 128u) { return 0; }
    uint8_t sum = 0u;
    for (size_t i = 0; i < 128u; i++) {
        sum = (uint8_t)(sum + edid[i]);
    }
    return sum == 0u;
}

static inline int rb_edid_parse_summary(const uint8_t *edid, size_t len,
                                        struct rb_edid_summary *out)
{
    if (!out) { return 0; }
    out->valid        = 0u;
    out->digital      = 0u;
    out->mfg[0]       = '\0';
    out->product_code = 0u;
    out->edid_ver     = 0u;
    out->edid_rev     = 0u;
    out->ext_blocks   = 0u;
    out->pix_khz      = 0u;
    out->h_active     = 0u;
    out->v_active     = 0u;
    out->h_blank      = 0u;
    out->v_blank      = 0u;
    out->refresh_mhz  = 0u;
    out->name[0]      = '\0';

    if (!rb_edid_header_ok(edid, len) || !rb_edid_checksum_ok(edid, len)) {
        return 0;
    }

    /* 3-letter big-endian 5-bit PNP ID at bytes 8..9. */
    uint16_t raw_mfg = (uint16_t)(((uint16_t)edid[8] << 8) | edid[9]);
    uint8_t c0 = (uint8_t)((raw_mfg >> 10) & 0x1Fu);
    uint8_t c1 = (uint8_t)((raw_mfg >> 5) & 0x1Fu);
    uint8_t c2 = (uint8_t)(raw_mfg & 0x1Fu);
    out->mfg[0] = (c0 >= 1u && c0 <= 26u) ? (char)('A' + c0 - 1u) : '?';
    out->mfg[1] = (c1 >= 1u && c1 <= 26u) ? (char)('A' + c1 - 1u) : '?';
    out->mfg[2] = (c2 >= 1u && c2 <= 26u) ? (char)('A' + c2 - 1u) : '?';
    out->mfg[3] = '\0';

    out->product_code = (uint16_t)(edid[10] | ((uint16_t)edid[11] << 8));
    out->edid_ver     = edid[18];
    out->edid_rev     = edid[19];
    out->digital      = (edid[20] & 0x80u) ? 1u : 0u;
    out->ext_blocks   = edid[126];

    /* 4 x 18-byte descriptor blocks at offsets 54, 72, 90, 108. */
    for (unsigned blk = 0; blk < 4u; blk++) {
        const uint8_t *d = edid + 54u + blk * 18u;
        uint16_t pix10 = (uint16_t)(d[0] | ((uint16_t)d[1] << 8));
        if (pix10 != 0u) {
            if (out->pix_khz == 0u) {
                uint32_t khz = (uint32_t)pix10 * 10u;
                uint16_t ha = (uint16_t)(d[2] | ((uint16_t)(d[4] & 0xF0u) << 4));
                uint16_t hb = (uint16_t)(d[3] | ((uint16_t)(d[4] & 0x0Fu) << 8));
                uint16_t va = (uint16_t)(d[5] | ((uint16_t)(d[7] & 0xF0u) << 4));
                uint16_t vb = (uint16_t)(d[6] | ((uint16_t)(d[7] & 0x0Fu) << 8));
                out->pix_khz  = khz;
                out->h_active = ha;
                out->v_active = va;
                out->h_blank  = hb;
                out->v_blank  = vb;
                uint64_t total = (uint64_t)(ha + hb) * (uint64_t)(va + vb);
                if (total > 0u) {
                    out->refresh_mhz = (uint32_t)(((uint64_t)khz * 1000000ull + (total / 2ull)) / total);
                }
            }
        } else if (d[2] == 0u && d[3] == 0xFCu && d[4] == 0u) {
            /* Monitor Name ASCII string (up to 13 bytes, terminated by 0x0A). */
            unsigned n = 0u;
            for (unsigned i = 0; i < 13u; i++) {
                uint8_t ch = d[5u + i];
                if (ch == 0x0Au || ch == 0x00u) { break; }
                if (ch >= 0x20u && ch <= 0x7Eu) {
                    out->name[n++] = (char)ch;
                }
            }
            while (n > 0u && out->name[n - 1u] == ' ') { n--; }
            out->name[n] = '\0';
        }
    }

    out->valid = 1u;
    return 1;
}

#endif /* RB_DDC_H */
