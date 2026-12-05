/* SPDX-License-Identifier: MIT */
/* DCN 3.1.2 hardware cursor (HUBP0 CURSOR0_0 + DPP0 CNVC_CUR0) in RBAMDFramebuffer.
 *
 * Uses a dedicated 64 KB BAR0 subrange strictly clear of both the GOP
 * framebuffer [0, geoAper) and the accelerator's ATY VRAM window [16 MB, ..),
 * mapped cache-inhibited for CPU upload and addressed directly by DCN HUBP0 at
 * MC address (hubpOrig + curBarOff).
 *
 * All register programming follows Linux v6.6 amdgpu (hubp2_cursor_set_* and
 * dpp3_set_cursor_attributes / dpp1_set_cursor_position).
 */
#include "RBAMDFramebuffer.hpp"

#include <IOKit/IOLib.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/graphics/IOGraphicsInterfaceTypes.h>

extern "C" {
#include "rb_cursor.h"
#include "rb_dcn_deny.h"
#include "rb_hubp.h"
}

#define LOG(fmt, ...) IOLog("RBAMDFramebuffer: " fmt "\n", ##__VA_ARGS__)

static const uint32_t kCurDmuSeg2 = 0x34c0u;

void RBAMDFramebuffer::curReset(void)
{
    curArmed       = false;
    curReady       = false;
    curHwEnable    = true;
    curRefuse      = 0;
    curMode        = RB_CUR_MODE_UNPREMUL_ARGB;
    curBarOff      = 0;
    curMcAddr      = 0;
    curVramMem     = nullptr;
    curVramMap     = nullptr;
    curVram        = nullptr;
    curScratch     = nullptr;
    curImgW        = 0;
    curImgH        = 0;
    curImgPitch    = 0;
    curImgCalls    = 0;
    curImgOk       = 0;
    curImgFail     = 0;
    curStateCalls  = 0;
    curVisible     = false;
    curLastX       = 0;
    curLastY       = 0;
    curLastHotX    = 0;
    curLastHotY    = 0;
    curCtlLive     = 0;
    curCnvcCtlLive = 0;
    curPosLive     = 0;
}

bool RBAMDFramebuffer::curSetup(IODeviceMemory *bar0, uint64_t atyOffset)
{
    curReady  = false;
    curRefuse = 0;
    if (!curArmed) {
        curRefuse = 1;
        return false;
    }
    if (!hubpReady || !hubpRegs || !hubpOrig) {
        curRefuse = 2;
        return false;
    }
    if (!bar0 || !geoOk || !geoAper) {
        curRefuse = 3;
        return false;
    }
    if (rb_dcn_is_denied(RB_CUR_DW_SETTINGS) ||
        rb_dcn_is_denied(RB_CUR_DW_CONTROL) ||
        rb_dcn_is_denied(RB_CUR_DW_ADDR_LO) ||
        rb_dcn_is_denied(RB_CUR_DW_ADDR_HI) ||
        rb_dcn_is_denied(RB_CUR_DW_SIZE) ||
        rb_dcn_is_denied(RB_CUR_DW_POSITION) ||
        rb_dcn_is_denied(RB_CUR_DW_HOT_SPOT) ||
        rb_dcn_is_denied(RB_CUR_DW_DST_OFFSET) ||
        rb_dcn_is_denied(RB_CUR_DW_CNVC_CTL)) {
        curRefuse = 4;
        return false;
    }

    uint64_t off = 0;
    if (!rb_cur_choose_offset(bar0->getLength(), geoAper, atyOffset, &off)) {
        curRefuse = 5;
        return false;
    }
    const uint64_t mc = hubpOrig + off;
    if (rb_hubp_check_addr(mc, (uint32_t)(hubpOrig >> 32), RB_CUR_BUF_BYTES) !=
        RB_HUBP_OK) {
        curRefuse = 6;
        return false;
    }

    IODeviceMemory *sub = IODeviceMemory::withSubRange(bar0, off, RB_CUR_BUF_BYTES);
    if (!sub) {
        curRefuse = 7;
        return false;
    }
    IOMemoryMap *map = sub->map(kIOMapInhibitCache);
    if (!map) {
        sub->release();
        curRefuse = 8;
        return false;
    }
    volatile uint32_t *vram =
        reinterpret_cast<volatile uint32_t *>(map->getVirtualAddress());
    if (!vram) {
        map->release();
        sub->release();
        curRefuse = 8;
        return false;
    }

    uint8_t *scratch = static_cast<uint8_t *>(IOMalloc(RB_CUR_BUF_BYTES));
    if (!scratch) {
        map->release();
        sub->release();
        curRefuse = 9;
        return false;
    }
    bzero(scratch, RB_CUR_BUF_BYTES);
    for (uint32_t i = 0; i < RB_CUR_BUF_BYTES / 4u; i++) {
        vram[i] = 0u;
    }
    __sync_synchronize();

    curBarOff  = off;
    curMcAddr  = mc;
    curVramMem = sub;
    curVramMap = map;
    curVram    = vram;
    curScratch = scratch;
    curReady   = true;

    LOG("hwcursor ready: bar0+0x%llx -> MC 0x%llx (%u KB, mode %u)",
        (unsigned long long)curBarOff, (unsigned long long)curMcAddr,
        RB_CUR_BUF_BYTES / 1024u, (unsigned)curMode);
    return true;
}

