/* SPDX-License-Identifier: MIT */
/* Inspect and A/B test GC 10.3.3 & SDMA 5.2.3 registers against Linux v6.6
 * golden_settings_gc_10_3_3[] + SDMA0_GB_ADDR_CONFIG.
 *
 * Usage:
 *   sudo gctune            # read-only inspect all GC/SDMA registers vs Linux 10.3.3
 *   sudo gctune sdma       # sync SDMA0_GB_ADDR_CONFIG = GB_ADDR_CONFIG
 *   sudo gctune golden     # apply SDMA0_GB_ADDR_CONFIG + Linux golden_settings_gc_10_3_3
 *   sudo gctune restore    # restore original register values saved before tuning
 */
#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>
#include "rb_gc_golden.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static NSDictionary *readDiag(io_service_t peer)
{
    CFTypeRef d = IORegistryEntryCreateCFProperty(peer, CFSTR("RBGPUDiag"),
                                                  kCFAllocatorDefault, 0);
    if (!d) { return nil; }
    if (CFGetTypeID(d) != CFDictionaryGetTypeID()) { CFRelease(d); return nil; }
    return CFBridgingRelease(d);
}

static uint64_t getNum(NSDictionary *d, NSString *key, uint64_t dflt)
{
    NSNumber *v = d[key];
    return v ? [v unsignedLongLongValue] : dflt;
}

static int triggerAndWait(io_service_t peer, NSDictionary *req)
{
    uint64_t n0 = getNum(readDiag(peer), @"gc_inspect_n", 0);
    kern_return_t kr = IORegistryEntrySetCFProperties(
        peer, (__bridge CFDictionaryRef)req);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "IORegistryEntrySetCFProperties failed: 0x%x (run as root; check kext UUID)\n", kr);
        return -1;
    }
    uint64_t n1 = n0;
    for (int i = 0; i < 30 && n1 <= n0; i++) {
        usleep(100000);
        n1 = getNum(readDiag(peer), @"gc_inspect_n", 0);
    }
    if (n1 <= n0) {
        fprintf(stderr, "timed out waiting for gc_inspect_n to advance past %llu\n",
                (unsigned long long)n0);
        return -2;
    }
    return 0;
}

int main(int argc, char **argv)
{
    io_service_t peer = IOServiceGetMatchingService(
        kIOMainPortDefault, IOServiceMatching("RembrandtGPUPeer"));
    if (!peer) {
        fprintf(stderr, "no RembrandtGPUPeer\n");
        return 1;
    }

    NSDictionary *req = @{ @"RBGPUGcInspect": @1 };
    if (argc >= 2) {
        if (strcmp(argv[1], "sdma") == 0)         { req = @{ @"RBGPUGcTune": @1 }; }
        else if (strcmp(argv[1], "golden") == 0)  { req = @{ @"RBGPUGcTune": @2 }; }
        else if (strcmp(argv[1], "restore") == 0) { req = @{ @"RBGPUGcTune": @0 }; }
        else if (strcmp(argv[1], "inspect") != 0) {
            fprintf(stderr, "usage: sudo gctune [inspect | sdma | golden | restore]\n");
            IOObjectRelease(peer);
            return 2;
        }
    }

    if (triggerAndWait(peer, req) != 0) {
        IOObjectRelease(peer);
        return 1;
    }

    NSDictionary *d = readDiag(peer);
    const uint32_t gbac      = (uint32_t)getNum(d, @"gc_gbac", 0);
    const uint32_t gbac_rd   = (uint32_t)getNum(d, @"gc_gbac_rd", 0);
    const uint32_t sdma_gbac = (uint32_t)getNum(d, @"sdma0_gbac", 0);
    const uint32_t sdma_rd   = (uint32_t)getNum(d, @"sdma0_gbac_rd", 0);
    const uint32_t tile_ovr  = (uint32_t)getNum(d, @"gc_pa_tile_ovr", 0);
    const uint64_t mode      = getNum(d, @"gc_tune_mode", 0);
    const uint64_t cnt       = getNum(d, @"gc_inspect_n", 0);

    printf("GC 10.3.3 / SDMA 5.2.3 inspect #%llu (tune_mode=%llu)\n\n",
           (unsigned long long)cnt, (unsigned long long)mode);
    printf("  mmGB_ADDR_CONFIG               = 0x%08x  (READ=0x%08x)  [Linux 10.3.3: 0x00000242]\n",
           gbac, gbac_rd);
    printf("  mmSDMA0_GB_ADDR_CONFIG         = 0x%08x  (READ=0x%08x)  %s\n",
           sdma_gbac, sdma_rd,
           (sdma_gbac == gbac && sdma_rd == gbac) ? "MATCH (both W+R)" : "<-- MISMATCH vs GB_ADDR_CONFIG!");
    printf("  mmPA_SC_TILE_STEERING_OVERRIDE = 0x%08x                     %s\n\n",
           tile_ovr, (tile_ovr == 0) ? "OK (0)" : "<-- NON-ZERO!");

    printf("  %-15s %-10s %-10s %-10s %-10s %s\n",
           "key", "live", "mask", "want", "after_rmw", "status");
    printf("  ------------------------------------------------------------------------\n");
    int mismatches = 0;
    for (uint32_t i = 0; i < RB_GC_10_3_3_GOLDEN_COUNT; i++) {
        const struct rb_gc_golden_reg *r = &rb_gc_10_3_3_golden[i];
        NSString *k = [NSString stringWithUTF8String:r->diag_key];
        const uint32_t live = (uint32_t)getNum(d, k, 0);
        const uint32_t want = rb_gc_rmw(live, r->mask, r->value);
        const int diff = (live != want);
        if (diff) { mismatches++; }
        printf("  %-15s 0x%08x 0x%08x 0x%08x 0x%08x %s\n",
               r->diag_key, live, r->mask, r->value, want,
               diff ? "<-- MISMATCH" : "ok");
    }
    printf("\nSummary: SDMA0_GB_ADDR_CONFIG(W+R) %s | %d / %u golden_settings_gc_10_3_3 differ\n",
           (sdma_gbac == gbac && sdma_rd == gbac) ? "MATCH" : "MISMATCH",
           mismatches, RB_GC_10_3_3_GOLDEN_COUNT);

    IOObjectRelease(peer);
    return 0;
}
