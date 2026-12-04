#ifndef RB_SURF_LINEAR_H
#define RB_SURF_LINEAR_H

/*
 * rb_surf_linear.h - AddrLib2 linear-force eligibility filter for GFX10 / RDNA 2.
 *
 * Background:
 *   RembrandtGPU's 2ld/2lf/2oo hooks (`hooked_swizmode_2la` and
 *   `hooked_surfinfo_2lf`) force kernel-managed 2D color/display surfaces to
 *   `ADDR_SW_LINEAR` (0) so CPU-accessible IOSurface / WindowServer / desktop
 *   paths never disagree with the GPU's tiling.
 *
 *   However, GFX10 AddrLib (`Gfx10Lib::HwlComputeSurfaceInfoSanityCheck`)
 *   rejects `ADDR_SW_LINEAR` for surfaces whose hardware blocks require tiled
 *   layouts — specifically depth, stencil, FMASK, PRT, MSAA (samples/frags > 1),
 *   and 3D volumes. When `AMDRadeonX6000_AMDAccelResourceAddr2::shapeSurfaceBuffer`
 *   calls `AMDHWAlignManager2::getSurfaceInfo2` for an OpenGL window's depth
 *   buffer (`flags.depth=1`, `swizzleMode=0x18 [ADDR_SW_64KB_Z_X]`), blindly
 *   overwriting `swizzleMode` to `0` causes AddrLib to return `ADDR_INVALIDPARAMS`
 *   and leave `out->surfSize = 0`. `IOAccelResource2::initSurfaceBuffer` then
 *   silently skips allocating `fVidMemory`, causing every `glFinish` /
 *   `CGLFlushDrawable` to fail with:
 *       IOAccelResource2::map(): no memory. resType=0x1
 *       IOAccelGLContext2::processDataBuffers: Failed to wire down surface drawable
 *       -> submit status 0x84000000 -> GL_OUT_OF_MEMORY (0x505) -> black screen
 *   for every 3D OpenGL game (Unity, Steam, etc.) requesting a depth buffer.
 *
 * Struct offsets verified from macOS 26 AMDRadeonX6000 disassembly
 * (`shapeSurfaceBuffer` @ 0xbdde088, `getPreferredSwizzleMode2` @ 0xbe2078a):
 *   _ADDR2_COMPUTE_SURFACE_INFO_INPUT (size 0x38):
 *     +0x00 size          +0x04 flags        +0x08 swizzleMode  +0x0c resourceType
 *     +0x10 format        +0x14 bpp          +0x18 width        +0x1c height
 *     +0x20 numSlices     +0x24 numMipLevels +0x28 numSamples   +0x2c numFrags
 */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ADDR2_SURFACE_FLAGS bit positions (AMD AddrLib2 / AMDRadeonX6000). */
#define RB_ADDR2_FLAG_COLOR     (1u << 0)   /* 0x0001 (also bit 9 = 0x200 on Apple) */
#define RB_ADDR2_FLAG_DEPTH     (1u << 1)   /* 0x0002: depth surface (DB)           */
#define RB_ADDR2_FLAG_STENCIL   (1u << 2)   /* 0x0004: stencil surface (DB)         */
#define RB_ADDR2_FLAG_FMASK     (1u << 3)   /* 0x0008: MSAA fragment mask           */
#define RB_ADDR2_FLAG_CUBE      (1u << 4)   /* 0x0010: cubemap                      */
#define RB_ADDR2_FLAG_DISPLAY   (1u << 5)   /* 0x0020: scanout / displayable        */
#define RB_ADDR2_FLAG_PRT       (1u << 10)  /* 0x0400: partially resident texture   */

/* Flags that GFX10 AddrLib forbids from using ADDR_SW_LINEAR. */
#define RB_ADDR2_NONLINEAR_FLAGS \
    (RB_ADDR2_FLAG_DEPTH | RB_ADDR2_FLAG_STENCIL | \
     RB_ADDR2_FLAG_FMASK | RB_ADDR2_FLAG_PRT)

/* AddrResourceType values. */
#define RB_ADDR2_RSRC_TEX_1D    0u
#define RB_ADDR2_RSRC_TEX_2D    1u
#define RB_ADDR2_RSRC_TEX_3D    2u

/* Returns 1 if `swizzleMode` is one of GFX10's Z-buffer-only swizzle modes:
 *   4 (4KB_Z), 8 (64KB_Z), 12 (VAR_Z), 16 (64KB_Z_T),
 *  20 (4KB_Z_X), 24 (64KB_Z_X), 28 (VAR_Z_X). */
static inline int rb_addr2_is_z_swizzle(uint32_t swizzle_mode)
{
    return (swizzle_mode >= 4u && swizzle_mode <= 28u &&
            (swizzle_mode & 3u) == 0u) ? 1 : 0;
}

/*
 * Returns 1 if it is safe for RembrandtGPU's 2ld/2lf linear-force hook to
 * replace `swizzle_mode` with `ADDR_SW_LINEAR` (0), or 0 if the surface must
 * keep its tiled swizzle mode so GFX10 AddrLib and hardware DB/MSAA blocks
 * succeed.
 */
static inline int rb_surf_can_force_linear(uint32_t flags,
                                           uint32_t swizzle_mode,
                                           uint32_t resource_type,
                                           uint32_t num_samples,
                                           uint32_t num_frags)
{
    if ((flags & RB_ADDR2_NONLINEAR_FLAGS) != 0u) {
        return 0;
    }
    if (num_samples > 1u || num_frags > 1u) {
        return 0;
    }
    if (resource_type == RB_ADDR2_RSRC_TEX_3D) {
        return 0;
    }
    if (rb_addr2_is_z_swizzle(swizzle_mode)) {
        return 0;
    }
    return 1;
}

#ifdef __cplusplus
}
#endif

#endif /* RB_SURF_LINEAR_H */
