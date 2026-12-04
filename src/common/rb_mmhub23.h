/* SPDX-License-Identifier: MIT */
/* Stage 6C: MMHUB 2.3/2.4 (Rembrandt / Yellow Carp) VM register table patch
 * for AMDRadeonX6000_AMDMMHub_2_0_0::fillVMRegisters(AMD_GFX10_VM_REGS_PER_HUB*).
 *
 * Apple's Navi 21 accelerator uses AMDMMHub_2_0_0 (mmhub_2_0_0_offset.h,
 * BASE_IDX 0, SoA layout). Rembrandt silicon implements MMHUB 2.4.0 which
 * follows Linux v6.6 mmhub_2_3_0_offset.h (BASE_IDX 1 = 0x1A000 dwords,
 * AoS stride-8 layout for all 16 VM contexts and 18 VM invalidate engines).
 *
 * Without this remap, the first MMHUB TLB invalidation (triggered when VCN0
 * maps GPU virtual memory via VMPT/SDMA0_PAGE) polls Navi 21's wrong
 * MMVM_INVALIDATE_ENG*_ACK address forever and stalls SDMA0.
 *
 * Pure freestanding C: zero kernel dependencies, host-tested in mmhub23_test.c.
 */
#ifndef RB_MMHUB23_H
#define RB_MMHUB23_H

#include <stdint.h>

#define RB_MMHUB23_SEG1_DW      0x1A000u  /* IP Discovery HWID 27, BASE_IDX 1 */
#define RB_MMHUB23_VM_REGS_DW   214u      /* 0x358 bytes = sizeof(AMD_GFX10_VM_REGS_PER_HUB) */
#define RB_MMHUB23_NUM_CTX      16u
#define RB_MMHUB23_NUM_ENG      18u

/* MMHUB 2.3/2.4 BASE_IDX 1 register offsets (Linux v6.6 mmhub_2_3_0_offset.h). */
#define RB_MMHUB23_REG_L2_CNTL        0x0700u /* mmMMVM_L2_CNTL */
#define RB_MMHUB23_REG_L2_CNTL2       0x0701u /* mmMMVM_L2_CNTL2 */
#define RB_MMHUB23_REG_CTX0_CNTL      0x0740u /* mmMMVM_CONTEXT0_CNTL */
#define RB_MMHUB23_REG_FB_OFFSET      0x08d7u /* mmMMMC_VM_FB_OFFSET */
#define RB_MMHUB23_REG_FB_LOC_BASE    0x08ecu /* mmMMMC_VM_FB_LOCATION_BASE */
#define RB_MMHUB23_REG_FB_LOC_TOP     0x08edu /* mmMMMC_VM_FB_LOCATION_TOP */
#define RB_MMHUB23_REG_AGP_TOP        0x08eeu /* mmMMMC_VM_AGP_TOP */
#define RB_MMHUB23_REG_AGP_BOT        0x08efu /* mmMMMC_VM_AGP_BOT */
#define RB_MMHUB23_REG_AGP_BASE       0x08f0u /* mmMMMC_VM_AGP_BASE */
#define RB_MMHUB23_REG_SYS_APER_LO    0x08f1u /* mmMMMC_VM_SYSTEM_APERTURE_LOW_ADDR */
#define RB_MMHUB23_REG_SYS_APER_HI    0x08f2u /* mmMMMC_VM_SYSTEM_APERTURE_HIGH_ADDR */
#define RB_MMHUB23_REG_L1_TLB_CNTL    0x08f3u /* mmMMMC_VM_MX_L1_TLB_CNTL */
#define RB_MMHUB23_REG_CTX0_PTB_LO    0x0940u /* mmMMVM_CONTEXT0_PAGE_TABLE_BASE_ADDR_LO32 */
#define RB_MMHUB23_REG_CTX0_PTB_HI    0x0941u /* mmMMVM_CONTEXT0_PAGE_TABLE_BASE_ADDR_HI32 */
#define RB_MMHUB23_REG_CTX0_START_LO  0x0942u /* mmMMVM_CONTEXT0_PAGE_TABLE_START_ADDR_LO32 */
#define RB_MMHUB23_REG_CTX0_START_HI  0x0943u /* mmMMVM_CONTEXT0_PAGE_TABLE_START_ADDR_HI32 */
#define RB_MMHUB23_REG_CTX0_END_LO    0x0944u /* mmMMVM_CONTEXT0_PAGE_TABLE_END_ADDR_LO32 */
#define RB_MMHUB23_REG_CTX0_END_HI    0x0945u /* mmMMVM_CONTEXT0_PAGE_TABLE_END_ADDR_HI32 */