void RBAMDFramebuffer::curTeardown(void)
{
    if (hubpReady && hubpRegs) {
        const uint32_t ctl = hubpRegs[kCurDmuSeg2 + RB_CUR_DW_CONTROL];
        hubpRegs[kCurDmuSeg2 + RB_CUR_DW_CONTROL] = ctl & ~RB_CUR_CTL_ENABLE_MASK;
        const uint32_t cnvc = hubpRegs[kCurDmuSeg2 + RB_CUR_DW_CNVC_CTL];
        hubpRegs[kCurDmuSeg2 + RB_CUR_DW_CNVC_CTL] = cnvc & ~RB_CNVC_CUR_ENABLE_MASK;
    }
    curReady = false;
    curVram  = nullptr;
    if (curScratch) { IOFree(curScratch, RB_CUR_BUF_BYTES); curScratch = nullptr; }
    if (curVramMap) { curVramMap->release(); curVramMap = nullptr; }
    if (curVramMem) { curVramMem->release(); curVramMem = nullptr; }
}

void RBAMDFramebuffer::curProgramAttrs(bool enable)
{
    if (!curReady || !hubpReady || !hubpRegs || !curImgW || !curImgH || !curImgPitch) {
        return;
    }
    hubpRegs[kCurDmuSeg2 + RB_CUR_DW_ADDR_HI] = (uint32_t)(curMcAddr >> 32);
    hubpRegs[kCurDmuSeg2 + RB_CUR_DW_ADDR_LO] = (uint32_t)(curMcAddr & 0xffffffffu);
    hubpRegs[kCurDmuSeg2 + RB_CUR_DW_SIZE]    = rb_cur_encode_size(curImgW, curImgH);
    hubpRegs[kCurDmuSeg2 + RB_CUR_DW_SETTINGS] = RB_CUR_SETTINGS_DEFAULT;

    const uint32_t oldCtl = hubpRegs[kCurDmuSeg2 + RB_CUR_DW_CONTROL];
    const uint32_t newCtl = rb_cur_encode_control(oldCtl, curMode, curImgW,
                                                  curImgPitch, enable ? 1 : 0);
    hubpRegs[kCurDmuSeg2 + RB_CUR_DW_CONTROL] = newCtl;

    const uint32_t oldCnvc = hubpRegs[kCurDmuSeg2 + RB_CUR_DW_CNVC_CTL];
    const uint32_t newCnvc = rb_cur_encode_cnvc(oldCnvc, curMode, enable ? 1 : 0);
    hubpRegs[kCurDmuSeg2 + RB_CUR_DW_CNVC_CTL] = newCnvc;

    curCtlLive     = newCtl;
    curCnvcCtlLive = newCnvc;
    if (hdmiMirrorOn) {
        hdmiMirrorCursorAttrs(curMcAddr, rb_cur_encode_size(curImgW, curImgH),
                              RB_CUR_SETTINGS_DEFAULT, newCtl, newCnvc);
    }
}

