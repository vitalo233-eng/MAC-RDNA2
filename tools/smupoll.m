/* SPDX-License-Identifier: MIT */
/* On-demand live SMU 13 telemetry reader & optional performance/frequency setter.
 *
 * Usage:
 *   sudo smupoll                     # single live SMU 13 metrics snapshot
 *   sudo smupoll --watch [ms]        # continuous monitor (default 1000 ms)
 *   sudo smupoll perf auto|high|low  # set SMU 13 performance level & poll
 *   sudo smupoll gfx <min> <max>     # set manual GFXCLK range in MHz & poll
 *   sudo smupoll gfx reset           # reset GFXCLK range to board defaults
 *   sudo smupoll ec [quiet|balanced|performance]  # Lenovo VPC0/DYTC thermal mode
 *   sudo smupoll ec conservation|rapid on|off     # Lenovo VPC0/SBMC battery mode
 *   sudo smupoll pm [off|mgcg|3d|gfxoff-on|gfxoff-off] # GC 10.3.3 idle PM control
 *   sudo smupoll vcn                                   # VCN 3.1.1 live ring & MMHUB24 inspect
 *   smupoll acpi                                       # ACPI S3 vs S0ix sleep capability
 *   smupoll ext                                        # External HDMI/DP HPD + EDID probe
 *   sudo smupoll hdmi [status|off|test|mirror|4k30|4k60|mirror4k] # Pipe 1 HDMI output
 *   smupoll board                                      # Multi-board ATOMBIOS & VRAM/DRR report
 */
#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static NSDictionary *readDiag(io_service_t peer)
{
    CFTypeRef d = IORegistryEntryCreateCFProperty(peer, CFSTR("RBGPUDiag"),
                                                  kCFAllocatorDefault, 0);
    if (!d) { return nil; }
    if (CFGetTypeID(d) != CFDictionaryGetTypeID()) {
        CFRelease(d);
        return nil;
    }
    return CFBridgingRelease(d);
}

static long getNum(NSDictionary *d, NSString *key, long dflt)
{
    NSNumber *v = d[key];
    return v ? [v longValue] : dflt;
}

static const char *gfxoffName(long s)
{
    switch (s) {
    case 0: return "IN_GFXOFF";
    case 1: return "LEAVING";
    case 2: return "ACTIVE";
    case 3: return "ENTERING";
    default: return "UNKNOWN";
    }
}

static const char *perfName(long p)
{
    switch (p) {
    case 0: return "auto";
    case 1: return "high";
    case 2: return "low";
    case 3: return "manual";
    default: return "unknown";
    }
}

static const char *ecProfName(long p)
{
    switch (p) {
    case 1: return "quiet";
    case 2: return "balanced";
    case 3: return "performance";
    default: return "unknown";
    }
}

static const char *ecFuncName(long f)
{
    switch (f) {
    case 0:  return "STD";
    case 1:  return "CQL";
    case 11: return "MMC";
    default: return "OTHER";
    }
}

static int triggerAndWait(io_service_t peer, NSDictionary *req, long *pollsOut)
{
    NSDictionary *before = readDiag(peer);
    const long p0 = getNum(before, @"smu_live_polls", 0);

    kern_return_t kr = IORegistryEntrySetCFProperties(
        peer, (__bridge CFDictionaryRef)req);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "IORegistryEntrySetCFProperties failed: 0x%x (run with sudo; check kext UUID)\n", kr);
        return -1;
    }

    long p1 = p0;
    for (int i = 0; i < 30 && p1 <= p0; i++) {
        usleep(100000);
        NSDictionary *cur = readDiag(peer);
        p1 = getNum(cur, @"smu_live_polls", 0);
    }
    if (pollsOut) { *pollsOut = p1; }
    if (p1 <= p0) {
        fprintf(stderr, "timed out waiting for smu_live_polls to advance past %ld\n", p0);
        return -2;
    }
    return 0;
}

static void printSnapshot(NSDictionary *d, int compact)
{
    const long err      = getNum(d, @"smu_live_err", -1);
    const long polls    = getNum(d, @"smu_live_polls", -1);
    const long gfxAvg   = getNum(d, @"smu_gfxclk_mhz", -1);
    const long gfxNow   = getNum(d, @"smu_gfxclk_now", -1);
    const long infraMax = getNum(d, @"smu_infra_gfx_max", -1);
    const long hwMin    = getNum(d, @"smu_gfx_hw_min", -1);
    const long hwMax    = getNum(d, @"smu_gfx_hw_max", -1);
    const long hardMin  = getNum(d, @"smu_gfx_hard_min", 0);
    const long softMax  = getNum(d, @"smu_gfx_soft_max", 0);
    const long fclkNow  = getNum(d, @"smu_fclk_now", -1);
    const long soc      = getNum(d, @"smu_socclk_mhz", -1);
    const long mem      = getNum(d, @"smu_memclk_mhz", -1);
    const long vclk     = getNum(d, @"smu_vclk_mhz", -1);
    const long dclk     = getNum(d, @"smu_dclk_mhz", -1);
    const long gact     = getNum(d, @"smu_gfx_act_cpct", -1);
    const long uact     = getNum(d, @"smu_uvd_act_cpct", -1);
    const long gtemp    = getNum(d, @"smu_gfx_temp_cc", -1);
    const long stemp    = getNum(d, @"smu_soc_temp_cc", -1);
    const long vgfx     = getNum(d, @"smu_vddgfx_mv", -1);
    const long vsoc     = getNum(d, @"smu_vddsoc_mv", -1);
    const long pwr      = getNum(d, @"smu_pwr_mw", -1);
    const long apu      = getNum(d, @"smu_apu_pwr_mw", -1);
    const long stapm    = getNum(d, @"smu_stapm_w", -1);
    const long stapmOpn = getNum(d, @"smu_stapm_opn_w", -1);
    const long throt    = getNum(d, @"smu_throttler", -1);
    const long gfxoff   = getNum(d, @"smu_gfxoff_live", -1);
    const long perf     = getNum(d, @"smu_perf_level", -1);
    const long perfErr  = getNum(d, @"smu_perf_err", 0);
    const long featLo   = getNum(d, @"smu_features_lo", 0);
    const long featHi   = getNum(d, @"smu_features_hi", 0);

    if (compact) {
        printf("#%ld err=%ld GFX=%ld/%ld(max %ld)MHz FCLK=%ld MEM=%ld SOC=%ld | "
               "busy=%.1f%% VCN=%.1f%% | T=%.1f/%.1fC | P=%.2fW(APU %.2fW STAPM %ldW) | "
               "throt=0x%lx %s perf=%s\n",
               polls, err, gfxNow, gfxAvg, infraMax, fclkNow, mem, soc,
               gact >= 0 ? gact / 100.0 : -1.0,
               uact >= 0 ? uact / 100.0 : -1.0,
               gtemp >= 0 ? gtemp / 100.0 : -1.0,
               stemp >= 0 ? stemp / 100.0 : -1.0,
               pwr >= 0 ? pwr / 1000.0 : -1.0,
               apu >= 0 ? apu / 1000.0 : -1.0,
               stapm, throt >= 0 ? throt : 0L,
               gfxoffName(gfxoff), perfName(perf));
        fflush(stdout);
        return;
    }

    printf("SMU 13 live poll #%ld  (err=%ld, perf=%s, perf_err=%ld, gfxoff=%ld [%s])\n",
           polls, err, perfName(perf), perfErr, gfxoff, gfxoffName(gfxoff));
    printf("  Clocks:   GFX=%ld MHz (now %ld MHz, infra_max %ld MHz, hw %ld..%ld, limit %ld..%ld)  FCLK=%ld MHz  MEM=%ld MHz\n",
           gfxAvg, gfxNow, infraMax, hwMin, hwMax, hardMin, softMax, fclkNow, mem);
    printf("            SOC=%ld MHz  VCLK=%ld MHz  DCLK=%ld MHz\n",
           soc, vclk, dclk);
    printf("  Activity: GFX=%.2f%%   VCN/UVD=%.2f%%\n",
           gact >= 0 ? gact / 100.0 : -1.0,
           uact >= 0 ? uact / 100.0 : -1.0);
    printf("  Thermal:  GFX=%.2f C   SOC=%.2f C   VDDGFX=%ld mV   VDDSOC=%ld mV\n",
           gtemp >= 0 ? gtemp / 100.0 : -1.0,
           stemp >= 0 ? stemp / 100.0 : -1.0,
           vgfx, vsoc);
    printf("  Power:    Socket=%.2f W   APU=%.2f W   STAPM=%ld W (OPN %ld W)   throttler=0x%lx\n",
           pwr >= 0 ? pwr / 1000.0 : -1.0,
           apu >= 0 ? apu / 1000.0 : -1.0,
           stapm, stapmOpn, throt >= 0 ? throt : 0L);
    printf("  Features: 0x%08lx%08lx\n",
           (unsigned long)(featHi & 0xFFFFFFFFL),
           (unsigned long)(featLo & 0xFFFFFFFFL));
}

