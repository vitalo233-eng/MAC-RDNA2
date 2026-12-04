/* SPDX-License-Identifier: MIT */
/* Stage 6D: ACPI S3 vs S0ix (Modern Standby) hardware capability parser.
 *
 * Pure freestanding C header used by RembrandtGPU.kext (reading FACP & DSDT
 * from AppleACPIPlatformExpert's table cache) and host-tested in acpi_s3_test.c.
 *
 * ACPI 6.5 specification:
 *   - FADT ("FACP") Fixed Feature Flags sit at byte offset 112 (u32 LE).
 *     Bit 21 (0x00200000) is LOW_POWER_S0_IDLE_CAPABLE (S0ix / Modern Standby).
 *   - DSDT (or SSDT) declares ACPI S3 sleep state via AML NameOp (0x08)
 *     followed by the 4-character NameSeg "_S3_" (0x5F 0x53 0x33 0x5F),
 *     optionally prefixed with root '\' (0x5C).
 */
#ifndef RB_ACPI_S3_H
#define RB_ACPI_S3_H

#include <stdint.h>
#include <stddef.h>

#define RB_ACPI_FADT_MIN_LEN          116u
#define RB_ACPI_FADT_FLAGS_OFF        112u
#define RB_ACPI_FADT_FLAG_S0IX        (1u << 21)

struct rb_acpi_s3_info {
    uint32_t fadt_len;
    uint32_t fadt_flags;
    uint8_t  fadt_ok;
    uint8_t  s0ix_capable;    /* FADT LOW_POWER_S0_IDLE_CAPABLE (bit 21) */
    uint8_t  dsdt_has_s3;     /* AML NameOp ("_S3_") found in DSDT */
    uint8_t  s3_supported;    /* dsdt_has_s3 && !s0ix_capable */
};

static inline uint32_t rb_acpi_rd32_le(const uint8_t *p)
{
    return (uint32_t)p[0]
         | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16)
         | ((uint32_t)p[3] << 24);
}

/* Parse FADT ("FACP") Fixed Feature Flags. Returns 1 on valid FACP, 0 otherwise. */
static inline int rb_acpi_parse_fadt(const uint8_t *buf, size_t len,
                                     uint32_t *out_flags, uint8_t *out_s0ix)
{
    if (!buf || len < RB_ACPI_FADT_MIN_LEN) {
        return 0;
    }
    if (buf[0] != 'F' || buf[1] != 'A' || buf[2] != 'C' || buf[3] != 'P') {
        return 0;
    }
    uint32_t flags = rb_acpi_rd32_le(buf + RB_ACPI_FADT_FLAGS_OFF);
    if (out_flags) { *out_flags = flags; }
    if (out_s0ix)  { *out_s0ix = (flags & RB_ACPI_FADT_FLAG_S0IX) ? 1u : 0u; }
    return 1;
}

/* Scan an ACPI AML table (DSDT or SSDT) for an AML NameOp declaring _S3_:
 *   0x08 0x5F 0x53 0x33 0x5F        (Name (_S3, ...))
 *   0x08 0x5C 0x5F 0x53 0x33 0x5F   (Name (\_S3, ...))
 * Skips the 36-byte ACPI SDT header when present. Returns 1 if found, 0 else. */
static inline int rb_acpi_aml_has_s3(const uint8_t *buf, size_t len)
{
    if (!buf || len < 41u) {
        return 0;
    }
    size_t start = 36u;
    for (size_t i = start; i + 5u <= len; i++) {
        if (buf[i] != 0x08u) {
            continue;
        }
        size_t p = i + 1u;
        if (p < len && buf[p] == 0x5Cu) {
            p++;
        }
        if (p + 4u <= len &&
            buf[p] == '_' && buf[p + 1u] == 'S' &&
            buf[p + 2u] == '3' && buf[p + 3u] == '_') {
            return 1;
        }
    }
    return 0;
}

static inline void rb_acpi_s3_analyze(const uint8_t *fadt, size_t fadt_len,
                                      const uint8_t *dsdt, size_t dsdt_len,
                                      struct rb_acpi_s3_info *out)
{
    if (!out) { return; }
    out->fadt_len     = (uint32_t)fadt_len;
    out->fadt_flags   = 0u;
    out->fadt_ok      = 0u;
    out->s0ix_capable = 0u;
    out->dsdt_has_s3  = 0u;
    out->s3_supported = 0u;

    if (rb_acpi_parse_fadt(fadt, fadt_len, &out->fadt_flags, &out->s0ix_capable)) {
        out->fadt_ok = 1u;
    }
    if (rb_acpi_aml_has_s3(dsdt, dsdt_len)) {
        out->dsdt_has_s3 = 1u;
    }
    out->s3_supported = (out->dsdt_has_s3 && !out->s0ix_capable) ? 1u : 0u;
}

#endif /* RB_ACPI_S3_H */
