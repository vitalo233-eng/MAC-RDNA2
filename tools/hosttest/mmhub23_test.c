/* SPDX-License-Identifier: MIT */
/* Host unit tests for src/common/rb_mmhub23.h (Stage 6C MMHUB 2.4 VM remap). */
#include <stdio.h>
#include <string.h>
#include "rb_mmhub23.h"

int mmhub23_tests(void);

static void synthesize_mmhub20(uint32_t *regs, uint32_t seg0)
{
    memset(regs, 0, RB_MMHUB23_VM_REGS_DW * sizeof(uint32_t));
    regs[0]  = seg0 + 0x0873u;
    regs[1]  = seg0 + 0x0680u;
    regs[2]  = seg0 + 0x0681u;
    regs[3]  = seg0 + 0x0682u;
    regs[4]  = seg0 + 0x0698u;
    regs[5]  = seg0 + 0x0688u;
    regs[6]  = seg0 + 0x0689u;
    regs[7]  = seg0 + 0x068au;
    regs[8]  = seg0 + 0x068bu;
    regs[9]  = seg0 + 0x068cu;
    regs[10] = seg0 + 0x068du;
    regs[11] = seg0 + 0x068eu;
    for (uint32_t i = 0; i < 16u; i++) {
        uint32_t *c = regs + 12u + i * 7u;
        c[0] = seg0 + 0x072bu + i * 2u;
        c[1] = seg0 + 0x072cu + i * 2u;
        c[2] = seg0 + 0x074bu + i * 2u;
        c[3] = seg0 + 0x074cu + i * 2u;
        c[4] = seg0 + 0x076bu + i * 2u;
        c[5] = seg0 + 0x076cu + i * 2u;
        c[6] = seg0 + 0x06c0u + i;
    }
    for (uint32_t e = 0; e < 18u; e++) {
        uint32_t *g = regs + 124u + e * 5u;
        g[0] = seg0 + 0x0707u + e * 2u;
        g[1] = seg0 + 0x0708u + e * 2u;
        g[2] = seg0 + 0x06e3u + e;
        g[3] = seg0 + 0x06f5u + e;
        g[4] = seg0 + 0x06d1u + e;
    }
}

int mmhub23_tests(void)
{
    int bad = 0;
#define CHECK(c, msg) do { \
    if (!(c)) { printf("FAIL mmhub23: %s\n", (msg)); bad++; } \
} while (0)

    uint32_t regs[RB_MMHUB23_VM_REGS_DW];
    synthesize_mmhub20(regs, 0x17000u);

    uint32_t seg0 = 0;
    CHECK(rb_mmhub23_validate_v20(regs, &seg0) == 1 && seg0 == 0x17000u,
          "v2.0 layout validated and seg0 recovered");

    /* Corrupt one entry -> validation must refuse. */
    regs[127] ^= 1u;
    CHECK(rb_mmhub23_validate_v20(regs, NULL) == 0, "corrupt v2.0 layout refused");
    regs[127] ^= 1u;

    /* Remap to MMHUB 2.3/2.4 (BASE_IDX 1 = 0x1A000). */
    rb_mmhub23_fill_vm_regs(regs, RB_MMHUB23_SEG1_DW);

    CHECK(regs[0]  == 0x1A8F3u, "L1 TLB CNTL = 0x1A8F3");
    CHECK(regs[1]  == 0x1A700u, "L2 CNTL = 0x1A700");
    CHECK(regs[4]  == 0x1A718u, "L2 CNTL4 = 0x1A718");
    CHECK(regs[9]  == 0x1A70Cu, "FAULT_STATUS = 0x1A70C");
    CHECK(regs[12] == 0x1A940u, "CTX0 BASE_LO = 0x1A940");
    CHECK(regs[14] == 0x1A942u, "CTX0 START_LO = 0x1A942");
    CHECK(regs[16] == 0x1A944u, "CTX0 END_LO = 0x1A944");
    CHECK(regs[18] == 0x1A740u, "CTX0 CNTL = 0x1A740");
    /* Context 15 */
    CHECK(regs[12 + 15 * 7 + 0] == 0x1A9B8u, "CTX15 BASE_LO = 0x1A9B8");
    CHECK(regs[12 + 15 * 7 + 6] == 0x1A74Fu, "CTX15 CNTL = 0x1A74F");
    /* Invalidate engine 0 */
    CHECK(regs[124 + 0] == 0x1AA03u, "ENG0 ADDR_LO = 0x1AA03");
    CHECK(regs[124 + 1] == 0x1AA04u, "ENG0 ADDR_HI = 0x1AA04");
    CHECK(regs[124 + 2] == 0x1AA01u, "ENG0 REQ = 0x1AA01");
    CHECK(regs[124 + 3] == 0x1AA02u, "ENG0 ACK = 0x1AA02");
    CHECK(regs[124 + 4] == 0x1AA00u, "ENG0 SEM = 0x1AA00");
    /* Invalidate engine 17 */
    CHECK(regs[124 + 17 * 5 + 2] == 0x1AA89u, "ENG17 REQ = 0x1AA89");
    CHECK(regs[124 + 17 * 5 + 3] == 0x1AA8Au, "ENG17 ACK = 0x1AA8A");
    CHECK(regs[124 + 17 * 5 + 4] == 0x1AA88u, "ENG17 SEM = 0x1AA88");

    /* Already-remapped table must NOT re-match v2.0 validator. */
    CHECK(rb_mmhub23_validate_v20(regs, NULL) == 0, "remapped table does not re-match v2.0");

    /* MMHUB 2.3/2.4 aperture byte offsets and CONTEXT0 PTB self-check helper. */
    CHECK(rb_mmhub23_reg_byte_off(RB_MMHUB23_REG_CTX0_PTB_LO) == 0x1A940u * 4u, "CTX0_PTB_LO byte off");
    CHECK(rb_mmhub23_reg_byte_off(RB_MMHUB23_REG_SYS_APER_LO) == 0x1A8F1u * 4u, "SYS_APER_LO byte off");
    CHECK(rb_mmhub23_reg_byte_off(RB_MMHUB23_REG_AGP_TOP)     == 0x1A8EEu * 4u, "AGP_TOP byte off");
    {
        uint64_t want = 0;
        const uint64_t fb_off = 0x0FDFA000ULL;
        const uint64_t vbo    = 0x780000000ULL;
        CHECK(rb_mmhub23_patch_ptb(fb_off | 1ULL, fb_off, vbo, &want) == 1 &&
              want == (fb_off + vbo + 1ULL), "unshifted PTB patched");
        CHECK(rb_mmhub23_patch_ptb((fb_off + vbo) | 1ULL, fb_off, vbo, &want) == 2 &&
              want == ((fb_off + vbo) | 1ULL), "already-patched PTB idempotent");
        CHECK(rb_mmhub23_patch_ptb(0ULL, fb_off, vbo, &want) == 3 &&
              want == (fb_off + vbo + 1ULL), "zero PTB mirrors verified value");
        CHECK(rb_mmhub23_patch_ptb(0x12345001ULL, fb_off, vbo, &want) == 0,
              "unexpected PTB refused");
    }

#undef CHECK
    return bad;
}
