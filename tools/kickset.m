/* SPDX-License-Identifier: MIT */
/* Runtime control & telemetry for the submit-driven coalescing fast retire kick.
 *
 * Usage:
 *   kickset                 # read current state & counters
 *   kickset <0|50..5000>    # set kick delay in us (0 disables)
 *   kickset burst <1..8>    # set follow-up kick burst count per submit
 *
 * Needs root to write properties (reading works unprivileged).
 */
#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static long diagNum(io_service_t peer, NSString *key, long dflt)
{
    CFTypeRef d = IORegistryEntryCreateCFProperty(peer, CFSTR("RBGPUDiag"),
                                                  kCFAllocatorDefault, 0);
    long out = dflt;
    if (d && CFGetTypeID(d) == CFDictionaryGetTypeID()) {
        NSNumber *v = ((__bridge NSDictionary *)d)[key];
        if (v) { out = [v longValue]; }
    }
    if (d) { CFRelease(d); }
    return out;
}

static void printState(io_service_t peer)
{
    const long kus   = diagNum(peer, @"kick_us", -1);
    const long burst = diagNum(peer, @"kick_burst", -1);
    const long arms  = diagNum(peer, @"kick_arms", -1);
    const long fires = diagNum(peer, @"kick_fires", -1);
    const long sets  = diagNum(peer, @"kick_sets", -1);
    const long src   = diagNum(peer, @"vblret_src", -1);
    const long sub   = diagNum(peer, @"vblret_sub", -1);

    printf("kick_us=%ld (%s)  burst=%ld  arms=%ld  fires=%ld  sets=%ld  (vblret_src=%ld sub=%ld)\n",
           kus, kus > 0 ? "ARMED" : (kus == 0 ? "OFF" : "ABSENT"),
           burst, arms, fires, sets, src, sub);
}

int main(int argc, char **argv)
{
    io_service_t peer = IOServiceGetMatchingService(
        kIOMainPortDefault, IOServiceMatching("RembrandtGPUPeer"));
    if (!peer) {
        fprintf(stderr, "no RembrandtGPUPeer - is the accelerator armed?\n");
        return 1;
    }

    const long liveKus = diagNum(peer, @"kick_us", -1);
    const long sets0   = diagNum(peer, @"kick_sets", -1);
    printState(peer);

    if (liveKus < 0) {
        fprintf(stderr, "kick_us is absent from RBGPUDiag - check loaded RembrandtGPU.kext UUID.\n");
        IOObjectRelease(peer);
        return 1;
    }
    if (argc < 2) {
        printf("\nusage:\n"
               "  kickset <0|50..5000>   set delay in microseconds (0 = off, default 200)\n"
               "  kickset burst <1..8>   set follow-up burst count (default 2)\n");
        IOObjectRelease(peer);
        return 0;
    }

    NSDictionary *prop = nil;
    NSString *verifyKey = nil;
    long want = 0;

    if (strcmp(argv[1], "burst") == 0) {
        if (argc < 3) {
            fprintf(stderr, "kickset burst takes 1..8\n");
            IOObjectRelease(peer);
            return 2;
        }
        want = atol(argv[2]);
        if (want < 1 || want > 8) {
            fprintf(stderr, "kickset burst takes 1..8\n");
            IOObjectRelease(peer);
            return 2;
        }
        prop = @{ @"RBGPUKickBurst": @(want) };
        verifyKey = @"kick_burst";
    } else {
        want = atol(argv[1]);
        if (want != 0 && (want < 50 || want > 5000)) {
            fprintf(stderr, "kickset takes 0 (off) or 50..5000 us\n");
            IOObjectRelease(peer);
            return 2;
        }
        prop = @{ @"RBGPUKickUs": @(want) };
        verifyKey = @"kick_us";
    }

    kern_return_t kr = IORegistryEntrySetCFProperties(
        peer, (__bridge CFDictionaryRef)prop);
    printf("set %s(%ld) -> 0x%x\n",
           [verifyKey isEqualToString:@"kick_burst"] ? "RBGPUKickBurst" : "RBGPUKickUs",
           want, kr);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "write failed (0x%x) - run as root and verify kext UUID.\n", kr);
        IOObjectRelease(peer);
        return 1;
    }

    long nset = sets0;
    for (int i = 0; i < 30 && nset <= sets0; i++) {
        usleep(100000);
        nset = diagNum(peer, @"kick_sets", -1);
    }
    const long now = diagNum(peer, verifyKey, -1);
    if (nset <= sets0) {
        fprintf(stderr, "kick_sets did not advance past %ld in 3 s.\n", sets0);
        IOObjectRelease(peer);
        return 3;
    }
    printState(peer);
    if (now != want) {
        fprintf(stderr, "MISMATCH: wanted %ld, got %ld.\n", want, now);
        IOObjectRelease(peer);
        return 3;
    }

    IOObjectRelease(peer);
    return 0;
}