int main(int argc, char **argv)
{
    io_service_t peer = IOServiceGetMatchingService(
        kIOMainPortDefault, IOServiceMatching("RembrandtGPUPeer"));
    if (!peer) {
        fprintf(stderr, "no RembrandtGPUPeer - is the accelerator armed?\n");
        return 1;
    }

    if (argc >= 2 && strcmp(argv[1], "gfx") == 0) {
        uint32_t packed = 0;
        if (argc == 3 && strcmp(argv[2], "reset") == 0) {
            packed = 0;
        } else if (argc == 4) {
            long mn = atol(argv[2]);
            long mx = atol(argv[3]);
            if (mn <= 0 || mx <= 0 || mn > mx || mx > 65535) {
                fprintf(stderr, "invalid GFXCLK range %ld..%ld MHz\n", mn, mx);
                IOObjectRelease(peer);
                return 2;
            }
            packed = ((uint32_t)mn << 16) | (uint32_t)mx;
        } else {
            fprintf(stderr, "usage: sudo smupoll gfx <min_mhz> <max_mhz> | reset\n");
            IOObjectRelease(peer);
            return 2;
        }
        if (triggerAndWait(peer, @{ @"RBGPUSmuGfxRange": @(packed) }, NULL) != 0) {
            IOObjectRelease(peer);
            return 1;
        }
        printSnapshot(readDiag(peer), 0);
        IOObjectRelease(peer);
        return 0;
    }

    if (argc >= 2 && strcmp(argv[1], "perf") == 0) {
        if (argc < 3) {
            fprintf(stderr, "usage: sudo smupoll perf auto|high|low\n");
            IOObjectRelease(peer);
            return 2;
        }
        long code = -1;
        if (strcmp(argv[2], "auto") == 0)      { code = 0; }
        else if (strcmp(argv[2], "high") == 0) { code = 1; }
        else if (strcmp(argv[2], "low") == 0)  { code = 2; }
        else {
            fprintf(stderr, "unknown perf level '%s' (expected auto|high|low)\n", argv[2]);
            IOObjectRelease(peer);
            return 2;
        }
        if (triggerAndWait(peer, @{ @"RBGPUSmuPerf": @(code) }, NULL) != 0) {
            IOObjectRelease(peer);
            return 1;
        }
        printSnapshot(readDiag(peer), 0);
        IOObjectRelease(peer);
        return 0;
    }

    if (argc >= 2 && strcmp(argv[1], "power") == 0) {
        if (argc == 2 || (argc == 3 && strcmp(argv[2], "peek") == 0)) {
            int isPeek = (argc == 3 && strcmp(argv[2], "peek") == 0);
            kern_return_t kr = IORegistryEntrySetCFProperties(
                peer, (__bridge CFDictionaryRef)@{ @"RBGPUSmuPowerProbe": @(isPeek ? 2 : 1) });
            if (kr != KERN_SUCCESS) { fprintf(stderr, "RBGPUSmuPowerProbe failed: 0x%x\n", kr); IOObjectRelease(peer); return 1; }
            usleep(200000);
            NSDictionary *d = readDiag(peer);
            if (isPeek) {
                printf("APU Power Peek (read-only): nb_found=%ld\n", getNum(d, @"pwr_nb_found", -1));
                printf("  BAR5 resp: PMF=0x%08lx  MP1=0x%08lx  PSMU=0x%08lx\n",
                       getNum(d, @"pwr_raw_pmf", 0), getNum(d, @"pwr_raw_mp1", 0), getNum(d, @"pwr_raw_psmu", 0));
                printf("  SMN  resp: PMF=0x%08lx  MP1=0x%08lx  PSMU=0x%08lx\n",
                       getNum(d, @"pwr_smn_pmf", 0), getNum(d, @"pwr_smn_mp1", 0), getNum(d, @"pwr_smn_psmu", 0));
                IOObjectRelease(peer);
                return 0;
            }
            long tr = getNum(d, @"pwr_transport", 0);
            const char *trName = (tr == 1) ? "BAR5" : (tr == 2) ? "NB_SMN" : "none";
            printf("APU Power Probe: rc=%ld transport=%s(%ld) avail_mask=0x%lx (PMF=%d MP1=%d PSMU=%d)\n",
                   getNum(d, @"pwr_probe_rc", -1), trName, tr, getNum(d, @"pwr_probe_mask", 0),
                   (int)(getNum(d, @"pwr_probe_mask", 0) & 1),
                   (int)((getNum(d, @"pwr_probe_mask", 0) >> 1) & 1),
                   (int)((getNum(d, @"pwr_probe_mask", 0) >> 2) & 1));
            printf("  raw resp:  PMF=0x%08lx  MP1=0x%08lx  PSMU=0x%08lx  last=0x%lx\n",
                   getNum(d, @"pwr_raw_pmf", 0), getNum(d, @"pwr_raw_mp1", 0),
                   getNum(d, @"pwr_raw_psmu", 0), getNum(d, @"pwr_probe_resp", 0));
            printf("  PMF live:  SPL=%ld mW  SPPT=%ld mW  FPPT=%ld mW\n",
                   getNum(d, @"pwr_spl_mw", 0), getNum(d, @"pwr_sppt_mw", 0), getNum(d, @"pwr_fppt_mw", 0));
            printf("  SMU STAPM: %ld W / OPN %ld W  throttler=0x%lx\n",
                   getNum(d, @"smu_stapm_w", -1), getNum(d, @"smu_stapm_opn_w", -1), getNum(d, @"smu_throttler", 0));
            IOObjectRelease(peer);
            return 0;
        }
        uint64_t spl_w  = (uint64_t)strtoul(argv[2], NULL, 10);
        uint64_t sppt_w = (argc >= 4) ? (uint64_t)strtoul(argv[3], NULL, 10) : 0;
        uint64_t fppt_w = (argc >= 5) ? (uint64_t)strtoul(argv[4], NULL, 10) : 0;
        uint64_t tctl_c = (argc >= 6) ? (uint64_t)strtoul(argv[5], NULL, 10) : 0;
        uint64_t packed = (spl_w & 0xFFFFu) | ((sppt_w & 0xFFFFu) << 16) |
                          ((fppt_w & 0xFFFFu) << 32) | ((tctl_c & 0xFFu) << 48);
        kern_return_t kr = IORegistryEntrySetCFProperties(
            peer, (__bridge CFDictionaryRef)@{ @"RBGPUSmuPowerLimits": @(packed), @"RBGPUSmuPoll": @1 });
        if (kr != KERN_SUCCESS) { fprintf(stderr, "RBGPUSmuPowerLimits failed: 0x%x\n", kr); IOObjectRelease(peer); return 1; }
        usleep(250000);
        NSDictionary *d = readDiag(peer);
        long tr = getNum(d, @"pwr_transport", 0);
        const char *trName = (tr == 1) ? "BAR5" : (tr == 2) ? "NB_SMN" : "none";
        printf("APU Power Set: rc=%ld transport=%s(%ld) applied_mask=0x%lx (PMF=%d MP1=%d PSMU=%d)\n",
               getNum(d, @"pwr_set_rc", -1), trName, tr, getNum(d, @"pwr_applied_mask", 0),
               (int)(getNum(d, @"pwr_applied_mask", 0) & 1),
               (int)((getNum(d, @"pwr_applied_mask", 0) >> 1) & 1),
               (int)((getNum(d, @"pwr_applied_mask", 0) >> 2) & 1));
        printf("  effective: SPL=%ld mW  SPPT=%ld mW  FPPT=%ld mW  Tctl=%ld C\n",
               getNum(d, @"pwr_eff_spl_mw", 0), getNum(d, @"pwr_eff_sppt_mw", 0),
               getNum(d, @"pwr_eff_fppt_mw", 0), getNum(d, @"pwr_eff_tctl_c", 0));
        printf("  responses: PMF=0x%lx  MP1=0x%lx  PSMU=0x%lx\n",
               getNum(d, @"pwr_pmf_resp", 0), getNum(d, @"pwr_mp1_resp", 0), getNum(d, @"pwr_psmu_resp", 0));
        printf("  SMU live:  STAPM=%ld W / OPN %ld W  PMF_SPL=%ld mW  infra_max=%ld MHz  throt=0x%lx\n",
               getNum(d, @"smu_stapm_w", -1), getNum(d, @"smu_stapm_opn_w", -1),
               getNum(d, @"pwr_spl_mw", 0), getNum(d, @"smu_infra_gfx_max", -1), getNum(d, @"smu_throttler", 0));
        IOObjectRelease(peer);
        return 0;
    }

    if (argc >= 2 && strcmp(argv[1], "glcave") == 0) {
        if (argc < 3) {
            NSDictionary *d = readDiag(peer);
            printf("glc_on=%ld (1=NOX cave, 4=native 64KB_R_X)\n", getNum(d, @"glc_on", -1));
            IOObjectRelease(peer);
            return 0;
        }
        uint32_t want = (uint32_t)atoi(argv[2]);
        kern_return_t kr = IORegistryEntrySetCFProperties(peer, (__bridge CFDictionaryRef)@{ @"RBGPUGlCave": @(want) });
        if (kr != KERN_SUCCESS) { fprintf(stderr, "RBGPUGlCave failed: 0x%x\n", kr); IOObjectRelease(peer); return 1; }
        usleep(150000);
        NSDictionary *d = readDiag(peer);
        printf("RBGPUGlCave -> glc_on=%ld (1=NOX cave, 4=native 64KB_R_X)\n", getNum(d, @"glc_on", -1));
        IOObjectRelease(peer);
        return 0;
    }

    if (argc >= 2 && strcmp(argv[1], "ec") == 0) {
        if (argc == 2) {
            NSDictionary *before = readDiag(peer);
            long n0 = getNum(before, @"ec_probe_n", 0);
            kern_return_t kr = IORegistryEntrySetCFProperties(
                peer, (__bridge CFDictionaryRef)@{ @"RBGPUThermalProbe": @1, @"RBGPUSmuPoll": @1 });
            if (kr != KERN_SUCCESS) {
                fprintf(stderr, "RBGPUThermalProbe failed: 0x%x\n", kr);
                IOObjectRelease(peer);
                return 1;
            }
            NSDictionary *d = nil;
            for (int i = 0; i < 25; i++) {
                usleep(50000);
                d = readDiag(peer);
                if (getNum(d, @"ec_probe_n", 0) > n0) { break; }
            }
            long pres  = getNum(d, @"ec_present", 0);
            long mask  = getNum(d, @"ec_methods_mask", 0);
            long dok   = getNum(d, @"ec_dytc_ok", 0);
            long rev   = getNum(d, @"ec_dytc_rev", 0);
            long srev  = getNum(d, @"ec_dytc_subrev", 0);
            long func  = getNum(d, @"ec_dytc_func", 0);
            long mode  = getNum(d, @"ec_dytc_mode", 0);
            long prof  = getNum(d, @"ec_profile", 0);
            printf("Lenovo EC Probe #%ld: present=%ld methods=0x%lx (DYTC=%d GPMO=%d SPMO=%d GBMD=%d SBMC=%d)\n",
                   getNum(d, @"ec_probe_n", 0), pres, mask,
                   (int)(mask & 1), (int)((mask >> 1) & 1), (int)((mask >> 2) & 1),
                   (int)((mask >> 3) & 1), (int)((mask >> 4) & 1));
            printf("  DYTC:    ok=%ld rev=%ld.%ld qraw=0x%08lx graw=0x%08lx\n",
                   dok, rev, srev, getNum(d, @"ec_dytc_qraw", 0), getNum(d, @"ec_dytc_graw", 0));
            printf("  Profile: %s (%ld)  func=%s(%ld)  mode=0x%lx\n",
                   ecProfName(prof), prof, ecFuncName(func), func, mode);
            if ((mask & (1 << 3)) != 0) {
                printf("  Battery: GBMD=0x%08lx conservation=%ld rapid_charge=%ld\n",
                       getNum(d, @"ec_gbmd_raw", 0),
                       getNum(d, @"ec_conservation", 0),
                       getNum(d, @"ec_rapid_charge", 0));
            }
            if ((mask & (1 << 1)) != 0 && !dok) {
                printf("  GPMO:    0x%08lx\n", getNum(d, @"ec_gpmo_raw", 0));
            }
            printf("  SMU:     STAPM=%ld W (OPN %ld W)  APU=%.2f W  infra_max=%ld MHz\n",
                   getNum(d, @"smu_stapm_w", -1), getNum(d, @"smu_stapm_opn_w", -1),
                   getNum(d, @"smu_apu_pwr_mw", 0) / 1000.0,
                   getNum(d, @"smu_infra_gfx_max", -1));
            IOObjectRelease(peer);
            return 0;
        }
        if (argc >= 3 && (strcmp(argv[2], "conservation") == 0 || strcmp(argv[2], "rapid") == 0)) {
            if (argc < 4) {
                fprintf(stderr, "usage: sudo smupoll ec %s on|off\n", argv[2]);
                IOObjectRelease(peer);
                return 2;
            }
            int isCons = (strcmp(argv[2], "conservation") == 0);
            long en = -1;
            if (strcmp(argv[3], "on") == 0 || strcmp(argv[3], "1") == 0)       { en = 1; }
            else if (strcmp(argv[3], "off") == 0 || strcmp(argv[3], "0") == 0) { en = 0; }
            if (en < 0) {
                fprintf(stderr, "usage: sudo smupoll ec %s on|off\n", argv[2]);
                IOObjectRelease(peer);
                return 2;
            }
            NSDictionary *before = readDiag(peer);
            long b0 = getNum(before, @"ec_batt_set_n", 0);
            NSString *prop = isCons ? @"RBGPUConservation" : @"RBGPURapidCharge";
            kern_return_t kr = IORegistryEntrySetCFProperties(
                peer, (__bridge CFDictionaryRef)@{ prop: @(en) });
            if (kr != KERN_SUCCESS) {
                fprintf(stderr, "%s failed: 0x%x\n", prop.UTF8String, kr);
                IOObjectRelease(peer);
                return 1;
            }
            NSDictionary *d = nil;
            for (int i = 0; i < 25; i++) {
                usleep(50000);
                d = readDiag(peer);
                if (getNum(d, @"ec_batt_set_n", 0) > b0) { break; }
            }
            printf("Lenovo EC Battery #%ld: rc=%ld GBMD=0x%08lx conservation=%ld rapid_charge=%ld (rapid_sup=%ld)\n",
                   getNum(d, @"ec_batt_set_n", 0), getNum(d, @"ec_batt_set_rc", -1),
                   getNum(d, @"ec_gbmd_raw", 0), getNum(d, @"ec_conservation", 0),
                   getNum(d, @"ec_rapid_charge", 0), getNum(d, @"ec_rapid_sup", 0));
            IOObjectRelease(peer);
            return 0;
        }
        long want = -1;
        if (strcmp(argv[2], "quiet") == 0 || strcmp(argv[2], "low") == 0 || strcmp(argv[2], "1") == 0) {
            want = 1;
        } else if (strcmp(argv[2], "balanced") == 0 || strcmp(argv[2], "auto") == 0 || strcmp(argv[2], "2") == 0) {
            want = 2;
        } else if (strcmp(argv[2], "performance") == 0 || strcmp(argv[2], "perf") == 0 ||
                   strcmp(argv[2], "high") == 0 || strcmp(argv[2], "3") == 0) {
            want = 3;
        } else {
            fprintf(stderr, "usage: sudo smupoll ec [quiet|balanced|performance]\n");
            IOObjectRelease(peer);
            return 2;
        }
        NSDictionary *before = readDiag(peer);
        long s0 = getNum(before, @"ec_set_n", 0);
        kern_return_t kr = IORegistryEntrySetCFProperties(
            peer, (__bridge CFDictionaryRef)@{ @"RBGPUThermalProfile": @(want) });
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "RBGPUThermalProfile failed: 0x%x\n", kr);
            IOObjectRelease(peer);
            return 1;
        }
        NSDictionary *d = nil;
        for (int i = 0; i < 40; i++) {
            usleep(50000);
            d = readDiag(peer);
            if (getNum(d, @"ec_set_n", 0) > s0) { break; }
        }
        long prof = getNum(d, @"ec_profile", 0);
        long func = getNum(d, @"ec_dytc_func", 0);
        long mode = getNum(d, @"ec_dytc_mode", 0);
        printf("Lenovo EC Set #%ld: rc=%ld want=%s(%ld) -> got=%s(%ld) [func=%s(%ld) mode=0x%lx graw=0x%08lx]\n",
               getNum(d, @"ec_set_n", 0), getNum(d, @"ec_set_rc", -1),
               ecProfName(want), want, ecProfName(prof), prof,
               ecFuncName(func), func, mode, getNum(d, @"ec_dytc_graw", 0));
        printf("  SMU live: STAPM=%ld W (OPN %ld W)  APU=%.2f W  Socket=%.2f W  infra_max=%ld MHz  throt=0x%lx\n",
               getNum(d, @"smu_stapm_w", -1), getNum(d, @"smu_stapm_opn_w", -1),
               getNum(d, @"smu_apu_pwr_mw", 0) / 1000.0,
               getNum(d, @"smu_pwr_mw", 0) / 1000.0,
               getNum(d, @"smu_infra_gfx_max", -1),
               getNum(d, @"smu_throttler", 0));
        IOObjectRelease(peer);
        return 0;
    }

    if (argc >= 2 && strcmp(argv[1], "pm") == 0) {
        if (argc >= 3) {
            long op = -1;
            if (strcmp(argv[2], "off") == 0 || strcmp(argv[2], "0") == 0)              { op = 0; }
            else if (strcmp(argv[2], "mgcg") == 0 || strcmp(argv[2], "1") == 0)        { op = 1; }
            else if (strcmp(argv[2], "3d") == 0 || strcmp(argv[2], "2") == 0)          { op = 2; }
            else if (strcmp(argv[2], "gfxoff-off") == 0 || strcmp(argv[2], "10") == 0) { op = 10; }
            else if (strcmp(argv[2], "gfxoff-on") == 0 || strcmp(argv[2], "11") == 0)  { op = 11; }
            if (op < 0) {
                fprintf(stderr, "usage: sudo smupoll pm [off|mgcg|3d|gfxoff-on|gfxoff-off]\n");
                IOObjectRelease(peer);
                return 2;
            }
            NSDictionary *before = readDiag(peer);
            long p0 = getNum(before, @"pm_set_n", 0);
            kern_return_t kr = IORegistryEntrySetCFProperties(
                peer, (__bridge CFDictionaryRef)@{ @"RBGPUIdlePm": @(op) });
            if (kr != KERN_SUCCESS) {
                fprintf(stderr, "RBGPUIdlePm(%ld) failed: 0x%x\n", op, kr);
                IOObjectRelease(peer);
                return 1;
            }
            NSDictionary *d = nil;
            for (int i = 0; i < 30; i++) {
                usleep(50000);
                d = readDiag(peer);
                if (getNum(d, @"pm_set_n", 0) > p0) { break; }
            }
            printf("GC 10.3.3 PM Set #%ld: op=%ld pm_mode=%ld mgcg_ovr 0x%08lx -> 0x%08lx  gfxoff_en=%ld (rc=%ld st=%ld [%s])\n",
                   getNum(d, @"pm_set_n", 0), op, getNum(d, @"pm_mode", 0),
                   getNum(d, @"pm_mgcg_pre", 0), getNum(d, @"pm_mgcg_post", 0),
                   getNum(d, @"pm_gfxoff_en", 0), getNum(d, @"pm_gfxoff_rc", 0),
                   getNum(d, @"smu_gfxoff_live", -1),
                   gfxoffName(getNum(d, @"smu_gfxoff_live", -1)));
            printf("  RLC_CGCG_CGLS_CTRL=0x%08lx  CTRL_3D=0x%08lx  CP_SLP=0x%08lx  RLC_SLP=0x%08lx\n",
                   getNum(d, @"gc_rlc_cgcg", 0), getNum(d, @"gc_rlc_cgcg_3d", 0),
                   getNum(d, @"gc_cp_mem_slp", 0), getNum(d, @"gc_rlc_mem_slp", 0));
            printf("  SMU: GFX=%ld MHz  VDDGFX=%ld mV  APU=%.2f W  Socket=%.2f W\n",
                   getNum(d, @"smu_gfxclk_now", -1), getNum(d, @"smu_vddgfx_mv", -1),
                   getNum(d, @"smu_apu_pwr_mw", 0) / 1000.0,
                   getNum(d, @"smu_pwr_mw", 0) / 1000.0);
            IOObjectRelease(peer);
            return 0;
        }
        NSDictionary *before = readDiag(peer);
        long g0 = getNum(before, @"gc_inspect_n", 0);
        kern_return_t kr = IORegistryEntrySetCFProperties(
            peer, (__bridge CFDictionaryRef)@{ @"RBGPUGcInspect": @1, @"RBGPUSmuPoll": @1 });
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "RBGPUGcInspect failed: 0x%x\n", kr);
            IOObjectRelease(peer);
            return 1;
        }
        NSDictionary *d = nil;
        for (int i = 0; i < 25; i++) {
            usleep(50000);
            d = readDiag(peer);
            if (getNum(d, @"gc_inspect_n", 0) > g0) { break; }
        }
        long mgcg = getNum(d, @"gc_rlc_mgcg_ovr", -1);
        long cgcg = getNum(d, @"gc_rlc_cgcg", -1);
        long cg3d = getNum(d, @"gc_rlc_cgcg_3d", -1);
        long pg   = getNum(d, @"gc_rlc_pg_cntl", -1);
        long cpms = getNum(d, @"gc_cp_mem_slp", -1);
        long rlms = getNum(d, @"gc_rlc_mem_slp", -1);
        printf("GC 10.3.3 PM / Clock & Power Gating (read-only inspect #%ld):\n",
               getNum(d, @"gc_inspect_n", 0));
        printf("  RLC_CGTT_MGCG_OVERRIDE = 0x%08lx\n", mgcg);
        printf("  RLC_CGCG_CGLS_CTRL     = 0x%08lx  (CGCG_EN=%d CGLS_EN=%d)\n",
               cgcg, (int)(cgcg & 1), (int)((cgcg >> 1) & 1));
        printf("  RLC_CGCG_CGLS_CTRL_3D  = 0x%08lx  (CGCG_3D=%d CGLS_3D=%d)\n",
               cg3d, (int)(cg3d & 1), (int)((cg3d >> 1) & 1));
        printf("  RLC_PG_CNTL            = 0x%08lx  (SMU_HS_DIS[23]=%d)\n",
               pg, (int)((pg >> 23) & 1));
        printf("  CP_MEM_SLP_CNTL        = 0x%08lx  RLC_MEM_SLP_CNTL = 0x%08lx\n", cpms, rlms);
        printf("  GFXOFF=%ld [%s]  GFX=%ld MHz  VDDGFX=%ld mV  APU=%.2f W  Socket=%.2f W\n",
               getNum(d, @"smu_gfxoff_live", -1),
               gfxoffName(getNum(d, @"smu_gfxoff_live", -1)),
               getNum(d, @"smu_gfxclk_now", -1),
               getNum(d, @"smu_vddgfx_mv", -1),
               getNum(d, @"smu_apu_pwr_mw", 0) / 1000.0,
               getNum(d, @"smu_pwr_mw", 0) / 1000.0);
        IOObjectRelease(peer);
        return 0;
    }

    if (argc >= 2 && strcmp(argv[1], "vcn") == 0) {
        kern_return_t kr = IORegistryEntrySetCFProperties(peer, (__bridge CFDictionaryRef)@{ @"RBGPUVcnInspect": @1 });
        if (kr != KERN_SUCCESS) { fprintf(stderr, "RBGPUVcnInspect failed: 0x%x\n", kr); IOObjectRelease(peer); return 1; }
        usleep(200000);
        NSDictionary *d = readDiag(peer);
        printf("VCN 3.1.1 inspect #%ld: pwr_rc=%ld  (armed=%ld fw_served=%ld booted=%ld gva=%ld enc0_ok=%ld vctx=%ld va_spoof=%ld pm_stub=%ld fwsh=%ld)\n",
               getNum(d, @"vcn_inspect_n", 0), getNum(d, @"vcn_pwr_rc", -1),
               getNum(d, @"vcn_armed", 0), getNum(d, @"vcn_fw_served", 0),
               getNum(d, @"vcn_booted", 0), getNum(d, @"vcn_gva_published", 0),
               getNum(d, @"vcn0_enc_alloc_ok", 0),
               getNum(d, @"vcn_video_ctx_hooked", 0),
               getNum(d, @"vcn_va_devid_spoofed", 0),
               getNum(d, @"vcn_pm_stubbed", 0),
               getNum(d, @"vcn_fwsh_patched", 0));
        printf("  mmUVD_POWER_STATUS = 0x%08lx  DPG_PAUSE=0x%08lx  SCRATCH2=0x%08lx\n",
               getNum(d, @"vcn_power_status", 0),
               getNum(d, @"vcn_dpg_pause", 0),
               getNum(d, @"vcn_scratch2", 0));
        printf("  mmUVD_STATUS       = 0x%08lx  LMI_STATUS=0x%08lx  eng_flags=0x%lx  fwsh0=0x%lx\n",
               getNum(d, @"vcn_status", 0),
               getNum(d, @"vcn_lmi_status", 0),
               getNum(d, @"vcn_eng_flags", 0),
               getNum(d, @"vcn_fwsh_flags0", 0));
        printf("  DEC  RBC_CNTL=0x%08lx  RPTR=0x%08lx  WPTR=0x%08lx\n",
               getNum(d, @"vcn_rbc_cntl", 0),
               getNum(d, @"vcn_dec_rptr", 0),
               getNum(d, @"vcn_dec_wptr", 0));
        printf("  ENC0 BASE_LO=0x%08lx   RPTR=0x%08lx  WPTR=0x%08lx\n",
               getNum(d, @"vcn_enc0_base", 0),
               getNum(d, @"vcn_enc0_rptr", 0),
               getNum(d, @"vcn_enc0_wptr", 0));
        printf("  ENC1 BASE_LO2=0x%08lx  RPTR2=0x%08lx WPTR2=0x%08lx\n",
               getNum(d, @"vcn_enc1_base", 0),
               getNum(d, @"vcn_enc1_rptr", 0),
               getNum(d, @"vcn_enc1_wptr", 0));
        printf("  DOORBELL calls=%ld off=0x%lx sz=%ld  pause_dpg=%ld (rc=%ld)  pm_last=0x%lx\n",
               getNum(d, @"vcn_db_calls", 0),
               getNum(d, @"vcn_db_off", 0),
               getNum(d, @"vcn_db_sz", 0),
               getNum(d, @"vcn_pause_dpg_calls", 0),
               getNum(d, @"vcn_pause_dpg_rc", 0),
               getNum(d, @"vcn_pm_last_cmd", 0));
        printf("  MMHUB24  ptb_fixed=%ld  was=0x%lx  now=0x%lx  dpg_was=0x%lx  dpg_now=0x%lx\n",
               getNum(d, @"mmhub23_ptb_fixed", 0),
               getNum(d, @"mmhub23_ptb_was", 0),
               getNum(d, @"mmhub23_ptb_now", 0),
               getNum(d, @"mmhub23_dpg_ptb_was", 0),
               getNum(d, @"mmhub23_dpg_ptb_now", 0));
        IOObjectRelease(peer);
        return 0;
    }

    if (argc >= 2 && strcmp(argv[1], "acpi") == 0) {
        NSDictionary *d = readDiag(peer);
        io_service_t fb = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("RBAMDFramebuffer"));
        long s3Armed = 0, fbSleeps = 0, fbWakes = 0;
        if (fb) {
            CFTypeRef v;
            if ((v = IORegistryEntryCreateCFProperty(fb, CFSTR("RBFBS3Armed"), kCFAllocatorDefault, 0))) {
                if (CFGetTypeID(v) == CFBooleanGetTypeID()) s3Armed = CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0;
                CFRelease(v);
            }
            if ((v = IORegistryEntryCreateCFProperty(fb, CFSTR("RBFBS3Sleeps"), kCFAllocatorDefault, 0))) {
                if (CFGetTypeID(v) == CFNumberGetTypeID()) CFNumberGetValue((CFNumberRef)v, kCFNumberLongType, &fbSleeps);
                CFRelease(v);
            }
            if ((v = IORegistryEntryCreateCFProperty(fb, CFSTR("RBFBS3Wakes"), kCFAllocatorDefault, 0))) {
                if (CFGetTypeID(v) == CFNumberGetTypeID()) CFNumberGetValue((CFNumberRef)v, kCFNumberLongType, &fbWakes);
                CFRelease(v);
            }
            IOObjectRelease(fb);
        }
        printf("ACPI Sleep Capability (Stage 6D):\n");
        printf("  FACP ok=%ld  flags=0x%08lx  LOW_POWER_S0_IDLE(S0ix)=%ld\n",
               getNum(d, @"acpi_fadt_ok", 0), getNum(d, @"acpi_fadt_flags", 0), getNum(d, @"acpi_s0ix", 0));
        printf("  DSDT _S3_=%ld  ->  S3 supported=%ld\n",
               getNum(d, @"acpi_dsdt_s3", 0), getNum(d, @"acpi_s3_supported", 0));
        printf("  Boot PM auto=%ld (rc=%ld)  RBFBS3Armed=%ld  Peer S3 sleeps=%ld wakes=%ld  FB sleeps=%ld wakes=%ld\n",
               getNum(d, @"pm_boot_auto", 0), getNum(d, @"pm_boot_rc", -1), s3Armed,
               getNum(d, @"pm_s3_sleeps", 0), getNum(d, @"pm_s3_wakes", 0), fbSleeps, fbWakes);
        IOObjectRelease(peer);
        return 0;
    }

    if (argc >= 2 && strcmp(argv[1], "ext") == 0) {
        io_service_t fb = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("RBAMDFramebuffer"));
        if (!fb) { fprintf(stderr, "RBAMDFramebuffer not found\n"); IOObjectRelease(peer); return 1; }
        (void)IORegistryEntrySetCFProperties(fb, (__bridge CFDictionaryRef)@{ @"RBFBExtProbe": @1 });
        usleep(120000);
        CFMutableDictionaryRef props = NULL;
        IORegistryEntryCreateCFProperties(fb, &props, kCFAllocatorDefault, 0);
        NSDictionary *fd = CFBridgingRelease(props);
        long mask = [fd[@"RBFBExtHpdMask"] longValue];
        long hdmi = [fd[@"RBFBExtHdmiConnected"] longValue];
        long dp   = [fd[@"RBFBExtDpConnected"] longValue];
        long ok   = [fd[@"RBFBExtEdidValid"] longValue];
        long w    = [fd[@"RBFBExtPrefWidth"] longValue];
        long h    = [fd[@"RBFBExtPrefHeight"] longValue];
        long hz   = [fd[@"RBFBExtPrefHzMilli"] longValue];
        long ref  = [fd[@"RBFBDdcRefuse"] longValue];
        NSString *mfg  = [fd[@"RBFBExtMfg"] isKindOfClass:[NSString class]] ? fd[@"RBFBExtMfg"] : @"";
        NSString *name = [fd[@"RBFBExtMonitorName"] isKindOfClass:[NSString class]] ? fd[@"RBFBExtMonitorName"] : @"";
        printf("External Display Ports (DCN 3.1.2 Stage 6B):\n");
        printf("  HPD mask=0x%lx  HDMI(HPD1/DDC2)=%s  USB-C DP(HPD2/AUX2)=%s\n",
               mask, hdmi ? "CONNECTED" : "disconnected", dp ? "CONNECTED" : "disconnected");
        printf("  EDID valid=%ld  ddc_refuse=%ld  mfg=%s  name=%s  mode=%ldx%ld @ %.3f Hz\n",
               ok, ref, mfg.UTF8String, name.UTF8String, w, h, hz / 1000.0);
        IOObjectRelease(fb);
        IOObjectRelease(peer);
        return 0;
    }

    if (argc >= 2 && strcmp(argv[1], "hdmi") == 0) {
        io_service_t fb = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("RBAMDFramebuffer"));
        if (!fb) { fprintf(stderr, "RBAMDFramebuffer not found\n"); IOObjectRelease(peer); return 1; }
        if (argc >= 3 && strcmp(argv[2], "status") != 0) {
            long mode = -1;
            if (strcmp(argv[2], "off") == 0 || strcmp(argv[2], "0") == 0)           { mode = 0; }
            else if (strcmp(argv[2], "test") == 0 || strcmp(argv[2], "1080p") == 0) { mode = 1; }
            else if (strcmp(argv[2], "mirror") == 0)                                { mode = 2; }
            else if (strcmp(argv[2], "4k30") == 0)                                  { mode = 3; }
            else if (strcmp(argv[2], "4k60") == 0)                                  { mode = 4; }
            else if (strcmp(argv[2], "mirror4k") == 0)                              { mode = 5; }
            else if (strcmp(argv[2], "bg") == 0)                                    { mode = 6; }
            if (mode < 0) {
                fprintf(stderr, "Usage: smupoll hdmi [status|off|test|mirror|4k30|4k60|mirror4k|bg]\n");
                IOObjectRelease(fb); IOObjectRelease(peer); return 2;
            }
            kern_return_t kr = IORegistryEntrySetCFProperties(
                fb, (__bridge CFDictionaryRef)@{ @"RBFBExtHdmiMode": @(mode) });
            if (kr != KERN_SUCCESS) {
                fprintf(stderr, "RBFBExtHdmiMode=%ld returned 0x%x (check RBFBHdmiRefuse/Step)\n", mode, kr);
            }
            usleep(120000);
        }
        CFMutableDictionaryRef props = NULL;
        IORegistryEntryCreateCFProperties(fb, &props, kCFAllocatorDefault, 0);
        NSDictionary *fd = CFBridgingRelease(props);
        printf("External HDMI Pipe 1 (DCN 3.1.2 Stage 7A):\n");
        printf("  armed=%ld  active=%ld  mode=%ld  refuse=%ld  step=%ld  calls=%ld\n",
               [fd[@"RBFBHdmiArmed"] longValue], [fd[@"RBFBHdmiActive"] longValue],
               [fd[@"RBFBHdmiMode"] longValue], [fd[@"RBFBHdmiRefuse"] longValue],
               [fd[@"RBFBHdmiStep"] longValue], [fd[@"RBFBHdmiCalls"] longValue]);
        printf("  timing=%ldx%ld @ %ld Hz (pixclk=%ld kHz)  SCDC=%ld\n",
               [fd[@"RBFBHdmiActiveWidth"] longValue], [fd[@"RBFBHdmiActiveHeight"] longValue],
               [fd[@"RBFBHdmiActiveHz"] longValue], [fd[@"RBFBHdmiPixKhz"] longValue],
               [fd[@"RBFBHdmiScdcOk"] longValue]);
        printf("  OTG1 frames=%ld->%ld (100ms=%ld -> ~%ld Hz)  H_TOT=%ld V_TOT=%ld  DOM1_PG=0x%lx\n",
               [fd[@"RBFBHdmiOtgBefore"] longValue], [fd[@"RBFBHdmiOtgAfter"] longValue],
               [fd[@"RBFBHdmiOtg100ms"] longValue], [fd[@"RBFBHdmiOtg100ms"] longValue] * 10L,
               [fd[@"RBFBHdmiOtgHTot"] longValue], [fd[@"RBFBHdmiOtgVTot"] longValue],
               [fd[@"RBFBHdmiDomPg"] unsignedLongValue]);
        printf("  DCCG PCLK=0x%lx  RESYNC=0x%lx  SYMCLK=0x%lx  DIO_LINKB=0x%lx\n",
               [fd[@"RBFBHdmiOtgPclkCtl"] unsignedLongValue],
               [fd[@"RBFBHdmiPllResync"] unsignedLongValue],
               [fd[@"RBFBHdmiPhySymClk"] unsignedLongValue],
               [fd[@"RBFBHdmiDioLink"] unsignedLongValue]);
        printf("  DIG1 FE=0x%lx  BE=0x%lx  BE_EN(afterDMUB=0x%lx now=0x%lx)  mirror_flips=%ld\n",
               [fd[@"RBFBHdmiDigFeCtl"] unsignedLongValue],
               [fd[@"RBFBHdmiDigBeCtl"] unsignedLongValue],
               [fd[@"RBFBHdmiDigBeAfterDmub"] unsignedLongValue],
               [fd[@"RBFBHdmiDigBeEn"] unsignedLongValue],
               [fd[@"RBFBHdmiMirrorFlips"] longValue]);
        NSData *mdiag = fd[@"RBFBHdmiMirrorDiag"];
        if (mdiag && mdiag.length >= 48) {
            const uint32_t *m = (const uint32_t *)mdiag.bytes;
            printf("  PIPE1 COMPBUF=0x%x DET0=0x%x DET1=0x%x HUBP1=0x%x VP0=0x%x CLK=0x%x\n",
                   m[0], m[1], m[2], m[3], m[4], m[5]);
            printf("  PIPE1 DPP1=0x%x DSCL1=0x%x MPCC1=0x%x MPCC1_ST=0x%x OUT1=0x%x VTG1=0x%x\n",
                   m[6], m[7], m[8], m[9], m[10], m[11]);
            if (mdiag.length >= 64) {
                printf("  PIPE1 OPPBUF1=0x%x DENORM1=0x%x FLIPCTL1=0x%x INUSE1=0x%x\n",
                       m[12], m[13], m[14], m[15]);
            }
        }
        NSData *p0diag = fd[@"RBFBHdmiPipe0Diag"];
        if (p0diag && p0diag.length >= 64) {
            const uint32_t *p = (const uint32_t *)p0diag.bytes;
            printf("  PIPE0 HUBP0=0x%x DTO=0x%x DTO0=0x%x DISP=0x%x GSYNC1=0x%x OTG1_ST=0x%x VMFLT=0x%x\n",
                   p[0], p[1], p[2], p[5], p[3], p[6], p[4]);
            printf("  PIPE0 OGAM0=0x%x GAMC0=0x%x GMAP0=0x%x FMT0=0x%x BO0=0x%x BO1=0x%x DST0=0x%x PIX=%x/%x\n",
                   p[7], p[12], p[15], p[13], p[10], p[11], p[14], p[8], p[9]);
        }
        IOObjectRelease(fb);
        IOObjectRelease(peer);
        return 0;
    }

    if (argc >= 2 && strcmp(argv[1], "board") == 0) {
        NSDictionary *d = readDiag(peer);
        io_service_t fb = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("RBAMDFramebuffer"));
        NSDictionary *fd = nil;
        if (fb) {
            CFMutableDictionaryRef props = NULL;
            if (IORegistryEntryCreateCFProperties(fb, &props, kCFAllocatorDefault, 0) == KERN_SUCCESS && props) {
                fd = CFBridgingRelease(props);
            }
            IOObjectRelease(fb);
        }
        unsigned long long vramTotalB = 0, gartTotalB = 0;
        io_service_t acc = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("IOAccelerator"));
        if (acc) {
            CFTypeRef psRef = IORegistryEntryCreateCFProperty(acc, CFSTR("PerformanceStatistics"), kCFAllocatorDefault, 0);
            if (psRef && CFGetTypeID(psRef) == CFDictionaryGetTypeID()) {
                NSDictionary *ps = CFBridgingRelease(psRef);
                vramTotalB = [ps[@"vramFreeBytes"] unsignedLongLongValue] +
                             [ps[@"inUseVidMemoryBytes"] unsignedLongLongValue];
                gartTotalB = [ps[@"gartSizeBytes"] unsignedLongLongValue];
            } else if (psRef) {
                CFRelease(psRef);
            }
            IOObjectRelease(acc);
        }
        long bOk    = getNum(d, @"board_topo_ok", 0);
        long bPaths = getNum(d, @"board_paths", 0);
        long edpPhy = getNum(d, @"board_edp_phy", -1);
        long hPhy   = getNum(d, @"board_hdmi_phy", -1);
        long hHpd   = getNum(d, @"board_hdmi_hpd", -1);
        long hDdc   = getNum(d, @"board_hdmi_ddc", -1);
        long h6g    = getNum(d, @"board_hdmi_6gbps", 0);
        long dPhy   = getNum(d, @"board_dp_phy", -1);
        long dHpd   = getNum(d, @"board_dp_hpd", -1);
        long dAux   = getNum(d, @"board_dp_aux", -1);
        long dUsbc  = getNum(d, @"board_dp_usbc", 0);
        long cu     = getNum(d, @"gpuname_cu", 0);
        long stapm  = getNum(d, @"smu_stapm_opn_w", 0);
        long pw     = getNum(d, @"agdc_tim_h", 0);
        long ph     = getNum(d, @"agdc_tim_v", 0);
        long hzM    = [fd[@"RBFBVBLModeMhz"] longValue];
        long drrElig = (hzM >= 90000) ? 1 : 0;
        unsigned long long vramMb = (vramTotalB + (1ull << 19)) >> 20;
        unsigned long long gartMb = (gartTotalB + (1ull << 19)) >> 20;
        printf("Multi-Board Portability & Capabilities (Stage 7D):\n");
        printf("  Silicon    : %ld CUs  StapmOpnLimit=%ld W  VRAM=%llu MB  GART=%llu MB\n",
               cu, stapm, vramMb, gartMb);
        printf("  ATOMBIOS   : DisplayObjectInfo ok=%ld  paths=%ld  (IdeaPad fallback if ok=0)\n", bOk, bPaths);
        printf("  eDP Panel  : PHY=%ld  mode=%ldx%ld @ %.3f Hz  high-refresh DRR eligible=%ld\n",
               edpPhy, pw, ph, hzM / 1000.0, drrElig);
        printf("  HDMI-A     : PHY=%ld  HPD=%ld  DDC=%ld  HDMI2.0_6Gbps=%ld\n", hPhy, hHpd, hDdc, h6g);
        printf("  DisplayPort: PHY=%ld  HPD=%ld  AUX=%ld  USB-C=%ld\n", dPhy, dHpd, dAux, dUsbc);
        printf("  Sleep Truth: S3=%ld  S0ix=%ld  |  VCN booted=%ld  HDMI armed=%ld\n",
               getNum(d, @"acpi_s3_supported", 0), getNum(d, @"acpi_s0ix", 0),
               getNum(d, @"vcn_booted", 0), [fd[@"RBFBHdmiArmed"] longValue]);
        IOObjectRelease(peer);
        return 0;
    }

    if (argc >= 2 && strcmp(argv[1], "--watch") == 0) {
        long ms = (argc >= 3) ? atol(argv[2]) : 1000;
        if (ms < 300) { ms = 300; }
        for (;;) {
            if (triggerAndWait(peer, @{ @"RBGPUSmuPoll": @1 }, NULL) != 0) {
                IOObjectRelease(peer);
                return 1;
            }
            printSnapshot(readDiag(peer), 1);
            usleep((useconds_t)(ms * 1000));
        }
    }

    if (triggerAndWait(peer, @{ @"RBGPUSmuPoll": @1 }, NULL) != 0) {
        IOObjectRelease(peer);
        return 1;
    }
    printSnapshot(readDiag(peer), 0);
    IOObjectRelease(peer);
    return 0;
}
