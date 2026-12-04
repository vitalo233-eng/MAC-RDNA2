/* SPDX-License-Identifier: MIT */
/* Host unit tests for src/common/rb_acpi_s3.h (Stage 6D ACPI S3 vs S0ix). */
#include <stdio.h>
#include <string.h>
#include "rb_acpi_s3.h"

int acpi_s3_tests(void);

int acpi_s3_tests(void)
{
    int bad = 0;
#define CHECK(c, msg) do { \
    if (!(c)) { printf("FAIL acpi_s3: %s\n", (msg)); bad++; } \
} while (0)

    uint8_t fadt[276];
    uint8_t dsdt[64];
    struct rb_acpi_s3_info info;

    /* 1. Null / short tables refused cleanly. */
    rb_acpi_s3_analyze(NULL, 0, NULL, 0, &info);
    CHECK(info.fadt_ok == 0 && info.s0ix_capable == 0 &&
          info.dsdt_has_s3 == 0 && info.s3_supported == 0,
          "NULL inputs produce all-zero info");

    memset(fadt, 0, sizeof(fadt));
    memcpy(fadt, "XXXX", 4);
    rb_acpi_s3_analyze(fadt, sizeof(fadt), NULL, 0, &info);
    CHECK(info.fadt_ok == 0, "wrong FADT signature rejected");

    /* 2. Classic S3 laptop: FACP without bit 21 + DSDT with Name (_S3, ...). */
    memset(fadt, 0, sizeof(fadt));
    memcpy(fadt, "FACP", 4);
    fadt[112] = 0x05; /* WBINVD | SLP_BUTTON, no bit 21 */
    memset(dsdt, 0, sizeof(dsdt));
    memcpy(dsdt, "DSDT", 4);
    dsdt[40] = 0x08; dsdt[41] = '_'; dsdt[42] = 'S'; dsdt[43] = '3'; dsdt[44] = '_';
    rb_acpi_s3_analyze(fadt, sizeof(fadt), dsdt, sizeof(dsdt), &info);
    CHECK(info.fadt_ok == 1, "valid FACP parsed");
    CHECK(info.fadt_flags == 0x05u, "FADT flags match");
    CHECK(info.s0ix_capable == 0, "bit 21 clear -> not S0ix");
    CHECK(info.dsdt_has_s3 == 1, "_S3_ NameOp detected");
    CHECK(info.s3_supported == 1, "classic S3 supported");

    /* 3. Root-prefixed \_S3_ NameOp detected too. */
    memset(dsdt, 0, sizeof(dsdt));
    memcpy(dsdt, "DSDT", 4);
    dsdt[38] = 0x08; dsdt[39] = '\\'; dsdt[40] = '_'; dsdt[41] = 'S'; dsdt[42] = '3'; dsdt[43] = '_';
    CHECK(rb_acpi_aml_has_s3(dsdt, sizeof(dsdt)) == 1, "root-prefixed \\_S3_ detected");

    /* 4. Modern Standby (S0ix) laptop: FACP bit 21 set -> s3_supported == 0 even if _S3 exists. */
    fadt[114] = 0x20; /* bit 21 = 0x00200000 */
    rb_acpi_s3_analyze(fadt, sizeof(fadt), dsdt, sizeof(dsdt), &info);
    CHECK(info.fadt_ok == 1 && info.s0ix_capable == 1, "bit 21 set -> S0ix");
    CHECK(info.fadt_flags == 0x00200005u, "FADT flags include S0ix bit");
    CHECK(info.s3_supported == 0, "S0ix laptop reports s3_supported=0");

    /* 5. _S3_ inside header (< 36) or without NameOp 0x08 must NOT match. */
    memset(dsdt, 0, sizeof(dsdt));
    memcpy(dsdt, "DSDT", 4);
    dsdt[10] = 0x08; memcpy(dsdt + 11, "_S3_", 4);
    dsdt[44] = 0x14; memcpy(dsdt + 45, "_S3_", 4); /* MethodOp, not NameOp */
    CHECK(rb_acpi_aml_has_s3(dsdt, sizeof(dsdt)) == 0,
          "header bytes and non-NameOp _S3_ do not false-positive");

#undef CHECK
    return bad;
}
