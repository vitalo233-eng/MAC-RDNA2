/* SPDX-License-Identifier: MIT */
/* macrdna2-daemon: tiny privileged helper for MAC-RDNA2.app.
 *
 * Listens on /var/run/macrdna2.sock (root:staff 0660) with 0% idle CPU and
 * exposes a strict, validated whitelist of IOKit controls for RembrandtGPUPeer
 * and RBAMDFramebuffer so the menu-bar GUI can poll live SMU 13 telemetry and
 * toggle profiles/clocks without spawning sudo or prompting for passwords.
 */
#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>
#include "rb_autoboost.h"
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>

static const char *kSockPath = "/var/run/macrdna2.sock";
static volatile sig_atomic_t g_stop = 0;

/* Stage 7C: Load-adaptive Smart Auto-Boost state (rb_autoboost.h). */
static struct rb_autoboost_ctx g_abCtx;
static uint32_t g_abEnabled = 0;
static uint32_t g_abTargetW = RB_AUTOBOOST_DEFAULT_W;

static void onSignal(int sig)
{
    (void)sig;
    g_stop = 1;
}

static NSDictionary *readPeerDiag(io_service_t peer)
{
    if (!peer) { return nil; }
    CFTypeRef d = IORegistryEntryCreateCFProperty(peer, CFSTR("RBGPUDiag"),
                                                  kCFAllocatorDefault, 0);
    if (!d) { return nil; }
    if (CFGetTypeID(d) != CFDictionaryGetTypeID()) {
        CFRelease(d);
        return nil;
    }
    return CFBridgingRelease(d);
}

static long diagNum(NSDictionary *d, NSString *key, long dflt)
{
    NSNumber *v = d[key];
    return v ? [v longValue] : dflt;
}

static long fbNum(io_service_t fb, CFStringRef key, long dflt)
{
    if (!fb) { return dflt; }
    CFTypeRef v = IORegistryEntryCreateCFProperty(fb, key, kCFAllocatorDefault, 0);
    if (!v) { return dflt; }
    long out = dflt;
    if (CFGetTypeID(v) == CFBooleanGetTypeID()) {
        out = CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0;
    } else if (CFGetTypeID(v) == CFNumberGetTypeID()) {
        long long n = 0;
        if (CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &n)) {
            out = (long)n;
        }
    }
    CFRelease(v);
    return out;
}

static NSString *fbStr(io_service_t fb, CFStringRef key)
{
    if (!fb) { return @""; }
    CFTypeRef v = IORegistryEntryCreateCFProperty(fb, key, kCFAllocatorDefault, 0);
    if (!v) { return @""; }
    NSString *out = @"";
    if (CFGetTypeID(v) == CFStringGetTypeID()) {
        out = [(__bridge NSString *)v copy];
    }
    CFRelease(v);
    return out;
}