IOReturn RBAMDFramebuffer::setCursorImage(void *cursorImage)
{
    curImgCalls++;
    if (!curArmed || !curReady || !curScratch || !curVram) {
        curImgFail++;
        return kIOReturnUnsupported;
    }

    IOHardwareCursorDescriptor desc;
    bzero(&desc, sizeof(desc));
    desc.majorVersion = kHardwareCursorDescriptorMajorVersion;
    desc.minorVersion = kHardwareCursorDescriptorMinorVersion;
    desc.height       = RB_CUR_MAX_DIM;
    desc.width        = RB_CUR_MAX_DIM;
    desc.bitDepth     = kIO32ARGBPixelFormat;   /* 32: IOFramebuffer checks bitDepth == 32 */
    desc.numColors    = 0;

    IOHardwareCursorInfo info;
    bzero(&info, sizeof(info));
    info.majorVersion       = kHardwareCursorInfoMajorVersion;
    info.minorVersion       = kHardwareCursorInfoMinorVersion;
    info.hardwareCursorData = curScratch;

    if (!convertCursorImage(cursorImage, &desc, &info)) {
        /* Expected during IOFramebuffer's testingCursor probe (returns false
         * after recording `desc` into IOFBCursorInfo). */
        curImgFail++;
        return kIOReturnUnsupported;
    }

    const uint32_t w = info.cursorWidth;
    const uint32_t h = info.cursorHeight;
    const uint32_t pitch = rb_cur_pitch_px(w);
    if (!w || !h || !pitch || h > RB_CUR_MAX_DIM) {
        curImgFail++;
        return kIOReturnUnsupported;
    }

    rb_cur_repack_argb32(reinterpret_cast<const uint32_t *>(curScratch),
                         w, h, curVram, pitch);
    __sync_synchronize();

    curImgW     = w;
    curImgH     = h;
    curImgPitch = pitch;
    curImgOk++;

    /* Update attributes without forcing visibility on prematurely; if already
     * visible and enabled (and display awake), keep it enabled. */
    curProgramAttrs(curVisible && curHwEnable && dispPowerOn);
    return kIOReturnSuccess;
}

IOReturn RBAMDFramebuffer::setCursorState(SInt32 x, SInt32 y, bool visible)
{
    curStateCalls++;
    curLastX   = x;
    curLastY   = y;
    curVisible = visible;

    if (!curArmed || !curReady || !hubpReady || !hubpRegs) {
        return kIOReturnUnsupported;
    }

    const uint32_t pixClkKhz = modeClkHz ? (modeClkHz / 1000u) : 153838u;
    struct rb_cur_pos_regs pr;
    rb_cur_compute_pos(x, y, (visible && curHwEnable && dispPowerOn) ? 1 : 0,
                       curImgW, curImgH, geoW, geoH, pixClkKhz, &pr);

    if (pr.enable &&
        hubpRegs[kCurDmuSeg2 + RB_CUR_DW_ADDR_LO] == 0u &&
        curImgW && curImgH && curImgPitch) {
        curProgramAttrs(true);
    }

    const uint32_t oldCtl = hubpRegs[kCurDmuSeg2 + RB_CUR_DW_CONTROL];
    const uint32_t newCtl = pr.enable ? (oldCtl | RB_CUR_CTL_ENABLE_MASK)
                                      : (oldCtl & ~RB_CUR_CTL_ENABLE_MASK);
    hubpRegs[kCurDmuSeg2 + RB_CUR_DW_CONTROL] = newCtl;

    hubpRegs[kCurDmuSeg2 + RB_CUR_DW_POSITION]   = pr.reg_pos;
    hubpRegs[kCurDmuSeg2 + RB_CUR_DW_HOT_SPOT]   = pr.reg_hot;
    hubpRegs[kCurDmuSeg2 + RB_CUR_DW_DST_OFFSET] = pr.reg_dst_off;

    const uint32_t oldCnvc = hubpRegs[kCurDmuSeg2 + RB_CUR_DW_CNVC_CTL];
    const uint32_t newCnvc = pr.enable ? (oldCnvc | RB_CNVC_CUR_ENABLE_MASK)
                                       : (oldCnvc & ~RB_CNVC_CUR_ENABLE_MASK);
    hubpRegs[kCurDmuSeg2 + RB_CUR_DW_CNVC_CTL] = newCnvc;

    curLastHotX    = pr.hot_x;
    curLastHotY    = pr.hot_y;
    curCtlLive     = newCtl;
    curCnvcCtlLive = newCnvc;
    curPosLive     = pr.reg_pos;
    if (hdmiMirrorOn) {
        hdmiMirrorCursorPos(newCtl, pr.reg_pos, pr.reg_hot, pr.reg_dst_off, newCnvc);
    }
    return kIOReturnSuccess;
}
