/* SPDX-License-Identifier: MIT */
#include "rb_gc_golden.h"
#include <stdio.h>
#include <string.h>

int gc_golden_tests(void)
{
    int bad = 0;

    if (rb_gc_reg_byte_off(0u, RB_GC_REG_SDMA0_GB_ADDR_CONFIG) != (0x1260u + 0x001eu) * 4u) {
        printf("FAIL SDMA0_GB_ADDR_CONFIG byte offset\n");
        bad++;
    }
    if (rb_gc_reg_byte_off(0u, RB_GC_REG_GB_ADDR_CONFIG) != (0x1260u + 0x13deu) * 4u) {
        printf("FAIL GB_ADDR_CONFIG byte offset\n");
        bad++;
    }
    if (rb_gc_reg_byte_off(1u, RB_GC_REG_PA_SC_TILE_STEERING_OVERRIDE) != (0xa000u + 0x00d7u) * 4u) {
        printf("FAIL PA_SC_TILE_STEERING_OVERRIDE byte offset\n");
        bad++;
    }
    if (rb_gc_rmw(0x12345678u, 0x000000ffu, 0x000000e4u) != 0x123456e4u) {
        printf("FAIL rb_gc_rmw partial mask\n");
        bad++;
    }
    if (rb_gc_rmw(0xdeadbeefu, 0xffffffffu, 0xfffffff3u) != 0xfffffff3u) {
        printf("FAIL rb_gc_rmw full mask\n");
        bad++;
    }
    if (RB_GC_10_3_3_GOLDEN_COUNT != 18u) {
        printf("FAIL golden count %u != 18\n", RB_GC_10_3_3_GOLDEN_COUNT);
        bad++;
    }
    for (uint32_t i = 0; i < RB_GC_10_3_3_GOLDEN_COUNT; i++) {
        const struct rb_gc_golden_reg *r = &rb_gc_10_3_3_golden[i];
        if (!r->diag_key || !r->diag_key[0] || r->mask == 0u || r->base_idx > 1u) {
            printf("FAIL invalid golden entry %u\n", i);
            bad++;
        }
        for (uint32_t j = i + 1; j < RB_GC_10_3_3_GOLDEN_COUNT; j++) {
            if (strcmp(r->diag_key, rb_gc_10_3_3_golden[j].diag_key) == 0) {
                printf("FAIL duplicate diag_key %s\n", r->diag_key);
                bad++;
            }
            if (r->base_idx == rb_gc_10_3_3_golden[j].base_idx &&
                r->reg_dw == rb_gc_10_3_3_golden[j].reg_dw) {
                printf("FAIL duplicate reg offset %u:%x\n", r->base_idx, r->reg_dw);
                bad++;
            }
        }
    }

    /* VCN 3.1.1 register offsets and sendPMCommand synthetic reply helper */
    if (rb_vcn_reg_byte_off(RB_VCN_REG_DPG_PAUSE) != (0x7e00u + 0x0014u) * 4u ||
        rb_vcn_reg_byte_off(RB_VCN_REG_RBC_RB_RPTR) != (0x7e00u + 0x02e0u) * 4u ||
        rb_vcn_reg_byte_off(RB_VCN_REG_RBC_RB_WPTR) != (0x7e00u + 0x02e1u) * 4u ||
        rb_vcn_reg_byte_off(RB_VCN_REG_RB_RPTR2) != (0x7e00u + 0x00b2u) * 4u ||
        rb_vcn_reg_byte_off(RB_VCN_REG_RB_WPTR2) != (0x7e00u + 0x00b3u) * 4u) {
        printf("FAIL VCN 3.1.1 reg byte offsets\n");
        bad++;
    }
    {
        uint8_t buf[0x48];
        memset(buf, 0xaa, sizeof(buf));
        if (rb_vcn31_pm_reply(RB_VCN_PM_SUBCMD_SETUP_STATE, buf, sizeof(buf)) != 1 ||
            buf[0x10] != 0 || buf[0x13] != 0) {
            printf("FAIL rb_vcn31_pm_reply SETUP_STATE\n");
            bad++;
        }
        memset(buf, 0xaa, sizeof(buf));
        if (rb_vcn31_pm_reply(RB_VCN_PM_SUBCMD_QUERY_CAP, buf, 0x14) != 1 ||
            buf[4] != 1 || buf[0] != 0) {
            printf("FAIL rb_vcn31_pm_reply QUERY_CAP\n");
            bad++;
        }
        if (rb_vcn31_pm_reply(RB_VCN_PM_SUBCMD_NOTIFY_CTX, NULL, 0) != 1) {
            printf("FAIL rb_vcn31_pm_reply NOTIFY_CTX\n");
            bad++;
        }
        if (rb_vcn31_pm_reply(0xdeadbeefu, buf, 8) != 0) {
            printf("FAIL rb_vcn31_pm_reply unknown subcmd\n");
            bad++;
        }
    }

    printf("gc_golden: 18 Linux v6.6 GC 10.3.3 golden regs + SDMA0_GB_ADDR_CONFIG + VCN 3.1.1%s\n",
           bad ? " FAILED" : ": passed");
    return bad;
}
