/* SPDX-License-Identifier: MIT */
/* Host unit tests for src/common/rb_ddc.h (Stage 6B DCN 3.1.2 DDC/I2C & EDID). */
#include <stdio.h>
#include <string.h>
#include "rb_ddc.h"

int ddc_tests(void);

int ddc_tests(void)
{
    int bad = 0;
#define CHECK(c, msg) do { \
    if (!(c)) { printf("FAIL ddc: %s\n", (msg)); bad++; } \
} while (0)

    /* 1. DCN 3.1.2 register offsets match dcn_3_1_2_offset.h. */
    CHECK(rb_ddc_speed_dw(0) == 0x1ea2u, "DDC1 speed is 0x1ea2");
    CHECK(rb_ddc_setup_dw(0) == 0x1ea3u, "DDC1 setup is 0x1ea3");
    CHECK(rb_ddc_speed_dw(1) == 0x1ea4u, "DDC2 (HDMI) speed is 0x1ea4");
    CHECK(rb_ddc_setup_dw(1) == 0x1ea5u, "DDC2 (HDMI) setup is 0x1ea5");
    CHECK(rb_ddc_speed_dw(4) == 0x1eaau, "DDC5 speed is 0x1eaa");
    CHECK(rb_ddc_speed_dw(5) == 0u,      "out-of-range DDC refused");
    CHECK(RB_DDC_REG_DIO_MEM_PWR_STATUS == 0x1eddu, "DIO_MEM_PWR_STATUS is 0x1edd");
    CHECK(RB_DDC_REG_DIO_MEM_PWR_CTRL == 0x1edeu,   "DIO_MEM_PWR_CTRL is 0x1ede");

    /* 2. Arbitration refusal when DMCU owns engine. */
    CHECK(rb_ddc_may_acquire(0x00000000u) == 1, "idle engine acquirable");
    CHECK(rb_ddc_may_acquire(RB_DDC_ARB_DMCU_USE_REQ) == 0, "DMCU req blocks SW");
    CHECK(rb_ddc_may_acquire(2u << RB_DDC_ARB_RW_STATUS_SHIFT) == 0, "DMCU owner blocks SW");
    CHECK(rb_ddc_may_acquire(1u << RB_DDC_ARB_RW_STATUS_SHIFT) == 1, "SW owner allowed");

    /* 3. Control & transaction word encoding. */
    uint32_t ctrl = rb_ddc_ctrl_word(1u, 2u, 1, 0);
    CHECK((ctrl & RB_DDC_CTRL_DDC_SELECT_MASK) == (1u << 8), "DDC select = 1 (DDC2)");
    CHECK((ctrl & RB_DDC_CTRL_XFER_COUNT_MASK) == (1u << 20), "2 transactions -> count field 1");
    CHECK((ctrl & RB_DDC_CTRL_GO) != 0u, "GO bit set");

    uint32_t xw = rb_ddc_xact_word(0, 2u, 1, 0, 1);
    CHECK((xw & RB_DDC_XACT_RW_READ) == 0u && (xw & RB_DDC_XACT_START) != 0u &&
          (xw & RB_DDC_XACT_STOP) == 0u && (xw & RB_DDC_XACT_STOP_ON_NACK) != 0u &&
          ((xw & RB_DDC_XACT_COUNT_MASK) >> 16) == 2u,
          "write transaction word exact");

    uint32_t xr = rb_ddc_xact_word(1, 16u, 1, 1, 1);
    CHECK((xr & RB_DDC_XACT_RW_READ) != 0u && (xr & RB_DDC_XACT_STOP) != 0u &&
          ((xr & RB_DDC_XACT_COUNT_MASK) >> 16) == 16u,
          "read transaction word exact");

    CHECK(rb_ddc_data_byte(rb_ddc_data_write_word(0xA5u, 1, 3u)) == 0xA5u, "data byte round-trip");
    CHECK(rb_ddc_classify_status(RB_DDC_STAT_USED_BY_SW) == RB_DDC_ST_BUSY, "busy status");
    CHECK(rb_ddc_classify_status(RB_DDC_STAT_STOPPED_ON_NACK) == RB_DDC_ST_NACK, "nack status");
    CHECK(rb_ddc_classify_status(RB_DDC_STAT_DONE) == RB_DDC_ST_OK, "done status");

    /* 4. Synthetic EDID 1.4 block: 1920x1080 @ 60.000 Hz ("DEL", "DELL U2419H"). */
    uint8_t edid[128];
    memset(edid, 0, sizeof(edid));
    static const uint8_t hdr[8] = { 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00 };
    memcpy(edid, hdr, 8);
    /* PNP "DEL": D=4, E=5, L=12 -> (4<<10)|(5<<5)|12 = 0x10AC */
    edid[8] = 0x10; edid[9] = 0xAC;
    edid[10] = 0x34; edid[11] = 0x12; /* product 0x1234 */
    edid[18] = 1; edid[19] = 4;       /* EDID 1.4 */
    edid[20] = 0xA5;                  /* digital input */
    /* DTD0 at 54: 148.50 MHz (14850 = 0x3A02), 1920+280=2200, 1080+45=1125 -> 60.000 Hz */
    edid[54] = 0x02; edid[55] = 0x3A;
    edid[56] = 1920 & 0xFF; edid[57] = 280 & 0xFF;
    edid[58] = (uint8_t)(((1920 >> 8) << 4) | (280 >> 8));
    edid[59] = 1080 & 0xFF; edid[60] = 45 & 0xFF;
    edid[61] = (uint8_t)(((1080 >> 8) << 4) | (45 >> 8));
    /* Descriptor 1 at 72: Monitor Name (0xFC) "DELL U2419H\n" */
    edid[72] = 0; edid[73] = 0; edid[74] = 0; edid[75] = 0xFC; edid[76] = 0;
    memcpy(edid + 77, "DELL U2419H\x0A ", 13);
    edid[126] = 1; /* 1 CEA ext block */
    uint8_t sum = 0;
    for (int i = 0; i < 127; i++) { sum = (uint8_t)(sum + edid[i]); }
    edid[127] = (uint8_t)(0u - sum);

    struct rb_edid_summary s;
    CHECK(rb_edid_parse_summary(edid, sizeof(edid), &s) == 1, "valid EDID parsed");
    CHECK(s.valid == 1 && s.digital == 1, "EDID valid & digital");
    CHECK(strcmp(s.mfg, "DEL") == 0, "PNP mfg decoded as DEL");
    CHECK(s.product_code == 0x1234u, "product code decoded");
    CHECK(s.h_active == 1920u && s.v_active == 1080u, "preferred 1920x1080 decoded");
    CHECK(s.pix_khz == 148500u && s.refresh_mhz == 60000u, "148.5 MHz -> 60.000 Hz exact");
    CHECK(strcmp(s.name, "DELL U2419H") == 0, "monitor name trimmed properly");

    /* 5. Corrupt checksum rejected cleanly. */
    edid[127] ^= 0x01u;
    CHECK(rb_edid_parse_summary(edid, sizeof(edid), &s) == 0 && s.valid == 0,
          "bad checksum rejected");

#undef CHECK
    return bad;
}