static NSDictionary *collectSnapshot(io_service_t peer, io_service_t fb)
{
    NSDictionary *diag = readPeerDiag(peer);
    NSMutableDictionary *r = [NSMutableDictionary dictionaryWithCapacity:64];
    r[@"ok"]        = @YES;
    r[@"peerFound"] = @(peer != IO_OBJECT_NULL);
    r[@"fbFound"]   = @(fb != IO_OBJECT_NULL);
    r[@"autoboost_on"]       = @(g_abEnabled);
    r[@"autoboost_state"]    = @(g_abCtx.state);
    r[@"autoboost_target_w"] = @(g_abTargetW);
    r[@"autoboost_active_w"] = @(g_abCtx.active_w);
    r[@"autoboost_triggers"] = @(g_abCtx.triggers);
    r[@"autoboost_thermal"]  = @(g_abCtx.thermal_trips);

    if (diag) {
        NSArray<NSString *> *keys = @[
            @"armed", @"vbios_src", @"diag_used", @"diag_max", @"gpuname_cu",
            @"smu_live_err", @"smu_live_polls", @"smu_perf_level", @"smu_perf_err",
            @"smu_gfx_range_err", @"smu_gfx_range_sets",
            @"smu_gfxclk_mhz", @"smu_gfxclk_now", @"smu_infra_gfx_max",
            @"smu_gfx_hw_min", @"smu_gfx_hw_max", @"smu_gfx_hard_min", @"smu_gfx_soft_max",
            @"gfx_min", @"gfx_max",
            @"smu_fclk_now", @"smu_socclk_mhz", @"smu_memclk_mhz",
            @"smu_vclk_mhz", @"smu_dclk_mhz",
            @"smu_gfx_act_cpct", @"smu_uvd_act_cpct",
            @"smu_gfx_temp_cc", @"smu_soc_temp_cc",
            @"smu_vddgfx_mv", @"smu_vddsoc_mv",
            @"smu_pwr_mw", @"smu_apu_pwr_mw",
            @"smu_stapm_w", @"smu_stapm_opn_w",
            @"smu_throttler", @"smu_gfxoff_live",
            @"smu_features_lo", @"smu_features_hi",
            @"kick_us", @"kick_burst", @"kick_arms", @"kick_fires", @"kick_sets",
            @"vblret_src", @"vblret_sub", @"vblret_subns", @"tick_us",
            @"gc_tune_mode", @"gc_autotune_rc", @"gc_gbac", @"sdma0_gbac", @"sdma0_gbac_rd",
            @"glc_on", @"mtlk2_patched", @"hevc_armed",
            @"pwr_transport", @"pwr_probe_rc", @"pwr_probe_mask", @"pwr_spl_mw", @"pwr_sppt_mw", @"pwr_fppt_mw",
            @"pwr_set_rc", @"pwr_applied_mask", @"pwr_eff_spl_mw", @"pwr_eff_sppt_mw",
            @"pwr_eff_fppt_mw", @"pwr_eff_tctl_c",
            @"vcn_inspect_n", @"vcn_pwr_rc", @"vcn_power_status", @"vcn_status", @"vcn_vcpu_cntl",
            @"vcn_armed", @"vcn_fw_served", @"vcn_booted", @"vcn_boot_status", @"vcn_boot_vcpu",
            @"vcn_gva_published", @"vcn0_enc_alloc_ok",
            @"vcn_pm_stubbed", @"vcn_va_devid_spoofed", @"mmhub23_ptb_fixed",
            @"acpi_fadt_ok", @"acpi_fadt_flags", @"acpi_s0ix", @"acpi_dsdt_s3", @"acpi_s3_supported",
            @"pm_boot_auto", @"pm_s3_sleeps", @"pm_s3_wakes",
            @"ec_probe_n", @"ec_present", @"ec_methods_mask", @"ec_dytc_ok",
            @"ec_dytc_rev", @"ec_dytc_subrev", @"ec_dytc_func", @"ec_dytc_mode",
            @"ec_profile", @"ec_set_n", @"ec_set_rc",
            @"ec_gbmd_raw", @"ec_conservation", @"ec_rapid_charge", @"ec_rapid_sup",
            @"ec_batt_set_n", @"ec_batt_set_rc",
            @"gc_rlc_mgcg_ovr", @"gc_rlc_cgcg", @"gc_rlc_cgcg_3d", @"gc_rlc_pg_cntl",
            @"pm_set_n", @"pm_mode", @"pm_gfxoff_en", @"pm_gfxoff_rc",
            @"pm_mgcg_pre", @"pm_mgcg_post"
        ];
        for (NSString *k in keys) {
            NSNumber *v = diag[k];
            if (v) { r[k] = v; }
        }
    }

    if (fb) {
        r[@"cur_armed"]       = @(fbNum(fb, CFSTR("RBFBCurArmed"), 0));
        r[@"cur_ready"]       = @(fbNum(fb, CFSTR("RBFBCurReady"), 0));
        r[@"cur_hw_enable"]   = @(fbNum(fb, CFSTR("RBFBCurHwEnable"), 0));
        r[@"cur_img_w"]       = @(fbNum(fb, CFSTR("RBFBCurImgW"), 0));
        r[@"cur_img_h"]       = @(fbNum(fb, CFSTR("RBFBCurImgH"), 0));
        r[@"cur_img_fail"]    = @(fbNum(fb, CFSTR("RBFBCurImgFail"), 0));
        r[@"cur_refuse"]      = @(fbNum(fb, CFSTR("RBFBCurRefuse"), 0));
        r[@"vbl_lock_armed"]  = @(fbNum(fb, CFSTR("RBFBVblLockArmed"), 0));
        r[@"vbl_lock_hits"]   = @(fbNum(fb, CFSTR("RBFBVblLockHits"), 0));
        r[@"vbl_lock_misses"] = @(fbNum(fb, CFSTR("RBFBVblLockMisses"), 0));
        r[@"vbl_lock_err"]    = @(fbNum(fb, CFSTR("RBFBVblLockErr"), 0));
        r[@"vbl_period_ns"]   = @(fbNum(fb, CFSTR("RBFBVBLPeriodNs"), 0));
        r[@"ft_rate_mhz"]     = @(fbNum(fb, CFSTR("RBFBFtRateMhz"), 0));
        r[@"hold_enable"]     = @(fbNum(fb, CFSTR("RBFBAmtrNotReady"), 0));
        r[@"latch_hist"]      = fbStr(fb, CFSTR("RBFBHubpLatchHist"));
        r[@"disp_pwr_armed"]  = @(fbNum(fb, CFSTR("RBFBDispPowerArmed"), 0));
        r[@"disp_pwr_pm"]     = @(fbNum(fb, CFSTR("RBFBDispPowerPmReg"), 0));
        r[@"disp_pwr_on"]     = @(fbNum(fb, CFSTR("RBFBDispPowerOn"), 1));
        r[@"disp_pwr_state"]  = @(fbNum(fb, CFSTR("RBFBDispPowerState"), 2));
        r[@"disp_pwr_blon"]   = @(fbNum(fb, CFSTR("RBFBDispPowerBlon"), 1));
        r[@"disp_blon_gated"] = @(fbNum(fb, CFSTR("RBFBDispBlonGated"), 0));
        r[@"disp_pwr_offs"]   = @(fbNum(fb, CFSTR("RBFBDispPowerOffs"), 0));
        r[@"disp_pwr_ons"]    = @(fbNum(fb, CFSTR("RBFBDispPowerOns"), 0));
        r[@"pwrseq_cntl"]     = @(fbNum(fb, CFSTR("RBFBPwrSeq0LiveCntl"), 0));
        r[@"pwrseq_state"]    = @(fbNum(fb, CFSTR("RBFBPwrSeq0LiveState"), 0));
        r[@"s3_armed"]        = @(fbNum(fb, CFSTR("RBFBS3Armed"), 0));
        r[@"s3_sleeps"]       = @(fbNum(fb, CFSTR("RBFBS3Sleeps"), 0));
        r[@"s3_wakes"]        = @(fbNum(fb, CFSTR("RBFBS3Wakes"), 0));
        r[@"ext_hpd_mask"]    = @(fbNum(fb, CFSTR("RBFBExtHpdMask"), 0));
        r[@"ext_hdmi"]        = @(fbNum(fb, CFSTR("RBFBExtHdmiConnected"), 0));
        r[@"ext_dp"]          = @(fbNum(fb, CFSTR("RBFBExtDpConnected"), 0));
        r[@"ext_edid_valid"]  = @(fbNum(fb, CFSTR("RBFBExtEdidValid"), 0));
        r[@"ext_port_type"]   = @(fbNum(fb, CFSTR("RBFBExtPortType"), 0));
        r[@"ext_pref_w"]      = @(fbNum(fb, CFSTR("RBFBExtPrefWidth"), 0));
        r[@"ext_pref_h"]      = @(fbNum(fb, CFSTR("RBFBExtPrefHeight"), 0));
        r[@"ext_pref_hz_mhz"] = @(fbNum(fb, CFSTR("RBFBExtPrefHzMilli"), 0));
        r[@"ext_pix_khz"]     = @(fbNum(fb, CFSTR("RBFBExtPixKhz"), 0));
        r[@"ext_mfg"]         = fbStr(fb, CFSTR("RBFBExtMfg"));
        r[@"ext_monitor_name"]= fbStr(fb, CFSTR("RBFBExtMonitorName"));
        r[@"ddc_refuse"]      = @(fbNum(fb, CFSTR("RBFBDdcRefuse"), 0));
        r[@"hdmi_armed"]      = @(fbNum(fb, CFSTR("RBFBHdmiArmed"), 0));
        r[@"hdmi_active"]     = @(fbNum(fb, CFSTR("RBFBHdmiActive"), 0));
        r[@"hdmi_mode"]       = @(fbNum(fb, CFSTR("RBFBHdmiMode"), 0));
        r[@"hdmi_refuse"]     = @(fbNum(fb, CFSTR("RBFBHdmiRefuse"), 0));
        r[@"hdmi_step"]       = @(fbNum(fb, CFSTR("RBFBHdmiStep"), 0));
        r[@"hdmi_active_w"]   = @(fbNum(fb, CFSTR("RBFBHdmiActiveWidth"), 0));
        r[@"hdmi_active_h"]   = @(fbNum(fb, CFSTR("RBFBHdmiActiveHeight"), 0));
        r[@"hdmi_active_hz"]  = @(fbNum(fb, CFSTR("RBFBHdmiActiveHz"), 0));
    }
    return r;
}

