/* SPDX-License-Identifier: MIT */
/* Runtime control & telemetry for DCN 3.1.2 hardware cursor in RBAMDFramebuffer.
 *
 * Usage:
 *   curset                # show live hardware cursor status & counters
 *   curset <0|1>          # disable/enable DCN CURSOR0 output live
 *   curset mode <2|3>     # switch ARGB alpha mode (2=premul, 3=unpremul)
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
    printf("DCN 3.1.2 Hardware Cursor:\n");
    printf("  armed=%lld  ready=%lld  hwEnable=%lld  refuse=%lld  mode=%lld\n",
           readNum(fb, CFSTR("RBFBCurArmed"), -1),
           readNum(fb, CFSTR("RBFBCurReady"), -1),
           readNum(fb, CFSTR("RBFBCurHwEnable"), -1),
           readNum(fb, CFSTR("RBFBCurRefuse"), -1),
           readNum(fb, CFSTR("RBFBCurMode"), -1));
    printf("  mcAddr=0x%llx  img=%lldx%lld (pitch %lld)\n",
           (unsigned long long)readNum(fb, CFSTR("RBFBCurMcAddr"), 0),
           readNum(fb, CFSTR("RBFBCurImgW"), 0),
           readNum(fb, CFSTR("RBFBCurImgH"), 0),
           readNum(fb, CFSTR("RBFBCurImgPitch"), 0));
    printf("  imgCalls=%lld (ok=%lld fail=%lld)  stateCalls=%lld\n",
           readNum(fb, CFSTR("RBFBCurImgCalls"), 0),
           readNum(fb, CFSTR("RBFBCurImgOk"), 0),
           readNum(fb, CFSTR("RBFBCurImgFail"), 0),
           readNum(fb, CFSTR("RBFBCurStateCalls"), 0));
    printf("  visible=%lld  pos=(%lld,%lld)  hot=(%lld,%lld)\n",
           readNum(fb, CFSTR("RBFBCurVisible"), 0),
           (long long)(int32_t)readNum(fb, CFSTR("RBFBCurLastX"), 0),
           (long long)(int32_t)readNum(fb, CFSTR("RBFBCurLastY"), 0),
           readNum(fb, CFSTR("RBFBCurLastHotX"), 0),
           readNum(fb, CFSTR("RBFBCurLastHotY"), 0));
    printf("  regs live: ctl=0x%llx  cnvc=0x%llx  pos=0x%llx\n",
           (unsigned long long)readNum(fb, CFSTR("RBFBCurCtlLive"), 0),
           (unsigned long long)readNum(fb, CFSTR("RBFBCurCnvcCtlLive"), 0),
           (unsigned long long)readNum(fb, CFSTR("RBFBCurPosLive"), 0));
}

int main(int argc, char **argv)
{
    io_service_t fb = IOServiceGetMatchingService(
        kIOMainPortDefault, IOServiceMatching("RBAMDFramebuffer"));
    if (!fb) {
        fprintf(stderr, "no RBAMDFramebuffer\n");
        return 1;
    }

    if (argc < 2) {
        printState(fb);
        IOObjectRelease(fb);
        return 0;
    }

    NSDictionary *d = nil;
    if (strcmp(argv[1], "mode") == 0) {
        if (argc < 3) {
            fprintf(stderr, "usage: curset mode <2|3>\n");
            IOObjectRelease(fb);
            return 2;
        }
        long m = atol(argv[2]);
        if (m != 2 && m != 3) {
            fprintf(stderr, "mode must be 2 (premul) or 3 (unpremul)\n");
            IOObjectRelease(fb);
            return 2;
        }
        d = @{ @"RBFBCurMode": @(m) };
    } else {
        long en = atol(argv[1]);
        if (en != 0 && en != 1) {
            fprintf(stderr, "usage: curset <0|1> | curset mode <2|3>\n");
            IOObjectRelease(fb);
            return 2;
        }
        d = @{ @"RBFBCurEnable": @(en) };
    }

    kern_return_t kr = IORegistryEntrySetCFProperties(
        fb, (__bridge CFDictionaryRef)d);
    printf("set %s -> 0x%x\n", [[d description] UTF8String], kr);
    if (kr == KERN_SUCCESS) {
        sleep(1);
        printState(fb);
    }

    IOObjectRelease(fb);
    return kr == KERN_SUCCESS ? 0 : 1;
}
