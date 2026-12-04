/* SPDX-License-Identifier: MIT */
/* Runtime control for OTG0 hardware VBlank phase-locking in RBAMDFramebuffer.
 *
 * Usage:
 *   vbllockset                 # print live lock state, phase, error, hits
 *   vbllockset <0|1>           # disable/enable OTG0 phase-lock (zeroes ft window)
 *   vbllockset phase <0..999>  # shift phase offset in per-mille of frame
 */
#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static long long readNum(io_service_t fb, CFStringRef key, long long dflt)
{
    CFTypeRef v = IORegistryEntryCreateCFProperty(fb, key, kCFAllocatorDefault, 0);
    long long out = dflt;
    if (v) {
        if (CFGetTypeID(v) == CFNumberGetTypeID()) {
            CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &out);
        } else if (CFGetTypeID(v) == CFBooleanGetTypeID()) {
            out = CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0;
        }
        CFRelease(v);
    }
    return out;
}

static void printState(io_service_t fb)
{
    long long armed  = readNum(fb, CFSTR("RBFBVblLockArmed"), -1);
    long long pm     = readNum(fb, CFSTR("RBFBVblLockPhasePm"), -1);
    long long target = readNum(fb, CFSTR("RBFBVblLockTarget"), -1);
    long long hits   = readNum(fb, CFSTR("RBFBVblLockHits"), -1);
    long long misses = readNum(fb, CFSTR("RBFBVblLockMisses"), -1);
    long long vpos   = readNum(fb, CFSTR("RBFBVblLockVPos"), -1);
    long long err    = readNum(fb, CFSTR("RBFBVblLockErr"), 0);
    long long remns  = readNum(fb, CFSTR("RBFBVblLockRemNs"), -1);
    long long vblmhz = readNum(fb, CFSTR("RBFBVBLModeMhz"), -1);
    long long ftrate = readNum(fb, CFSTR("RBFBFtRateMhz"), -1);
    printf("OTG0 VBL phase-lock: %s  phase_pm=%lld  target_line=%lld\n",
           armed == 1 ? "ON" : armed == 0 ? "OFF" : "absent", pm, target);
    printf("  hits=%lld  misses=%lld  last_vpos=%lld  last_err=%lld lines  last_rem=%.3f ms\n",
           hits, misses, vpos, (long long)(int32_t)err,
           remns >= 0 ? (double)remns / 1e6 : -1.0);
    printf("  VBLModeMhz=%lld (%.2f Hz)  FtRateMhz=%lld (%.2f FPS)\n",
           vblmhz, vblmhz > 0 ? (double)vblmhz / 1000.0 : 0.0,
           ftrate, ftrate > 0 ? (double)ftrate / 1000.0 : 0.0);
}

int main(int argc, char **argv)
{
    io_service_t fb = IOServiceGetMatchingService(
        kIOMainPortDefault, IOServiceMatching("RBAMDFramebuffer"));
    if (!fb) {
        fprintf(stderr, "no RBAMDFramebuffer - is the framebuffer armed?\n");
        return 1;
    }

    if (argc < 2) {
        printState(fb);
        IOObjectRelease(fb);
        return 0;
    }

    NSDictionary *d = nil;
    if (strcmp(argv[1], "phase") == 0) {
        if (argc < 3) {
            fprintf(stderr, "usage: vbllockset phase <0..999>\n");
            IOObjectRelease(fb);
            return 2;
        }
        long pm = atol(argv[2]);
        if (pm < 0 || pm > 999) {
            fprintf(stderr, "phase must be 0..999\n");
            IOObjectRelease(fb);
            return 2;
        }
        d = @{ @"RBFBVblPhasePm": @(pm) };
    } else {
        long want = atol(argv[1]);
        if (want != 0 && want != 1) {
            fprintf(stderr, "usage: vbllockset <0|1> | vbllockset phase <0..999>\n");
            IOObjectRelease(fb);
            return 2;
        }
        d = @{ @"RBFBVblLock": @(want) };
    }

    kern_return_t kr = IORegistryEntrySetCFProperties(
        fb, (__bridge CFDictionaryRef)d);
    printf("set %s -> 0x%x%s\n", [[d description] UTF8String], kr,
           kr == KERN_SUCCESS ? " (OK)" : " (FAILED)");
    if (kr == KERN_SUCCESS) {
        sleep(1);
        printState(fb);
    }

    IOObjectRelease(fb);
    return kr == KERN_SUCCESS ? 0 : 1;
}