static NSData *jsonLine(NSDictionary *obj)
{
    NSError *err = nil;
    NSData *d = [NSJSONSerialization dataWithJSONObject:obj options:0 error:&err];
    if (!d) {
        const char *fallback = "{\"ok\":false,\"err\":\"json_encode\"}\n";
        return [NSData dataWithBytes:fallback length:strlen(fallback)];
    }
    NSMutableData *out = [NSMutableData dataWithData:d];
    [out appendBytes:"\n" length:1];
    return out;
}

static NSData *errLine(NSString *msg)
{
    return jsonLine(@{ @"ok": @NO, @"err": msg ?: @"error" });
}

static int waitForCounter(io_service_t peer, NSString *key, long prev, int maxSteps)
{
    for (int i = 0; i < maxSteps; i++) {
        usleep(40000); /* 40 ms */
        NSDictionary *d = readPeerDiag(peer);
        if (diagNum(d, key, prev) > prev) {
            return 1;
        }
    }
    return 0;
}

static NSData *handleLine(NSString *line)
{
    NSString *trimmed = [line stringByTrimmingCharactersInSet:
                         [NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if (trimmed.length == 0) {
        return errLine(@"empty");
    }
    NSArray<NSString *> *parts = [trimmed componentsSeparatedByCharactersInSet:
                                  [NSCharacterSet whitespaceCharacterSet]];
    NSMutableArray<NSString *> *toks = [NSMutableArray array];
    for (NSString *p in parts) {
        if (p.length > 0) { [toks addObject:p]; }
    }
    if (toks.count == 0) {
        return errLine(@"empty");
    }

    NSString *cmd = [toks[0] uppercaseString];
    if ([cmd isEqualToString:@"PING"]) {
        return jsonLine(@{ @"ok": @YES, @"version": @"1.4" });
    }

    io_service_t peer = IOServiceGetMatchingService(
        kIOMainPortDefault, IOServiceMatching("RembrandtGPUPeer"));
    io_service_t fb = IOServiceGetMatchingService(
        kIOMainPortDefault, IOServiceMatching("RBAMDFramebuffer"));

    NSData *resp = nil;

    if ([cmd isEqualToString:@"STATUS"]) {
        resp = jsonLine(collectSnapshot(peer, fb));
    } else if ([cmd isEqualToString:@"POLL"]) {
        if (!peer) {
            resp = errLine(@"no_peer");
        } else {
            long p0 = diagNum(readPeerDiag(peer), @"smu_live_polls", 0);
            kern_return_t kr = IORegistryEntrySetCFProperties(
                peer, (__bridge CFDictionaryRef)@{ @"RBGPUSmuPoll": @1 });
            if (kr != KERN_SUCCESS) {
                resp = errLine([NSString stringWithFormat:@"smu_poll_0x%x", kr]);
            } else {
                waitForCounter(peer, @"smu_live_polls", p0, 25);
                resp = jsonLine(collectSnapshot(peer, fb));
            }
        }
    } else if ([cmd isEqualToString:@"PERF"]) {
        if (!peer) {
            resp = errLine(@"no_peer");
        } else if (toks.count < 2) {
            resp = errLine(@"arg_required");
        } else {
            long code = -1;
            NSString *arg = [toks[1] lowercaseString];
            if ([arg isEqualToString:@"0"] || [arg isEqualToString:@"auto"])      { code = 0; }
            else if ([arg isEqualToString:@"1"] || [arg isEqualToString:@"high"]) { code = 1; }
            else if ([arg isEqualToString:@"2"] || [arg isEqualToString:@"low"])  { code = 2; }
            if (code < 0) {
                resp = errLine(@"bad_perf");
            } else {
                long p0 = diagNum(readPeerDiag(peer), @"smu_live_polls", 0);
                kern_return_t kr = IORegistryEntrySetCFProperties(
                    peer, (__bridge CFDictionaryRef)@{ @"RBGPUSmuPerf": @(code) });
                if (kr != KERN_SUCCESS) {
                    resp = errLine([NSString stringWithFormat:@"smu_perf_0x%x", kr]);
                } else {
                    waitForCounter(peer, @"smu_live_polls", p0, 25);
                    resp = jsonLine(collectSnapshot(peer, fb));
                }
            }
        }
    } else if ([cmd isEqualToString:@"GFXRANGE"]) {
        if (!peer) {
            resp = errLine(@"no_peer");
        } else if (toks.count < 3) {
            resp = errLine(@"arg_required");
        } else {
            long mn = [toks[1] integerValue];
            long mx = [toks[2] integerValue];
            BOOL isReset = (mn == 0 && mx == 0);
            if (!isReset && (mn < 100 || mx < mn || mx > 5000)) {
                resp = errLine(@"bad_range");
            } else {
                uint32_t packed = isReset ? 0u : (((uint32_t)mn << 16) | (uint32_t)mx);
                long p0 = diagNum(readPeerDiag(peer), @"smu_live_polls", 0);
                kern_return_t kr = IORegistryEntrySetCFProperties(
                    peer, (__bridge CFDictionaryRef)@{ @"RBGPUSmuGfxRange": @(packed) });
                if (kr != KERN_SUCCESS) {
                    resp = errLine([NSString stringWithFormat:@"smu_gfxrange_0x%x", kr]);
                } else {
                    waitForCounter(peer, @"smu_live_polls", p0, 25);
                    resp = jsonLine(collectSnapshot(peer, fb));
                }
            }
        }
    } else if ([cmd isEqualToString:@"KICK"]) {
        if (!peer) {
            resp = errLine(@"no_peer");
        } else if (toks.count < 2) {
            resp = errLine(@"arg_required");
        } else {
            long us = [toks[1] integerValue];
            if (us != 0 && (us < 50 || us > 5000)) {
                resp = errLine(@"bad_kick");
            } else {
                long s0 = diagNum(readPeerDiag(peer), @"kick_sets", 0);
                kern_return_t kr = IORegistryEntrySetCFProperties(
                    peer, (__bridge CFDictionaryRef)@{ @"RBGPUKickUs": @(us) });
                if (kr != KERN_SUCCESS) {
                    resp = errLine([NSString stringWithFormat:@"kick_0x%x", kr]);
                } else {
                    waitForCounter(peer, @"kick_sets", s0, 20);
                    resp = jsonLine(collectSnapshot(peer, fb));
                }
            }
        }
    } else if ([cmd isEqualToString:@"BURST"]) {
        if (!peer) {
            resp = errLine(@"no_peer");
        } else if (toks.count < 2) {
            resp = errLine(@"arg_required");
        } else {
            long b = [toks[1] integerValue];
            if (b < 1 || b > 8) {
                resp = errLine(@"bad_burst");
            } else {
                long s0 = diagNum(readPeerDiag(peer), @"kick_sets", 0);
                kern_return_t kr = IORegistryEntrySetCFProperties(
                    peer, (__bridge CFDictionaryRef)@{ @"RBGPUKickBurst": @(b) });
                if (kr != KERN_SUCCESS) {
                    resp = errLine([NSString stringWithFormat:@"burst_0x%x", kr]);
                } else {
                    waitForCounter(peer, @"kick_sets", s0, 20);
                    resp = jsonLine(collectSnapshot(peer, fb));
                }
            }
        }
    } else if ([cmd isEqualToString:@"POWER"]) {
        if (!peer) {
            resp = errLine(@"no_peer");
        } else if (toks.count < 2) {
            kern_return_t kr = IORegistryEntrySetCFProperties(
                peer, (__bridge CFDictionaryRef)@{ @"RBGPUSmuPowerProbe": @1 });
            if (kr != KERN_SUCCESS) {
                resp = errLine([NSString stringWithFormat:@"pwr_probe_0x%x", kr]);
            } else {
                usleep(120000);
                resp = jsonLine(collectSnapshot(peer, fb));
            }
        } else {
            long spl  = [toks[1] integerValue];
            long sppt = (toks.count >= 3) ? [toks[2] integerValue] : 0;
            long fppt = (toks.count >= 4) ? [toks[3] integerValue] : 0;
            long tctl = (toks.count >= 5) ? [toks[4] integerValue] : 0;
            if (spl < 15 || spl > 65 || sppt < 0 || sppt > 65 || fppt < 0 || fppt > 65 || tctl < 0 || tctl > 95) {
                resp = errLine(@"bad_power");
            } else {
                uint64_t packed = ((uint64_t)spl & 0xFFFFu) |
                                  (((uint64_t)sppt & 0xFFFFu) << 16) |
                                  (((uint64_t)fppt & 0xFFFFu) << 32) |
                                  (((uint64_t)tctl & 0xFFu) << 48);
                long p0 = diagNum(readPeerDiag(peer), @"smu_live_polls", 0);
                kern_return_t kr = IORegistryEntrySetCFProperties(
                    peer, (__bridge CFDictionaryRef)@{ @"RBGPUSmuPowerLimits": @(packed), @"RBGPUSmuPoll": @1 });
                if (kr != KERN_SUCCESS) {
                    resp = errLine([NSString stringWithFormat:@"pwr_set_0x%x", kr]);
                } else {
                    waitForCounter(peer, @"smu_live_polls", p0, 25);
                    resp = jsonLine(collectSnapshot(peer, fb));
                }
            }
        }
    } else if ([cmd isEqualToString:@"GLCAVE"]) {
        if (!peer) {
            resp = errLine(@"no_peer");
        } else if (toks.count < 2) {
            resp = errLine(@"arg_required");
        } else {
            long val = [toks[1] integerValue];
            if (val != 0 && val != 1) {
                resp = errLine(@"bad_bool");
            } else {
                kern_return_t kr = IORegistryEntrySetCFProperties(
                    peer, (__bridge CFDictionaryRef)@{ @"RBGPUGlCave": @(val) });
                if (kr != KERN_SUCCESS) {
                    resp = errLine([NSString stringWithFormat:@"glcave_0x%x", kr]);
                } else {
                    usleep(100000);
                    resp = jsonLine(collectSnapshot(peer, fb));
                }
            }
        }
    } else if ([cmd isEqualToString:@"EC_PROBE"]) {
        if (!peer) {
            resp = errLine(@"no_peer");
        } else {
            long n0 = diagNum(readPeerDiag(peer), @"ec_probe_n", 0);
            kern_return_t kr = IORegistryEntrySetCFProperties(
                peer, (__bridge CFDictionaryRef)@{ @"RBGPUThermalProbe": @1 });
            if (kr != KERN_SUCCESS) {
                resp = errLine([NSString stringWithFormat:@"ec_probe_0x%x", kr]);
            } else {
                waitForCounter(peer, @"ec_probe_n", n0, 25);
                resp = jsonLine(collectSnapshot(peer, fb));
            }
        }
    } else if ([cmd isEqualToString:@"EC_MODE"]) {
        if (!peer) {
            resp = errLine(@"no_peer");
        } else if (toks.count < 2) {
            resp = errLine(@"arg_required");
        } else {
            long want = -1;
            NSString *arg = [toks[1] lowercaseString];
            if ([arg isEqualToString:@"1"] || [arg isEqualToString:@"quiet"] || [arg isEqualToString:@"low"]) {
                want = 1;
            } else if ([arg isEqualToString:@"2"] || [arg isEqualToString:@"balanced"] || [arg isEqualToString:@"auto"]) {
                want = 2;
            } else if ([arg isEqualToString:@"3"] || [arg isEqualToString:@"performance"] ||
                       [arg isEqualToString:@"perf"] || [arg isEqualToString:@"high"]) {
                want = 3;
            }
            if (want < 1 || want > 3) {
                resp = errLine(@"bad_ec_mode");
            } else {
                long s0 = diagNum(readPeerDiag(peer), @"ec_set_n", 0);
                kern_return_t kr = IORegistryEntrySetCFProperties(
                    peer, (__bridge CFDictionaryRef)@{ @"RBGPUThermalProfile": @(want) });
                if (kr != KERN_SUCCESS) {
                    resp = errLine([NSString stringWithFormat:@"ec_mode_0x%x", kr]);
                } else {
                    waitForCounter(peer, @"ec_set_n", s0, 35);
                    resp = jsonLine(collectSnapshot(peer, fb));
                }
            }
        }
    } else if ([cmd isEqualToString:@"EC_CONSERVATION"] || [cmd isEqualToString:@"EC_RAPID"]) {
        if (!peer) {
            resp = errLine(@"no_peer");
        } else if (toks.count < 2) {
            resp = errLine(@"arg_required");
        } else {
            long val = [toks[1] integerValue];
            if (val != 0 && val != 1) {
                resp = errLine(@"bad_bool");
            } else {
                NSString *prop = [cmd isEqualToString:@"EC_CONSERVATION"]
                                 ? @"RBGPUConservation" : @"RBGPURapidCharge";
                long b0 = diagNum(readPeerDiag(peer), @"ec_batt_set_n", 0);
                kern_return_t kr = IORegistryEntrySetCFProperties(
                    peer, (__bridge CFDictionaryRef)@{ prop: @(val) });
                if (kr != KERN_SUCCESS) {
                    resp = errLine([NSString stringWithFormat:@"ec_batt_0x%x", kr]);
                } else {
                    waitForCounter(peer, @"ec_batt_set_n", b0, 25);
                    resp = jsonLine(collectSnapshot(peer, fb));
                }
            }
        }
    } else if ([cmd isEqualToString:@"PM_MODE"]) {
        if (!peer) {
            resp = errLine(@"no_peer");
        } else if (toks.count < 2) {
            resp = errLine(@"arg_required");
        } else {
            long op = [toks[1] integerValue];
            if (op != 0 && op != 1 && op != 2 && op != 10 && op != 11) {
                resp = errLine(@"bad_pm_op");
            } else {
                long p0 = diagNum(readPeerDiag(peer), @"pm_set_n", 0);
                kern_return_t kr = IORegistryEntrySetCFProperties(
                    peer, (__bridge CFDictionaryRef)@{ @"RBGPUIdlePm": @(op) });
                if (kr != KERN_SUCCESS) {
                    resp = errLine([NSString stringWithFormat:@"pm_0x%x", kr]);
                } else {
                    waitForCounter(peer, @"pm_set_n", p0, 25);
                    resp = jsonLine(collectSnapshot(peer, fb));
                }
            }
        }
    } else if ([cmd isEqualToString:@"VCN"]) {
        if (!peer) {
            resp = errLine(@"no_peer");
        } else {
            long n0 = diagNum(readPeerDiag(peer), @"vcn_inspect_n", 0);
            kern_return_t kr = IORegistryEntrySetCFProperties(
                peer, (__bridge CFDictionaryRef)@{ @"RBGPUVcnInspect": @1 });
            if (kr != KERN_SUCCESS) {
                resp = errLine([NSString stringWithFormat:@"vcn_0x%x", kr]);
            } else {
                waitForCounter(peer, @"vcn_inspect_n", n0, 20);
                resp = jsonLine(collectSnapshot(peer, fb));
            }
        }
    } else if ([cmd isEqualToString:@"CURSOR"] ||
               [cmd isEqualToString:@"VBLLOCK"] ||
               [cmd isEqualToString:@"HOLD"] ||
               [cmd isEqualToString:@"DISP_POWER"] ||
               [cmd isEqualToString:@"DISP_POWER_ARMED"] ||
               [cmd isEqualToString:@"DISP_POWER_BLON"]) {
        if (!fb) {
            resp = errLine(@"no_fb");
        } else if (toks.count < 2) {
            resp = errLine(@"arg_required");
        } else {
            long val = [toks[1] integerValue];
            if (val != 0 && val != 1) {
                resp = errLine(@"bad_bool");
            } else {
                NSString *propKey = [cmd isEqualToString:@"CURSOR"]           ? @"RBFBCurEnable"
                                  : [cmd isEqualToString:@"VBLLOCK"]          ? @"RBFBVblLock"
                                  : [cmd isEqualToString:@"HOLD"]             ? @"RBFBNotReady"
                                  : [cmd isEqualToString:@"DISP_POWER"]       ? @"RBFBDispPower"
                                  : [cmd isEqualToString:@"DISP_POWER_ARMED"] ? @"RBFBDispPowerArmed"
                                                                              : @"RBFBDispPowerBlon";
                kern_return_t kr = IORegistryEntrySetCFProperties(
                    fb, (__bridge CFDictionaryRef)@{ propKey: @(val) });
                if (kr != KERN_SUCCESS) {
                    resp = errLine([NSString stringWithFormat:@"fb_0x%x", kr]);
                } else {
                    usleep(60000);
                    resp = jsonLine(collectSnapshot(peer, fb));
                }
            }
        }
    } else if ([cmd isEqualToString:@"AUTOBOOST"]) {
        if (toks.count < 2) {
            resp = errLine(@"arg_required");
        } else {
            long en = [toks[1] integerValue];
            if (en != 0 && en != 1) {
                resp = errLine(@"bad_bool");
            } else {
                g_abEnabled = (uint32_t)en;
                if (toks.count >= 3) {
                    long w = [toks[2] integerValue];
                    if (w >= (long)RB_AUTOBOOST_MIN_W && w <= (long)RB_AUTOBOOST_MAX_W) {
                        g_abTargetW = (uint32_t)w;
                    }
                }
                if (!g_abEnabled && (g_abCtx.state == RB_AUTOBOOST_BOOST ||
                                     g_abCtx.state == RB_AUTOBOOST_THERMAL) && peer) {
                    uint32_t restW = g_abCtx.saved_valid && g_abCtx.saved_stapm_w >= 15u
                                   ? g_abCtx.saved_stapm_w : 25u;
                    uint64_t packed = (uint64_t)restW & 0xFFFFu;
                    (void)IORegistryEntrySetCFProperties(
                        peer, (__bridge CFDictionaryRef)@{ @"RBGPUSmuPowerLimits": @(packed) });
                    if (g_abCtx.saved_valid) {
                        (void)IORegistryEntrySetCFProperties(
                            peer, (__bridge CFDictionaryRef)@{ @"RBGPUKickUs": @(g_abCtx.saved_kick_us) });
                    }
                }
                if (!g_abEnabled) {
                    g_abCtx.state = RB_AUTOBOOST_IDLE;
                    g_abCtx.active_w = 0;
                    g_abCtx.busy_ticks = 0;
                    g_abCtx.idle_ticks = 0;
                }
                resp = jsonLine(collectSnapshot(peer, fb));
            }
        }
    } else if ([cmd isEqualToString:@"HDMI_MODE"]) {
        if (!fb) {
            resp = errLine(@"no_fb");
        } else if (toks.count < 2) {
            resp = errLine(@"arg_required");
        } else {
            long m = [toks[1] integerValue];
            if (m < 0 || m > 5) {
                resp = errLine(@"bad_hdmi_mode");
            } else {
                (void)IORegistryEntrySetCFProperties(
                    fb, (__bridge CFDictionaryRef)@{ @"RBFBExtHdmiMode": @(m) });
                usleep(120000);
                resp = jsonLine(collectSnapshot(peer, fb));
            }
        }
    } else if ([cmd isEqualToString:@"EXT_PROBE"]) {
        if (!fb) {
            resp = errLine(@"no_fb");
        } else {
            kern_return_t kr = IORegistryEntrySetCFProperties(
                fb, (__bridge CFDictionaryRef)@{ @"RBFBExtProbe": @1 });
            if (kr != KERN_SUCCESS) {
                resp = errLine([NSString stringWithFormat:@"ext_probe_0x%x", kr]);
            } else {
                usleep(120000);
                resp = jsonLine(collectSnapshot(peer, fb));
            }
        }
    } else {
        resp = errLine(@"unknown_cmd");
    }

    if (peer) { IOObjectRelease(peer); }
    if (fb)   { IOObjectRelease(fb); }
    return resp;
}

static void writeAll(int fd, const void *buf, size_t len)
{
    const uint8_t *p = (const uint8_t *)buf;
    size_t off = 0;
    while (off < len) {
        ssize_t w = write(fd, p + off, len - off);
        if (w <= 0) { break; }
        off += (size_t)w;
    }
}

/* Stage 6D: Deep Display Sleep power-saving on S0ix (Modern Standby) systems.
 * Watches RBAMDFramebuffer's RBFBDispPowerOn edge:
 *   1 -> 0 (display off): saves user GFXCLK range and caps GFXCLK to 200..400 MHz.
 *   0 -> 1 (display on):  restores saved GFXCLK range immediately.
 * Never touches OTG0, PANEL_DIGON, or system sleep policy. */
static int      g_dispLastOn       = -1;
static BOOL     g_deepSleepActive  = NO;
static uint32_t g_deepSleepSaved   = 0;

static void checkDeepDisplaySleep(void)
{
    io_service_t fb = IOServiceGetMatchingService(
        kIOMainPortDefault, IOServiceMatching("RBAMDFramebuffer"));
    if (!fb) { return; }
    int dispOn = -1;
    CFTypeRef v = IORegistryEntryCreateCFProperty(fb, CFSTR("RBFBDispPowerOn"),
                                                  kCFAllocatorDefault, 0);
    if (v) {
        if (CFGetTypeID(v) == CFBooleanGetTypeID()) {
            dispOn = CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0;
        }
        CFRelease(v);
    }
    IOObjectRelease(fb);
    if (dispOn < 0) { return; }

    if (g_dispLastOn < 0) {
        g_dispLastOn = dispOn;
        return;
    }
    if (dispOn == g_dispLastOn) { return; }
    g_dispLastOn = dispOn;

    io_service_t peer = IOServiceGetMatchingService(
        kIOMainPortDefault, IOServiceMatching("RembrandtGPUPeer"));
    if (!peer) { return; }

    if (dispOn == 0 && !g_deepSleepActive) {
        NSDictionary *d = readPeerDiag(peer);
        long limMin = diagNum(d, @"smu_gfx_hard_min", 0);
        long limMax = diagNum(d, @"smu_gfx_soft_max", 0);
        g_deepSleepSaved = (limMin > 0 && limMax >= limMin)
            ? (((uint32_t)limMin << 16) | (uint32_t)limMax) : 0u;
        uint32_t lowCap = (200u << 16) | 400u;
        if (IORegistryEntrySetCFProperties(
                peer, (__bridge CFDictionaryRef)@{ @"RBGPUSmuGfxRange": @(lowCap) }) == KERN_SUCCESS) {
            g_deepSleepActive = YES;
        }
    } else if (dispOn == 1 && g_deepSleepActive) {
        (void)IORegistryEntrySetCFProperties(
            peer, (__bridge CFDictionaryRef)@{ @"RBGPUSmuGfxRange": @(g_deepSleepSaved) });
        g_deepSleepActive = NO;
    }
    IOObjectRelease(peer);
}

static void stepAutoBoost(void)
{
    if (!g_abEnabled) { return; }

    io_service_t peer = IOServiceGetMatchingService(
        kIOMainPortDefault, IOServiceMatching("RembrandtGPUPeer"));
    if (!peer) { return; }
    io_service_t fb = IOServiceGetMatchingService(
        kIOMainPortDefault, IOServiceMatching("RBAMDFramebuffer"));

    int dispOn = fb ? (int)fbNum(fb, CFSTR("RBFBDispPowerOn"), 1) : 1;
    if (fb) { IOObjectRelease(fb); }

    /* Trigger a lightweight live SMU 13 telemetry poll only while display is awake. */
    if (dispOn) {
        (void)IORegistryEntrySetCFProperties(
            peer, (__bridge CFDictionaryRef)@{ @"RBGPUSmuPoll": @1 });
        usleep(35000);
    }

    NSDictionary *d = readPeerDiag(peer);
    if (!d) {
        IOObjectRelease(peer);
        return;
    }

    struct rb_autoboost_input in;
    in.enabled      = g_abEnabled;
    in.disp_on      = dispOn ? 1u : 0u;
    in.gfx_act_cpct = (uint32_t)diagNum(d, @"smu_gfx_act_cpct", 0);
    in.vcn_act_cpct = (uint32_t)diagNum(d, @"smu_uvd_act_cpct", 0);
    in.gfx_temp_cc  = (uint32_t)diagNum(d, @"smu_gfx_temp_cc", 0);
    in.soc_temp_cc  = (uint32_t)diagNum(d, @"smu_soc_temp_cc", 0);
    in.stapm_opn_w  = (uint32_t)diagNum(d, @"smu_stapm_opn_w", 54);
    in.target_w     = g_abTargetW;

    uint32_t prevState = g_abCtx.state;
    struct rb_autoboost_out out;
    if (rb_autoboost_step(&g_abCtx, &in, &out) == 0) {
        if (out.action == RB_AUTOBOOST_ACT_BOOST) {
            if (prevState == RB_AUTOBOOST_IDLE) {
                long curW = diagNum(d, @"smu_stapm_w", 25);
                if (curW < 15 || curW > 54) { curW = 25; }
                g_abCtx.saved_stapm_w = (uint32_t)curW;
                g_abCtx.saved_kick_us = (uint32_t)diagNum(d, @"kick_us", 0);
                g_abCtx.saved_valid   = 1u;
            }
            uint64_t packed = (uint64_t)out.watts & 0xFFFFu;
            (void)IORegistryEntrySetCFProperties(
                peer, (__bridge CFDictionaryRef)@{ @"RBGPUSmuPowerLimits": @(packed) });
            if (out.kick_us >= 50u && out.kick_us <= 5000u) {
                (void)IORegistryEntrySetCFProperties(
                    peer, (__bridge CFDictionaryRef)@{ @"RBGPUKickUs": @(out.kick_us) });
            }
        } else if (out.action == RB_AUTOBOOST_ACT_THERMAL) {
            uint64_t packed = (uint64_t)out.watts & 0xFFFFu;
            (void)IORegistryEntrySetCFProperties(
                peer, (__bridge CFDictionaryRef)@{ @"RBGPUSmuPowerLimits": @(packed) });
        } else if (out.action == RB_AUTOBOOST_ACT_RESTORE && g_abCtx.saved_valid) {
            uint64_t packed = (uint64_t)g_abCtx.saved_stapm_w & 0xFFFFu;
            (void)IORegistryEntrySetCFProperties(
                peer, (__bridge CFDictionaryRef)@{ @"RBGPUSmuPowerLimits": @(packed) });
            (void)IORegistryEntrySetCFProperties(
                peer, (__bridge CFDictionaryRef)@{ @"RBGPUKickUs": @(g_abCtx.saved_kick_us) });
            g_abCtx.saved_valid = 0u;
        }
    }
    IOObjectRelease(peer);
}

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    rb_autoboost_init(&g_abCtx);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGTERM, onSignal);
    signal(SIGINT, onSignal);

    int sfd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sfd < 0) {
        perror("socket");
        return 1;
    }

    unlink(kSockPath);
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strlcpy(addr.sun_path, kSockPath, sizeof(addr.sun_path));

    umask(0117);
    if (bind(sfd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(sfd);
        return 1;
    }
    /* Allow local root and staff (gid 20) users to connect. */
    (void)chown(kSockPath, 0, 20);
    (void)chmod(kSockPath, 0660);

    if (listen(sfd, 16) < 0) {
        perror("listen");
        unlink(kSockPath);
        close(sfd);
        return 1;
    }

    while (!g_stop) {
        struct pollfd pfd = { .fd = sfd, .events = POLLIN, .revents = 0 };
        int pr = poll(&pfd, 1, 1500);
        if (pr < 0) {
            if (errno == EINTR) { continue; }
            break;
        }
        if (pr == 0) {
            @autoreleasepool {
                checkDeepDisplaySleep();
                stepAutoBoost();
            }
            continue;
        }
        int cfd = accept(sfd, NULL, NULL);
        if (cfd < 0) {
            if (errno == EINTR) { continue; }
            break;
        }
        @autoreleasepool {
            uid_t euid = (uid_t)-1;
            gid_t egid = (gid_t)-1;
            if (getpeereid(cfd, &euid, &egid) != 0 ||
                (euid != 0 && egid != 20 && egid != 80)) {
                NSData *d = errLine(@"unauthorized");
                writeAll(cfd, d.bytes, d.length);
                close(cfd);
                continue;
            }

            struct timeval tv = { .tv_sec = 3, .tv_usec = 0 };
            setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
            setsockopt(cfd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

            char buf[256];
            ssize_t n = read(cfd, buf, sizeof(buf) - 1);
            if (n > 0) {
                buf[n] = '\0';
                NSString *line = [NSString stringWithUTF8String:buf];
                NSData *resp = handleLine(line ?: @"");
                writeAll(cfd, resp.bytes, resp.length);
            }
        }
        close(cfd);
    }

    unlink(kSockPath);
    close(sfd);
    return 0;
}