static inline uint32_t rb_mmhub23_reg_byte_off(uint32_t reg_dw)
{
    return (RB_MMHUB23_SEG1_DW + reg_dw) * 4u;
}

/* Self-checking MMHUB CONTEXT0 PAGE_TABLE_BASE_ADDR correction (mirrors 2em).
 * Apple writes carve-out offset `fb_off | flags` (missing APU vram_base_offset),
 * causing MMHUB VMID 0 (VCN0 rings) to walk unshifted host RAM and fault.
 * Returns:
 *   1 = needs patch (`*out_want = fb_off + vram_base_offset + flags`)
 *   2 = already patched (`*out_want = cur_ptb`)
 *   3 = register is zero; caller may mirror verified GFXHUB PTB (`*out_want = fb_off + vram_base_offset + 1`)
 *   0 = unexpected value, refuse to touch. */
static inline int rb_mmhub23_patch_ptb(uint64_t cur_ptb, uint64_t fb_off,
                                       uint64_t vram_base_offset,
                                       uint64_t *out_want)
{
    if (fb_off == 0u || vram_base_offset == 0u || !out_want) {
        return 0;
    }
    uint64_t addr  = cur_ptb & ~0xFFFULL;
    uint64_t flags = cur_ptb & 0xFFFULL;
    if (cur_ptb == 0u) {
        *out_want = fb_off + vram_base_offset + 1ULL;
        return 3;
    }
    if (addr == fb_off) {
        *out_want = fb_off + vram_base_offset + flags;
        return 1;
    }
    if (addr == fb_off + vram_base_offset) {
        *out_want = cur_ptb;
        return 2;
    }
    return 0;
}

/* Verify that `regs` has the exact mmhub_2_0_0 layout produced by Apple's
 * AMDMMHub_2_0_0::fillVMRegisters before rewriting it in-place. Returns 1 on
 * exact match (and writes orig_seg0 if non-NULL), 0 otherwise. */
static inline int rb_mmhub23_validate_v20(const uint32_t *regs, uint32_t *orig_seg0_out)
{
    if (!regs) { return 0; }
    if (regs[1] < 0x0680u) { return 0; }
    uint32_t seg0 = regs[1] - 0x0680u;
    if (regs[0]  != seg0 + 0x0873u) { return 0; } /* MMMC_VM_MX_L1_TLB_CNTL */
    if (regs[4]  != seg0 + 0x0698u) { return 0; } /* MMVM_L2_CNTL4 */
    if (regs[9]  != seg0 + 0x068cu) { return 0; } /* MMVM_L2_PROTECTION_FAULT_STATUS */
    if (regs[12] != seg0 + 0x072bu) { return 0; } /* CONTEXT0_PAGE_TABLE_BASE_ADDR_LO32 */
    if (regs[18] != seg0 + 0x06c0u) { return 0; } /* CONTEXT0_CNTL */
    if (regs[124] != seg0 + 0x0707u) { return 0; } /* INVALIDATE_ENG0_ADDR_RANGE_LO32 */
    if (regs[126] != seg0 + 0x06e3u) { return 0; } /* INVALIDATE_ENG0_REQ */
    if (regs[127] != seg0 + 0x06f5u) { return 0; } /* INVALIDATE_ENG0_ACK */
    if (regs[128] != seg0 + 0x06d1u) { return 0; } /* INVALIDATE_ENG0_SEM */
    if (orig_seg0_out) { *orig_seg0_out = seg0; }
    return 1;
}

/* Populate AMD_GFX10_VM_REGS_PER_HUB with Linux v6.6 mmhub_2_3_0_offset.h
 * dword addresses relative to MMHUB BASE_IDX 1 (`seg1_dw` = 0x1A000). */
static inline void rb_mmhub23_fill_vm_regs(uint32_t *regs, uint32_t seg1_dw)
{
    if (!regs) { return; }

    /* +0x000 .. +0x02c: L1 TLB, L2 CNTL 1..4, L2 protection fault regs */
    regs[0]  = seg1_dw + 0x08f3u; /* mmMMMC_VM_MX_L1_TLB_CNTL */
    regs[1]  = seg1_dw + 0x0700u; /* mmMMVM_L2_CNTL */
    regs[2]  = seg1_dw + 0x0701u; /* mmMMVM_L2_CNTL2 */
    regs[3]  = seg1_dw + 0x0702u; /* mmMMVM_L2_CNTL3 */
    regs[4]  = seg1_dw + 0x0718u; /* mmMMVM_L2_CNTL4 */
    regs[5]  = seg1_dw + 0x0708u; /* mmMMVM_L2_PROTECTION_FAULT_CNTL */
    regs[6]  = seg1_dw + 0x0709u; /* mmMMVM_L2_PROTECTION_FAULT_CNTL2 */
    regs[7]  = seg1_dw + 0x070au; /* mmMMVM_L2_PROTECTION_FAULT_MM_CNTL3 */
    regs[8]  = seg1_dw + 0x070bu; /* mmMMVM_L2_PROTECTION_FAULT_MM_CNTL4 */
    regs[9]  = seg1_dw + 0x070cu; /* mmMMVM_L2_PROTECTION_FAULT_STATUS */
    regs[10] = seg1_dw + 0x070du; /* mmMMVM_L2_PROTECTION_FAULT_ADDR_LO32 */
    regs[11] = seg1_dw + 0x070eu; /* mmMMVM_L2_PROTECTION_FAULT_ADDR_HI32 */

    /* +0x030 .. +0x1ec: 16 VM contexts (7 dwords each; AoS stride 8 in mmhub 2.3) */
    for (uint32_t i = 0; i < RB_MMHUB23_NUM_CTX; i++) {
        uint32_t *c = regs + 12u + i * 7u;
        uint32_t pt = seg1_dw + 0x0940u + i * 8u;
        c[0] = pt + 0u;              /* CONTEXTi_PAGE_TABLE_BASE_ADDR_LO32 */
        c[1] = pt + 1u;              /* CONTEXTi_PAGE_TABLE_BASE_ADDR_HI32 */
        c[2] = pt + 2u;              /* CONTEXTi_PAGE_TABLE_START_ADDR_LO32 */
        c[3] = pt + 3u;              /* CONTEXTi_PAGE_TABLE_START_ADDR_HI32 */
        c[4] = pt + 4u;              /* CONTEXTi_PAGE_TABLE_END_ADDR_LO32 */
        c[5] = pt + 5u;              /* CONTEXTi_PAGE_TABLE_END_ADDR_HI32 */
        c[6] = seg1_dw + 0x0740u + i;/* CONTEXTi_CNTL */
    }

    /* +0x1f0 .. +0x354: 18 VM invalidate engines (5 dwords each; AoS stride 8) */
    for (uint32_t e = 0; e < RB_MMHUB23_NUM_ENG; e++) {
        uint32_t *g = regs + 124u + e * 5u;
        uint32_t eb = seg1_dw + 0x0a00u + e * 8u;
        g[0] = eb + 3u;              /* INVALIDATE_ENGe_ADDR_RANGE_LO32 */
        g[1] = eb + 4u;              /* INVALIDATE_ENGe_ADDR_RANGE_HI32 */
        g[2] = eb + 1u;              /* INVALIDATE_ENGe_REQ */
        g[3] = eb + 2u;              /* INVALIDATE_ENGe_ACK */
        g[4] = eb + 0u;              /* INVALIDATE_ENGe_SEM */
    }
}

#endif /* RB_MMHUB23_H */
