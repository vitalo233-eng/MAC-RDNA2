// SPDX-License-Identifier: MIT
// MAC-RDNA2: Native macOS desktop & optional menu-bar controller for
// AMD Radeon 680M / 660M (RembrandtGPU.kext + RBAMDFramebuffer.kext).

import AppKit
import Darwin
import Foundation
import SwiftUI

// MARK: - Snapshot Model

struct GPUSnapshot: Sendable {
    var ok: Bool = false
    var err: String = ""
    var peerFound: Bool = false
    var fbFound: Bool = false

    var armed: Bool = false
    var vbiosSrc: Int = 0
    var diagUsed: Int = 0
    var diagMax: Int = 0
    var cuCount: Int = 12

    // SMU 13 telemetry
    var smuErr: Int = -1
    var smuPolls: Int = 0
    var perfLevel: Int = 0        // 0=auto, 1=high, 2=low, 3=manual
    var gfxClkAvg: Int = 0
    var gfxClkNow: Int = 0
    var infraGfxMax: Int = 2200
    var hwMinGfx: Int = 200
    var hwMaxGfx: Int = 2200
    var hardMinGfx: Int = 0
    var softMaxGfx: Int = 0
    var fclkNow: Int = 0
    var socClk: Int = 0
    var memClk: Int = 0
    var vclk: Int = 0
    var dclk: Int = 0
    var gfxActPct: Double = 0
    var vcnActPct: Double = 0
    var gfxTempC: Double = 0
    var socTempC: Double = 0
    var vddGfxMv: Int = 0
    var vddSocMv: Int = 0
    var socketPowerW: Double = 0
    var apuPowerW: Double = 0
    var stapmW: Int = 0
    var stapmOpnW: Int = 0
    var throttler: Int = 0
    var gfxoff: Int = -1          // 0=in, 1=leaving, 2=active, 3=entering

    // Metal fast retire kick
    var kickUs: Int = 200
    var kickBurst: Int = 2
    var kickArms: Int = 0
    var kickFires: Int = 0
    var vblretSrc: Int = 0
    var vblretSub: Int = 0

    // Framebuffer / DCN 3.1.2
    var curArmed: Bool = false
    var curReady: Bool = false
    var curHwEnable: Bool = false
    var curImgW: Int = 0
    var curImgH: Int = 0
    var curImgFail: Int = 0
    var vblLockArmed: Bool = false
    var vblLockHits: Int = 0
    var vblLockMisses: Int = 0
    var vblLockErr: Int = 0
    var ftRateFps: Double = 0
    var holdEnable: Bool = true
    var latchHist: String = ""
    var dispPwrArmed: Bool = false
    var dispPwrPm: Bool = false
    var dispPwrOn: Bool = true
    var dispPwrBlon: Bool = true
    var dispPwrOffs: Int = 0
    var dispPwrOns: Int = 0

    // Stage 4A/4B/4C kernel optimizations & APU Power Limits (STAPM/PPT) & VCN
    var gcTuneMode: Int = 0
    var gcAutotuneRc: Int = -1
    var gcGbac: Int = 0
    var sdma0Gbac: Int = 0
    var sdma0GbacRd: Int = 0
    var glcOn: Int = 0
    var mtlk2Patched: Int = 0
    var hevcArmed: Bool = false

    var pwrTransport: Int = 0     // 1=BAR5, 2=NB_SMN
    var pwrProbeRc: Int = -1
    var pwrProbeMask: Int = 0     // bit0=PMF, bit1=MP1, bit2=PSMU
    var pwrSplMw: Int = 0
    var pwrSpptMw: Int = 0
    var pwrFpptMw: Int = 0
    var pwrAppliedMask: Int = 0
    var pwrEffSplMw: Int = 0
    var pwrEffSpptMw: Int = 0
    var pwrEffFpptMw: Int = 0
    var pwrEffTctlC: Int = 0

    var vcnInspectN: Int = 0
    var vcnPwrRc: Int = -1
    var vcnPowerStatus: UInt32 = 0
    var vcnStatus: UInt32 = 0
    var vcnVcpuCntl: UInt32 = 0
    var vcnArmed: Bool = false
    var vcnFwServed: Int = 0
    var vcnBooted: Bool = false
    var vcnGvaPublished: Bool = false
    var vcnPmStubbed: Int = 0
    var mmhub23PtbFixed: Bool = false

    // Stage 7C: Smart Load-Adaptive Auto-Boost
    var autoBoostOn: Bool = false
    var autoBoostState: Int = 0       // 0=idle, 1=boost, 2=thermal, 3=dispoff
    var autoBoostTargetW: Int = 45
    var autoBoostActiveW: Int = 0
    var autoBoostTriggers: Int = 0
    var autoBoostThermal: Int = 0

    // Stage 6D: ACPI S3 vs S0ix hardware truth & S3 unlock state
    var acpiFadtOk: Bool = false
    var acpiFadtFlags: UInt32 = 0
    var acpiS0ix: Bool = false
    var acpiDsdtS3: Bool = false
    var acpiS3Supported: Bool = false
    var pmBootAuto: Bool = false
    var s3Armed: Bool = false

    // Stage 6B: External HDMI (HPD1/DDC2) & USB-C DP (HPD2/AUX2) detection
    var extHpdMask: Int = 0
    var extHdmi: Bool = false
    var extDp: Bool = false
    var extEdidValid: Bool = false
    var extPortType: Int = 0
    var extPrefW: Int = 0
    var extPrefH: Int = 0
    var extPrefHzMilli: Int = 0
    var extMonitorName: String = ""

    // Stage 7A: External HDMI Pipe 1 video output (opt-in -rbgpufbhdmi)
    var hdmiArmed: Bool = false
    var hdmiActive: Bool = false
    var hdmiMode: Int = 0
    var hdmiRefuse: Int = 0
    var hdmiStep: Int = 0

    // Stage 5A: Lenovo EC VPC0/DYTC thermal profile (on-demand only, never polled)
    var ecPresent: Bool = false
    var ecDytcOk: Bool = false
    var ecDytcRev: Int = 0
    var ecDytcSubrev: Int = 0
    var ecDytcFunc: Int = 0
    var ecDytcMode: Int = 0
    var ecProfile: Int = 0        // 0=unknown, 1=quiet, 2=balanced, 3=performance
    var ecMethodsMask: Int = 0
    var ecConservation: Bool = false
    var ecRapidCharge: Bool = false
    var ecRapidSup: Bool = false

    // Stage 5B: GC 10.3.3 runtime clock gating (0=off, 1=MGCG+FGCG+MGLS, 2=MGCG+3D)
    var pmMode: Int = 0
    var pmGfxoffEn: Bool = false

    var displayGfxClk: Int { gfxClkNow > 0 ? gfxClkNow : gfxClkAvg }
    var effectiveHwMin: Int { hwMinGfx > 0 ? hwMinGfx : 200 }
    var effectiveHwMax: Int { hwMaxGfx > 0 ? hwMaxGfx : (infraGfxMax > 0 ? infraGfxMax : 2200) }
    var effectiveStapmOpnW: Int { (stapmOpnW >= 15 && stapmOpnW <= 65) ? stapmOpnW : 54 }
    var effectiveStapmW: Int {
        if stapmW > 0 { return stapmW }
        if pwrSplMw > 0 { return pwrSplMw / 1000 }
        if pwrEffSplMw > 0 { return pwrEffSplMw / 1000 }
        return 25
    }
    var sdmaSynced: Bool { gcGbac != 0 && sdma0Gbac == gcGbac && sdma0GbacRd == gcGbac }
    var glNative64k: Bool { glcOn == 4 || glcOn == 2 }
    var pwrSupported: Bool { pwrProbeMask != 0 || pwrAppliedMask != 0 }
    var ecSupported: Bool { ecPresent && ecDytcOk }
    var ecHasBatteryCtrl: Bool { ecPresent && (ecMethodsMask & 0x18) == 0x18 }
    func ecProfileLabel(isRu: Bool) -> String {
        switch ecProfile {
        case 1: return isRu ? "Тихий" : "Quiet"
        case 2: return isRu ? "Баланс" : "Balanced"
        case 3: return isRu ? "Произв." : "Perf"
        default: return "—"
        }
    }
    var ecBadgeLabel: String {
        let fn: String
        switch ecDytcFunc {
        case 1:  fn = "CQL"
        case 11: fn = "MMC"
        default: fn = "STD"
        }
        return "DYTC v\(ecDytcRev) · \(fn)"
    }

    var isPowerThrottled: Bool { (throttler & 0x0F) != 0 }
    var isThermalThrottled: Bool { (throttler & 0x70) != 0 || (throttler & 0x600) != 0 }

    var decodedThrottlerLabels: [String] {
        if throttler == 0 { return [] }
        let bits: [(Int, String)] = [
            (0, "STAPM"),
            (1, "Fast PPT"),
            (2, "Slow PPT"),
            (3, "APU SPPT"),
            (4, "THM CPU"),
            (5, "THM GPU"),
            (6, "THM SoC"),
            (7, "TDC VDD"),
            (8, "TDC SoC"),
            (9, "PROCHOT CPU"),
            (10, "PROCHOT GPU"),
            (11, "EDC CPU"),
            (12, "EDC GPU")
        ]
        var res: [String] = []
        for (bit, name) in bits where (throttler & (1 << bit)) != 0 {
            res.append(name)
        }
        if res.isEmpty {
            res.append("0x\(String(throttler, radix: 16))")
        }
        return res
    }

    func pwrTransportLabel(isRu: Bool) -> String {
        var names: [String] = []
        let m = pwrAppliedMask != 0 ? pwrAppliedMask : pwrProbeMask
        if (m & 1) != 0 { names.append("PMF") }
        if (m & 2) != 0 { names.append("MP1") }
        if (m & 4) != 0 { names.append("PSMU") }
        let tr = pwrTransport == 1 ? "BAR5" : (pwrTransport == 2 ? "SMN" : "—")
        if names.isEmpty { return isRu ? "Не обнаружен" : "Not detected" }
        return "\(tr): \(names.joined(separator: "+"))"
    }

    var gfxoffLabel: String {
        switch gfxoff {
        case 0: return "GFXOFF"
        case 1: return "WAKE"
        case 2: return "ACTIVE"
        case 3: return "SLEEP"
        default: return "N/A"
        }
    }

    var singleVSyncPct: Double? {
        var one = 0
        var total = 0
        for part in latchHist.split(separator: " ") {
            let kv = part.split(separator: ":")
            if kv.count == 2, let n = Int(kv[1]) {
                total += n
                if kv[0] == "1" { one = n }
            }
        }
        guard total > 0 else { return nil }
        return Double(one) * 100.0 / Double(total)
    }

    static func parse(_ data: Data) -> GPUSnapshot {
        var s = GPUSnapshot()
        guard let obj = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else {
            s.err = "bad_json"
            return s
        }
        func num(_ k: String, _ d: Int = 0) -> Int {
            if let v = obj[k] as? NSNumber { return v.intValue }
            return d
        }
        s.ok = (obj["ok"] as? Bool) ?? false
        s.err = (obj["err"] as? String) ?? ""
        s.peerFound = (obj["peerFound"] as? Bool) ?? false
        s.fbFound = (obj["fbFound"] as? Bool) ?? false
        s.armed = num("armed") != 0
        s.vbiosSrc = num("vbios_src")
        s.diagUsed = num("diag_used")
        s.diagMax = num("diag_max")
        s.cuCount = num("gpuname_cu", 12)

        s.smuErr = num("smu_live_err", -1)
        s.smuPolls = num("smu_live_polls")
        s.perfLevel = num("smu_perf_level")
        s.gfxClkAvg = num("smu_gfxclk_mhz")
        s.gfxClkNow = num("smu_gfxclk_now")
        s.infraGfxMax = num("smu_infra_gfx_max", 2200)
        s.hwMinGfx = num("smu_gfx_hw_min", num("gfx_min", 200))
        s.hwMaxGfx = num("smu_gfx_hw_max", num("gfx_max", 2200))
        s.hardMinGfx = num("smu_gfx_hard_min")
        s.softMaxGfx = num("smu_gfx_soft_max")
        s.fclkNow = num("smu_fclk_now")
        s.socClk = num("smu_socclk_mhz")
        s.memClk = num("smu_memclk_mhz")
        s.vclk = num("smu_vclk_mhz")
        s.dclk = num("smu_dclk_mhz")
        s.gfxActPct = Double(num("smu_gfx_act_cpct")) / 100.0
        s.vcnActPct = Double(num("smu_uvd_act_cpct")) / 100.0
        s.gfxTempC = Double(num("smu_gfx_temp_cc")) / 100.0
        s.socTempC = Double(num("smu_soc_temp_cc")) / 100.0
        s.vddGfxMv = num("smu_vddgfx_mv")
        s.vddSocMv = num("smu_vddsoc_mv")
        s.socketPowerW = Double(num("smu_pwr_mw")) / 1000.0
        s.apuPowerW = Double(num("smu_apu_pwr_mw")) / 1000.0
        s.stapmW = num("smu_stapm_w")
        s.stapmOpnW = num("smu_stapm_opn_w")
        s.throttler = num("smu_throttler")
        s.gfxoff = num("smu_gfxoff_live", -1)

        s.kickUs = num("kick_us", 200)
        s.kickBurst = num("kick_burst", 2)
        s.kickArms = num("kick_arms")
        s.kickFires = num("kick_fires")
        s.vblretSrc = num("vblret_src")
        s.vblretSub = num("vblret_sub")

        s.curArmed = num("cur_armed") != 0
        s.curReady = num("cur_ready") != 0
        s.curHwEnable = num("cur_hw_enable") != 0
        s.curImgW = num("cur_img_w")
        s.curImgH = num("cur_img_h")
        s.curImgFail = num("cur_img_fail")
        s.vblLockArmed = num("vbl_lock_armed") != 0
        s.vblLockHits = num("vbl_lock_hits")
        s.vblLockMisses = num("vbl_lock_misses")
        s.vblLockErr = num("vbl_lock_err")
        s.ftRateFps = Double(num("ft_rate_mhz")) / 1000.0
        s.holdEnable = num("hold_enable", 1) != 0
        s.latchHist = (obj["latch_hist"] as? String) ?? ""
        s.dispPwrArmed = num("disp_pwr_armed") != 0
        s.dispPwrPm = num("disp_pwr_pm") != 0
        s.dispPwrOn = num("disp_pwr_on", 1) != 0
        s.dispPwrBlon = num("disp_pwr_blon", 1) != 0
        s.dispPwrOffs = num("disp_pwr_offs")
        s.dispPwrOns = num("disp_pwr_ons")

        s.gcTuneMode = num("gc_tune_mode")
        s.gcAutotuneRc = num("gc_autotune_rc", -1)
        s.gcGbac = num("gc_gbac")
        s.sdma0Gbac = num("sdma0_gbac")
        s.sdma0GbacRd = num("sdma0_gbac_rd")
        s.glcOn = num("glc_on")
        s.mtlk2Patched = num("mtlk2_patched")
        s.hevcArmed = num("hevc_armed") != 0

        s.pwrTransport = num("pwr_transport")
        s.pwrProbeRc = num("pwr_probe_rc", -1)
        s.pwrProbeMask = num("pwr_probe_mask")
        s.pwrSplMw = num("pwr_spl_mw")
        s.pwrSpptMw = num("pwr_sppt_mw")
        s.pwrFpptMw = num("pwr_fppt_mw")
        s.pwrAppliedMask = num("pwr_applied_mask")
        s.pwrEffSplMw = num("pwr_eff_spl_mw")
        s.pwrEffSpptMw = num("pwr_eff_sppt_mw")
        s.pwrEffFpptMw = num("pwr_eff_fppt_mw")
        s.pwrEffTctlC = num("pwr_eff_tctl_c")

        s.vcnInspectN = num("vcn_inspect_n")
        s.vcnPwrRc = num("vcn_pwr_rc", -1)
        s.vcnPowerStatus = UInt32(truncatingIfNeeded: num("vcn_power_status"))
        s.vcnStatus = UInt32(truncatingIfNeeded: num("vcn_status"))
        s.vcnVcpuCntl = UInt32(truncatingIfNeeded: num("vcn_vcpu_cntl"))
        s.vcnArmed = num("vcn_armed") != 0
        s.vcnFwServed = num("vcn_fw_served")
        s.vcnBooted = num("vcn_booted") != 0
        s.vcnGvaPublished = num("vcn_gva_published") != 0
        s.vcnPmStubbed = num("vcn_pm_stubbed")
        s.mmhub23PtbFixed = num("mmhub23_ptb_fixed") != 0

        s.autoBoostOn = num("autoboost_on") != 0
        s.autoBoostState = num("autoboost_state")
        s.autoBoostTargetW = num("autoboost_target_w", 45)
        s.autoBoostActiveW = num("autoboost_active_w")
        s.autoBoostTriggers = num("autoboost_triggers")
        s.autoBoostThermal = num("autoboost_thermal")

        s.acpiFadtOk = num("acpi_fadt_ok") != 0
        s.acpiFadtFlags = UInt32(truncatingIfNeeded: num("acpi_fadt_flags"))
        s.acpiS0ix = num("acpi_s0ix") != 0
        s.acpiDsdtS3 = num("acpi_dsdt_s3") != 0
        s.acpiS3Supported = num("acpi_s3_supported") != 0
        s.pmBootAuto = num("pm_boot_auto") != 0
        s.s3Armed = num("s3_armed") != 0

        s.extHpdMask = num("ext_hpd_mask")
        s.extHdmi = num("ext_hdmi") != 0
        s.extDp = num("ext_dp") != 0
        s.extEdidValid = num("ext_edid_valid") != 0
        s.extPortType = num("ext_port_type")
        s.extPrefW = num("ext_pref_w")
        s.extPrefH = num("ext_pref_h")
        s.extPrefHzMilli = num("ext_pref_hz_mhz")
        s.extMonitorName = (obj["ext_monitor_name"] as? String) ?? ""

        s.hdmiArmed = num("hdmi_armed") != 0
        s.hdmiActive = num("hdmi_active") != 0
        s.hdmiMode = num("hdmi_mode")
        s.hdmiRefuse = num("hdmi_refuse")
        s.hdmiStep = num("hdmi_step")

        s.ecPresent = num("ec_present") != 0
        s.ecDytcOk = num("ec_dytc_ok") != 0
        s.ecDytcRev = num("ec_dytc_rev")
        s.ecDytcSubrev = num("ec_dytc_subrev")
        s.ecDytcFunc = num("ec_dytc_func")
        s.ecDytcMode = num("ec_dytc_mode")
        s.ecProfile = num("ec_profile")
        s.ecMethodsMask = num("ec_methods_mask")
        s.ecConservation = num("ec_conservation") != 0
        s.ecRapidCharge = num("ec_rapid_charge") != 0
        s.ecRapidSup = num("ec_rapid_sup") != 0
        s.pmMode = num("pm_mode")
        s.pmGfxoffEn = num("pm_gfxoff_en") != 0
        return s
    }
}

// MARK: - Unix Domain Socket Client

enum DaemonClient {
    static let sockPath = "/var/run/macrdna2.sock"

    static func send(_ command: String, isRu: Bool = false) -> Result<GPUSnapshot, Error> {
        let fd = socket(AF_UNIX, SOCK_STREAM, 0)
        if fd < 0 {
            return .failure(NSError(domain: "MAC-RDNA2", code: Int(errno),
                                    userInfo: [NSLocalizedDescriptionKey: "socket() failed"]))
        }
        defer { close(fd) }

        var tv = timeval(tv_sec: 3, tv_usec: 0)
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, socklen_t(MemoryLayout<timeval>.size))
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, socklen_t(MemoryLayout<timeval>.size))

        var addr = sockaddr_un()
        addr.sun_family = sa_family_t(AF_UNIX)
        let maxLen = MemoryLayout.size(ofValue: addr.sun_path)
        _ = sockPath.withCString { cstr in
            withUnsafeMutablePointer(to: &addr.sun_path) { ptr in
                ptr.withMemoryRebound(to: CChar.self, capacity: maxLen) { dst in
                    strlcpy(dst, cstr, maxLen)
                }
            }
        }

        let rc = withUnsafePointer(to: &addr) { ptr in
            ptr.withMemoryRebound(to: sockaddr.self, capacity: 1) { sa in
                connect(fd, sa, socklen_t(MemoryLayout<sockaddr_un>.size))
            }
        }
        if rc != 0 {
            let msg = isRu ? "Демон macrdna2-daemon не запущен" : "macrdna2-daemon is not running"
            return .failure(NSError(domain: "MAC-RDNA2", code: Int(errno),
                                    userInfo: [NSLocalizedDescriptionKey: msg]))
        }

        let bytes = Array((command + "\n").utf8)
        let wrote = bytes.withUnsafeBytes { raw in
            write(fd, raw.baseAddress, raw.count)
        }
        if wrote <= 0 {
            let msg = isRu ? "Ошибка записи в демон" : "Failed to write to daemon"
            return .failure(NSError(domain: "MAC-RDNA2", code: Int(errno),
                                    userInfo: [NSLocalizedDescriptionKey: msg]))
        }

        var response = Data()
        var buf = [UInt8](repeating: 0, count: 4096)
        while true {
            let n = read(fd, &buf, buf.count)
            if n > 0 {
                response.append(buf, count: n)
                if buf[0..<n].contains(10) { break }
            } else {
                break
            }
        }
        if response.isEmpty {
            let msg = isRu ? "Пустой ответ от демона" : "Empty response from daemon"
            return .failure(NSError(domain: "MAC-RDNA2", code: -1,
                                    userInfo: [NSLocalizedDescriptionKey: msg]))
        }
        return .success(GPUSnapshot.parse(response))
    }
}

// MARK: - Preferences & Localization

enum AppLanguage: String, CaseIterable, Identifiable {
    case auto = "auto"
    case en   = "en"
    case ru   = "ru"

    var id: String { rawValue }
    var chipTitle: String {
        switch self {
        case .auto: return "Auto"
        case .en:   return "EN"
        case .ru:   return "RU"
        }
    }

    var isRussian: Bool {
        switch self {
        case .ru: return true
        case .en: return false
        case .auto:
            let pref = Locale.preferredLanguages.first?.lowercased() ?? "en"
            return pref.hasPrefix("ru")
        }
    }
}

enum MenuBarMode: Int, CaseIterable, Identifiable {
    case iconOnly = 0
    case temp = 1
    case clock = 2
    case both = 3

    var id: Int { rawValue }
    func title(isRu: Bool) -> String {
        switch self {
        case .iconOnly: return isRu ? "Иконка" : "Icon"
        case .temp:     return "°C"
        case .clock:    return "MHz"
        case .both:     return isRu ? "Всё" : "All"
        }
    }
}

// MARK: - App State & Controller

@MainActor
final class GPUModel: ObservableObject {
    @Published var snap = GPUSnapshot()
    @Published var connected: Bool = false
    @Published var busy: Bool = false
    @Published var lastError: String? = nil

    @Published var clkHistory: [Double] = []
    @Published var tempHistory: [Double] = []

    @Published var manualMin: Double = 400
    @Published var manualMax: Double = 2200
    @Published var kickSlider: Double = 200
    @Published var powerSliderW: Double = 35
    @Published var appleGvaAmdForced: Bool = false
    private var slidersInitialized = false

    private static let appleGvaDomain = "com.apple.AppleGVA" as CFString
    private static let appleGvaKeys: [CFString] = [
        "gvaForceAMDAVCDecode" as CFString,
        "gvaForceAMDHEVCDecode" as CFString,
        "gvaForceAMDAVCEncode" as CFString,
        "gvaForceAMDKE" as CFString
    ]

    func refreshAppleGvaState() {
        var allOn = true
        for k in Self.appleGvaKeys {
            guard let v = CFPreferencesCopyAppValue(k, Self.appleGvaDomain) else {
                allOn = false
                break
            }
            if let b = v as? Bool {
                if !b { allOn = false; break }
            } else if let n = v as? NSNumber {
                if n.intValue == 0 { allOn = false; break }
            } else {
                allOn = false; break
            }
        }
        appleGvaAmdForced = allOn
    }

    func setAppleGvaAmdForced(_ on: Bool) {
        for k in Self.appleGvaKeys {
            CFPreferencesSetAppValue(k, on ? kCFBooleanTrue : nil, Self.appleGvaDomain)
        }
        CFPreferencesAppSynchronize(Self.appleGvaDomain)
        refreshAppleGvaState()
    }

    @Published var showMenuBarItem: Bool {
        didSet {
            UserDefaults.standard.set(showMenuBarItem, forKey: "showMenuBarItem")
            onMenuBarVisibilityChanged?(showMenuBarItem)
            rescheduleTimer()
        }
    }
    @Published var trayOpensMainWindow: Bool {
        didSet {
            UserDefaults.standard.set(trayOpensMainWindow, forKey: "trayOpensMainWindow")
        }
    }
    @Published var menuBarMode: MenuBarMode {
        didSet {
            UserDefaults.standard.set(menuBarMode.rawValue, forKey: "menuBarMode")
            onMenuBarUpdate?()
            rescheduleTimer()
        }
    }
    @Published var applyOnLaunch: Bool {
        didSet {
            UserDefaults.standard.set(applyOnLaunch, forKey: "applyOnLaunch")
        }
    }
    @Published var language: AppLanguage {
        didSet {
            UserDefaults.standard.set(language.rawValue, forKey: "appLanguage")
            onLanguageChanged?()
        }
    }
    @Published var launchAtLogin: Bool = false

    var isRu: Bool { language.isRussian }
    func t(_ ru: String, _ en: String) -> String { isRu ? ru : en }

    var isPanelVisible: Bool = false {
        didSet {
            if isPanelVisible && !oldValue { pollNow() }
            if isPanelVisible != oldValue { rescheduleTimer() }
        }
    }

    var isAppActive: Bool = true {
        didSet {
            if isAppActive != oldValue { rescheduleTimer() }
        }
    }

    var onMenuBarUpdate: (() -> Void)?
    var onMenuBarVisibilityChanged: ((Bool) -> Void)?
    var onLanguageChanged: (() -> Void)?

    private var timer: Timer?
    private let ioQueue = DispatchQueue(label: "com.macrdna2.control.io", qos: .userInitiated)
    private let maxHistory = 60
    private var inFlight = false

    private static let launchAgentURL: URL = {
        FileManager.default.homeDirectoryForCurrentUser
            .appendingPathComponent("Library/LaunchAgents/com.macrdna2.control.plist")
    }()

    init() {
        let ud = UserDefaults.standard
        if ud.object(forKey: "showMenuBarItem") == nil {
            self.showMenuBarItem = true
        } else {
            self.showMenuBarItem = ud.bool(forKey: "showMenuBarItem")
        }
        self.trayOpensMainWindow = ud.bool(forKey: "trayOpensMainWindow")
        let savedMode = ud.object(forKey: "menuBarMode") != nil ? ud.integer(forKey: "menuBarMode") : MenuBarMode.both.rawValue
        self.menuBarMode = MenuBarMode(rawValue: savedMode) ?? .both
        self.applyOnLaunch = ud.bool(forKey: "applyOnLaunch")
        let cliLang = CommandLine.arguments.first(where: { $0.hasPrefix("--lang=") })
            .map { String($0.dropFirst("--lang=".count)).lowercased() }
        if let cliLang, let parsed = AppLanguage(rawValue: cliLang) {
            self.language = parsed
        } else if let savedLang = ud.string(forKey: "appLanguage"), let parsed = AppLanguage(rawValue: savedLang) {
            self.language = parsed
        } else {
            self.language = .auto
        }
        self.launchAtLogin = FileManager.default.fileExists(atPath: Self.launchAgentURL.path)
        self.refreshAppleGvaState()

        sendCommand("STATUS", showBusy: false) { [weak self] ok in
            guard let self else { return }
            if ok {
                /* Probe Lenovo EC VPC0/DYTC once on app startup (never in poll timer). */
                self.sendCommand("EC_PROBE", showBusy: false) { [weak self] _ in
                    guard let self else { return }
                    if self.applyOnLaunch {
                        self.restoreSavedProfile()
                    } else {
                        self.pollNow()
                    }
                }
            }
        }
        rescheduleTimer()
    }

    func rescheduleTimer() {
        timer?.invalidate()
        timer = nil
        let interval: TimeInterval?
        let tolerance: TimeInterval
        if isPanelVisible && isAppActive {
            interval = 2.0
            tolerance = 0.4
        } else if isPanelVisible {
            interval = 4.0
            tolerance = 0.8
        } else if showMenuBarItem && menuBarMode != .iconOnly {
            interval = 6.0
            tolerance = 1.5
        } else {
            interval = nil
            tolerance = 0
        }
        guard let interval else { return }
        let t = Timer.scheduledTimer(withTimeInterval: interval, repeats: true) { [weak self] _ in
            Task { @MainActor [weak self] in
                self?.pollNow()
            }
        }
        t.tolerance = tolerance
        timer = t
    }

    func pollNow() {
        guard !inFlight else { return }
        sendCommand("POLL", showBusy: false)
    }

    func setPerf(_ code: Int) {
        UserDefaults.standard.set(code, forKey: "savedPerf")
        UserDefaults.standard.set(false, forKey: "savedManual")
        sendCommand("PERF \(code)", showBusy: true)
    }

    func applyManualGfxRange() {
        let mn = Int(manualMin.rounded())
        let mx = Int(manualMax.rounded())
        UserDefaults.standard.set(true, forKey: "savedManual")
        UserDefaults.standard.set(mn, forKey: "savedManualMin")
        UserDefaults.standard.set(mx, forKey: "savedManualMax")
        sendCommand("GFXRANGE \(mn) \(mx)", showBusy: true)
    }

    func resetManualGfxRange() {
        UserDefaults.standard.set(false, forKey: "savedManual")
        UserDefaults.standard.set(0, forKey: "savedPerf")
        sendCommand("GFXRANGE 0 0", showBusy: true) { [weak self] _ in
            guard let self else { return }
            self.manualMin = Double(self.snap.effectiveHwMin)
            self.manualMax = Double(self.snap.effectiveHwMax)
        }
    }

    func setKick(_ us: Int) {
        UserDefaults.standard.set(us, forKey: "savedKickUs")
        if us > 0 { kickSlider = Double(us) }
        sendCommand("KICK \(us)", showBusy: true)
    }

    func setBurst(_ b: Int) {
        UserDefaults.standard.set(b, forKey: "savedKickBurst")
        sendCommand("BURST \(b)", showBusy: true)
    }

    func setCursor(_ on: Bool) { sendCommand("CURSOR \(on ? 1 : 0)", showBusy: true) }
    func setVblLock(_ on: Bool) { sendCommand("VBLLOCK \(on ? 1 : 0)", showBusy: true) }
    func setHold(_ on: Bool) { sendCommand("HOLD \(on ? 1 : 0)", showBusy: true) }

    func setPowerLimit(_ watts: Int) {
        let clamped = min(max(watts, 15), snap.effectiveStapmOpnW)
        powerSliderW = Double(clamped)
        UserDefaults.standard.set(clamped, forKey: "savedPowerW")
        sendCommand("POWER \(clamped)", showBusy: true)
    }

    func probePower() {
        sendCommand("POWER", showBusy: true)
    }

    func setGlCave(_ legacyNox: Bool) {
        sendCommand("GLCAVE \(legacyNox ? 1 : 0)", showBusy: true)
    }

    func inspectVcn() {
        sendCommand("VCN", showBusy: true)
    }

    func probeEc() {
        sendCommand("EC_PROBE", showBusy: true)
    }

    func setEcProfile(_ mode: Int) {
        guard mode >= 1 && mode <= 3 else { return }
        UserDefaults.standard.set(mode, forKey: "savedEcProfile")
        sendCommand("EC_MODE \(mode)", showBusy: true) { [weak self] ok in
            guard let self, ok else { return }
            self.powerSliderW = Double(min(max(self.snap.effectiveStapmW, 15), self.snap.effectiveStapmOpnW))
        }
    }

    func setEcConservation(_ on: Bool) {
        sendCommand("EC_CONSERVATION \(on ? 1 : 0)", showBusy: true)
    }

    func setEcRapidCharge(_ on: Bool) {
        sendCommand("EC_RAPID \(on ? 1 : 0)", showBusy: true)
    }

    func setPmMode(_ mode: Int) {
        guard mode >= 0 && mode <= 2 else { return }
        UserDefaults.standard.set(mode, forKey: "savedPmMode")
        sendCommand("PM_MODE \(mode)", showBusy: true)
    }

    func setDispPowerArmed(_ on: Bool) {
        sendCommand("DISP_POWER_ARMED \(on ? 1 : 0)", showBusy: true)
    }

    func probeExtDisplay() {
        sendCommand("EXT_PROBE", showBusy: true)
    }

    func setHdmiMode(_ mode: Int) {
        sendCommand("HDMI_MODE \(mode)", showBusy: true)
    }

    func setAutoBoost(_ on: Bool, targetW: Int? = nil) {
        let w = targetW ?? (snap.autoBoostTargetW > 0 ? snap.autoBoostTargetW : 45)
        UserDefaults.standard.set(on, forKey: "savedAutoBoostOn")
        UserDefaults.standard.set(w, forKey: "savedAutoBoostW")
        sendCommand("AUTOBOOST \(on ? 1 : 0) \(w)", showBusy: true)
    }

    func applyPresetQuiet() {
        UserDefaults.standard.set(false, forKey: "savedManual")
        UserDefaults.standard.set(2, forKey: "savedPerf")
        UserDefaults.standard.set(25, forKey: "savedPowerW")
        UserDefaults.standard.set(300, forKey: "savedKickUs")
        UserDefaults.standard.set(1, forKey: "savedKickBurst")
        powerSliderW = 25
        var cmds: [String] = []
        if snap.ecSupported {
            UserDefaults.standard.set(1, forKey: "savedEcProfile")
            cmds.append("EC_MODE 1")
        }
        cmds.append("PERF 2")
        if snap.pwrSupported { cmds.append("POWER 25") }
        cmds.append(contentsOf: ["KICK 300", "BURST 1"])
        runSequence(cmds)
    }

    func applyPresetBalanced() {
        let targetW = min(35, snap.effectiveStapmOpnW)
        UserDefaults.standard.set(false, forKey: "savedManual")
        UserDefaults.standard.set(0, forKey: "savedPerf")
        UserDefaults.standard.set(targetW, forKey: "savedPowerW")
        UserDefaults.standard.set(200, forKey: "savedKickUs")
        UserDefaults.standard.set(2, forKey: "savedKickBurst")
        powerSliderW = Double(targetW)
        var cmds: [String] = []
        if snap.ecSupported {
            UserDefaults.standard.set(2, forKey: "savedEcProfile")
            cmds.append("EC_MODE 2")
        }
        cmds.append("PERF 0")
        if snap.pwrSupported { cmds.append("POWER \(targetW)") }
        cmds.append(contentsOf: ["KICK 200", "BURST 2"])
        runSequence(cmds)
    }

    func applyPresetGaming() {
        let targetW = min(45, snap.effectiveStapmOpnW)
        UserDefaults.standard.set(false, forKey: "savedManual")
        UserDefaults.standard.set(0, forKey: "savedPerf")
        UserDefaults.standard.set(targetW, forKey: "savedPowerW")
        UserDefaults.standard.set(100, forKey: "savedKickUs")
        UserDefaults.standard.set(2, forKey: "savedKickBurst")
        powerSliderW = Double(targetW)
        var cmds: [String] = []
        if snap.ecSupported {
            UserDefaults.standard.set(3, forKey: "savedEcProfile")
            cmds.append("EC_MODE 3")
        }
        cmds.append("PERF 0")
        if snap.pwrSupported { cmds.append("POWER \(targetW)") }
        cmds.append(contentsOf: ["KICK 100", "BURST 2"])
        runSequence(cmds)
    }

    func toggleLaunchAtLogin(_ enable: Bool) {
        let url = Self.launchAgentURL
        if enable {
            let appBin = "/Applications/MAC-RDNA2.app/Contents/MacOS/MAC-RDNA2"
            let args = showMenuBarItem ? [appBin, "--tray"] : [appBin]
            let plist: [String: Any] = [
                "Label": "com.macrdna2.control",
                "ProgramArguments": args,
                "RunAtLoad": true,
                "KeepAlive": false
            ]
            do {
                try FileManager.default.createDirectory(
                    at: url.deletingLastPathComponent(),
                    withIntermediateDirectories: true
                )
                let data = try PropertyListSerialization.data(fromPropertyList: plist, format: .xml, options: 0)
                try data.write(to: url)
                launchAtLogin = true
            } catch {
                lastError = t("Не удалось включить автозапуск: \(error.localizedDescription)",
                              "Failed to enable Launch at Login: \(error.localizedDescription)")
                launchAtLogin = false
            }
        } else {
            try? FileManager.default.removeItem(at: url)
            launchAtLogin = false
        }
    }

    private func restoreSavedProfile() {
        var cmds: [String] = []
        let ud = UserDefaults.standard
        if ud.object(forKey: "savedEcProfile") != nil && snap.ecSupported {
            let ep = ud.integer(forKey: "savedEcProfile")
            if ep >= 1 && ep <= 3 { cmds.append("EC_MODE \(ep)") }
        }
        if ud.bool(forKey: "savedManual") {
            let mn = ud.integer(forKey: "savedManualMin")
            let mx = ud.integer(forKey: "savedManualMax")
            if mn >= 200 && mx >= mn { cmds.append("GFXRANGE \(mn) \(mx)") }
        } else if ud.object(forKey: "savedPerf") != nil {
            let p = ud.integer(forKey: "savedPerf")
            if p >= 0 && p <= 2 { cmds.append("PERF \(p)") }
        }
        if ud.object(forKey: "savedPowerW") != nil && snap.pwrSupported {
            let pw = ud.integer(forKey: "savedPowerW")
            if pw >= 15 && pw <= 65 { cmds.append("POWER \(pw)") }
        }
        if ud.object(forKey: "savedKickUs") != nil {
            let k = ud.integer(forKey: "savedKickUs")
            if k == 0 || (k >= 50 && k <= 5000) { cmds.append("KICK \(k)") }
        }
        if ud.object(forKey: "savedKickBurst") != nil {
            let b = ud.integer(forKey: "savedKickBurst")
            if b >= 1 && b <= 8 { cmds.append("BURST \(b)") }
        }
        if ud.object(forKey: "savedPmMode") != nil {
            let pm = ud.integer(forKey: "savedPmMode")
            if pm >= 0 && pm <= 2 && pm != snap.pmMode { cmds.append("PM_MODE \(pm)") }
        }
        if ud.object(forKey: "savedAutoBoostOn") != nil {
            let ab = ud.bool(forKey: "savedAutoBoostOn")
            let abW = ud.integer(forKey: "savedAutoBoostW")
            let w = (abW >= 25 && abW <= 54) ? abW : 45
            if ab { cmds.append("AUTOBOOST 1 \(w)") }
        }
        refreshAppleGvaState()
        if cmds.isEmpty { pollNow() } else { runSequence(cmds) }
    }

    private func runSequence(_ commands: [String]) {
        guard !commands.isEmpty else { return }
        busy = true
        lastError = nil
        let ru = isRu
        ioQueue.async { [weak self] in
            var lastRes: Result<GPUSnapshot, Error> = .failure(
                NSError(domain: "MAC-RDNA2", code: -1))
            for cmd in commands {
                lastRes = DaemonClient.send(cmd, isRu: ru)
                if case .failure = lastRes { break }
            }
            Task { @MainActor [weak self] in
                guard let self else { return }
                self.busy = false
                self.handleResult(lastRes, recordHistory: true)
            }
        }
    }

    private func sendCommand(_ cmd: String, showBusy: Bool, completion: (@MainActor (Bool) -> Void)? = nil) {
        if showBusy { busy = true }
        inFlight = true
        let ru = isRu
        ioQueue.async { [weak self] in
            let res = DaemonClient.send(cmd, isRu: ru)
            Task { @MainActor [weak self] in
                guard let self else { return }
                self.inFlight = false
                if showBusy { self.busy = false }
                let ok = self.handleResult(res, recordHistory: cmd != "STATUS" && cmd != "EC_PROBE")
                completion?(ok)
            }
        }
    }

    @discardableResult
    private func handleResult(_ res: Result<GPUSnapshot, Error>, recordHistory: Bool) -> Bool {
        switch res {
        case .success(let s):
            connected = true
            if s.ok {
                snap = s
                lastError = nil
                if !slidersInitialized {
                    slidersInitialized = true
                    manualMin = Double(s.hardMinGfx > 0 ? s.hardMinGfx : s.effectiveHwMin)
                    manualMax = Double(s.softMaxGfx > 0 ? s.softMaxGfx : s.effectiveHwMax)
                    if s.kickUs > 0 { kickSlider = Double(min(max(s.kickUs, 50), 1000)) }
                    powerSliderW = Double(min(max(s.effectiveStapmW, 15), s.effectiveStapmOpnW))
                }
                if recordHistory && s.smuErr == 0 {
                    clkHistory.append(Double(s.displayGfxClk))
                    tempHistory.append(s.gfxTempC)
                    if clkHistory.count > maxHistory { clkHistory.removeFirst(clkHistory.count - maxHistory) }
                    if tempHistory.count > maxHistory { tempHistory.removeFirst(tempHistory.count - maxHistory) }
                }
                onMenuBarUpdate?()
                return true
            } else {
                lastError = t("Ошибка драйвера: \(s.err)", "Driver error: \(s.err)")
                onMenuBarUpdate?()
                return false
            }
        case .failure(let e):
            connected = false
            lastError = e.localizedDescription
            onMenuBarUpdate?()
            return false
        }
    }
}

// MARK: - Shared UI Components

struct SparklineView: View, Equatable {
    let values: [Double]
    let minVal: Double
    let maxVal: Double
    let color: Color
    var height: CGFloat = 38

    var body: some View {
        Canvas { ctx, size in
            guard values.count >= 2, maxVal > minVal else { return }
            let w = size.width
            let h = size.height
            let step = w / CGFloat(max(values.count - 1, 1))

            var line = Path()
            var fill = Path()
            for (idx, val) in values.enumerated() {
                let norm = min(max((val - minVal) / (maxVal - minVal), 0.0), 1.0)
                let x = CGFloat(idx) * step
                let y = h - CGFloat(norm) * (h - 4) - 2
                if idx == 0 {
                    line.move(to: CGPoint(x: x, y: y))
                    fill.move(to: CGPoint(x: x, y: h))
                    fill.addLine(to: CGPoint(x: x, y: y))
                } else {
                    line.addLine(to: CGPoint(x: x, y: y))
                    fill.addLine(to: CGPoint(x: x, y: y))
                }
            }
            fill.addLine(to: CGPoint(x: CGFloat(values.count - 1) * step, y: h))
            fill.closeSubpath()

            ctx.fill(fill, with: .linearGradient(
                Gradient(colors: [color.opacity(0.28), color.opacity(0.02)]),
                startPoint: CGPoint(x: 0, y: 0),
                endPoint: CGPoint(x: 0, y: h)
            ))
            ctx.stroke(line, with: .color(color), lineWidth: 1.8)
        }
        .frame(height: height)
    }
}

struct CardBox<Content: View>: View {
    let title: String
    let icon: String
    @ViewBuilder var content: () -> Content

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            HStack(spacing: 6) {
                Image(systemName: icon)
                    .font(.system(size: 11, weight: .semibold))
                    .foregroundStyle(.secondary)
                Text(title)
                    .font(.system(size: 11, weight: .semibold))
                    .foregroundStyle(.secondary)
                    .textCase(.uppercase)
            }
            content()
        }
        .padding(12)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(
            RoundedRectangle(cornerRadius: 11, style: .continuous)
                .fill(Color(nsColor: .controlBackgroundColor).opacity(0.75))
        )
        .overlay(
            RoundedRectangle(cornerRadius: 11, style: .continuous)
                .strokeBorder(Color.primary.opacity(0.08), lineWidth: 1)
        )
    }
}

@MainActor
private func modeChip(_ label: String, active: Bool, action: @escaping () -> Void) -> some View {
    Button(action: action) {
        Text(label)
            .font(.system(size: 11, weight: .semibold))
            .frame(maxWidth: .infinity)
            .padding(.vertical, 5)
            .background(
                RoundedRectangle(cornerRadius: 6, style: .continuous)
                    .fill(active ? Color.accentColor : Color.primary.opacity(0.06))
            )
            .foregroundStyle(active ? .white : .primary)
    }
    .buttonStyle(.plain)
}

@MainActor
private func presetButton(title: String, subtitle: String, icon: String,
                          tint: Color, active: Bool, action: @escaping () -> Void) -> some View {
    Button(action: action) {
        VStack(spacing: 3) {
            Image(systemName: icon)
                .font(.system(size: 14, weight: .semibold))
                .foregroundStyle(active ? .white : tint)
            Text(title)
                .font(.system(size: 11, weight: .semibold))
                .foregroundStyle(active ? .white : .primary)
            Text(subtitle)
                .font(.system(size: 9.5))
                .foregroundStyle(active ? .white.opacity(0.85) : .secondary)
        }
        .padding(.vertical, 8)
        .frame(maxWidth: .infinity)
        .background(
            RoundedRectangle(cornerRadius: 8, style: .continuous)
                .fill(active ? tint : Color.primary.opacity(0.05))
        )
        .overlay(
            RoundedRectangle(cornerRadius: 8, style: .continuous)
                .strokeBorder(active ? tint : Color.primary.opacity(0.08), lineWidth: 1)
        )
    }
    .buttonStyle(.plain)
}

// MARK: - Full Desktop Window View (2 Columns, No Clipping)

struct MainWindowView: View {
    @ObservedObject var model: GPUModel

    private var tempColor: Color {
        let t = model.snap.gfxTempC
        if t >= 82 { return .red }
        if t >= 66 { return .orange }
        return .green
    }

    private var statusBadge: (String, Color) {
        if !model.connected { return ("NO DAEMON", .red) }
        if !model.snap.armed { return ("UNARMED", .orange) }
        if model.snap.throttler != 0 {
            let labels = model.snap.decodedThrottlerLabels.prefix(2).joined(separator: "+")
            if model.snap.isThermalThrottled {
                return (model.t("ПЕРЕГРЕВ: \(labels)", "THERMAL: \(labels)"), .red)
            }
            return (model.t("ЛИМИТ: \(labels)", "LIMIT: \(labels)"), .orange)
        }
        if model.snap.gfxoff == 0 { return ("GFXOFF", .cyan) }
        return ("METAL 3", .green)
    }

    var body: some View {
        VStack(spacing: 0) {
            // Top bar
            HStack(spacing: 10) {
                ZStack {
                    RoundedRectangle(cornerRadius: 9, style: .continuous)
                        .fill(LinearGradient(colors: [.red.opacity(0.88), .orange.opacity(0.88)],
                                             startPoint: .topLeading, endPoint: .bottomTrailing))
                        .frame(width: 34, height: 34)
                    Image(systemName: "memorychip.fill")
                        .font(.system(size: 17, weight: .semibold))
                        .foregroundStyle(.white)
                }
                VStack(alignment: .leading, spacing: 1) {
                    Text("AMD Radeon 680M")
                        .font(.system(size: 15, weight: .bold))
                    Text("RDNA 2 · \(model.snap.cuCount) CU · DCN 3.1.2 · SMU 13 · diag \(model.snap.diagUsed)/\(model.snap.diagMax)")
                        .font(.system(size: 10.5))
                        .foregroundStyle(.secondary)
                }
                Spacer()
                let badge = statusBadge
                Text(badge.0)
                    .font(.system(size: 10, weight: .bold, design: .monospaced))
                    .padding(.horizontal, 8)
                    .padding(.vertical, 4)
                    .background(Capsule().fill(badge.1.opacity(0.18)))
                    .foregroundStyle(badge.1)
                Button(action: { model.pollNow() }) {
                    Label(model.t("Обновить", "Refresh"), systemImage: "arrow.clockwise")
                        .font(.system(size: 11, weight: .medium))
                }
                .controlSize(.small)
            }
            .padding(.horizontal, 16)
            .padding(.vertical, 11)

            Divider()

            if let err = model.lastError {
                HStack(spacing: 6) {
                    Image(systemName: "exclamationmark.triangle.fill")
                        .foregroundStyle(.orange)
                    Text(err)
                        .font(.system(size: 11.5))
                        .lineLimit(2)
                    Spacer()
                }
                .padding(.horizontal, 14)
                .padding(.vertical, 7)
                .background(Color.orange.opacity(0.14))
            }

            // Two-column dashboard
            ScrollView {
                HStack(alignment: .top, spacing: 12) {
                    // LEFT COLUMN: Live Telemetry + Kernel Opts + Display + Settings
                    VStack(spacing: 12) {
                        telemetryCard
                        kernelOptCard
                        displayCard
                        appSettingsCard
                    }
                    .frame(maxWidth: .infinity)

                    // RIGHT COLUMN: Presets + APU Power Limit + Clocks + Fast Kick
                    VStack(spacing: 12) {
                        presetsCard
                        powerLimitCard
                        smuClocksCard
                        kickCard
                    }
                    .frame(maxWidth: .infinity)
                }
                .padding(14)
            }
        }
        .frame(minWidth: 740, minHeight: 540)
    }

    private var telemetryCard: some View {
        CardBox(title: model.t("Телеметрия SMU 13", "SMU 13 Telemetry"), icon: "waveform.path.ecg") {
            HStack(spacing: 10) {
                VStack(alignment: .leading, spacing: 4) {
                    HStack(alignment: .firstTextBaseline, spacing: 4) {
                        Text("\(model.snap.displayGfxClk)")
                            .font(.system(size: 24, weight: .bold, design: .rounded))
                            .monospacedDigit()
                        Text("MHz")
                            .font(.system(size: 11, weight: .medium))
                            .foregroundStyle(.secondary)
                        Spacer()
                        Text(String(format: "%.0f%%", model.snap.gfxActPct))
                            .font(.system(size: 11.5, weight: .semibold, design: .monospaced))
                            .foregroundStyle(.blue)
                    }
                    SparklineView(
                        values: model.clkHistory,
                        minVal: 0,
                        maxVal: Double(model.snap.effectiveHwMax),
                        color: .blue,
                        height: 40
                    ).equatable()
                    Text(model.t("GFXCLK · потолок \(model.snap.infraGfxMax) / \(model.snap.effectiveHwMax) MHz",
                                 "GFXCLK · cap \(model.snap.infraGfxMax) / \(model.snap.effectiveHwMax) MHz"))
                        .font(.system(size: 10))
                        .foregroundStyle(model.snap.infraGfxMax < model.snap.effectiveHwMax ? .orange : .secondary)
                        .lineLimit(1)
                }
                .padding(9)
                .frame(maxWidth: .infinity)
                .background(RoundedRectangle(cornerRadius: 8).fill(Color.primary.opacity(0.04)))

                VStack(alignment: .leading, spacing: 4) {
                    HStack(alignment: .firstTextBaseline, spacing: 3) {
                        Text(String(format: "%.1f", model.snap.gfxTempC))
                            .font(.system(size: 24, weight: .bold, design: .rounded))
                            .monospacedDigit()
                            .foregroundStyle(tempColor)
                        Text("°C")
                            .font(.system(size: 11, weight: .medium))
                            .foregroundStyle(.secondary)
                        Spacer()
                        Text(String(format: "%.1fW", model.snap.socketPowerW))
                            .font(.system(size: 11.5, weight: .semibold, design: .monospaced))
                    }
                    SparklineView(
                        values: model.tempHistory,
                        minVal: 30,
                        maxVal: 95,
                        color: tempColor,
                        height: 40
                    ).equatable()
                    Text(String(format: "SOC %.0f°C · APU %.1fW / %dW",
                                model.snap.socTempC, model.snap.apuPowerW, model.snap.effectiveStapmW))
                        .font(.system(size: 10))
                        .foregroundStyle(.secondary)
                        .lineLimit(1)
                }
                .padding(9)
                .frame(maxWidth: .infinity)
                .background(RoundedRectangle(cornerRadius: 8).fill(Color.primary.opacity(0.04)))
            }

            if model.snap.throttler != 0 {
                let labels = model.snap.decodedThrottlerLabels.joined(separator: ", ")
                HStack(spacing: 6) {
                    Image(systemName: model.snap.isThermalThrottled ? "flame.fill" : "bolt.trianglebadge.exclamationmark.fill")
                        .font(.system(size: 11))
                        .foregroundStyle(model.snap.isThermalThrottled ? .red : .orange)
                    Text(model.snap.isThermalThrottled
                         ? model.t("Тепловой троттлинг: \(labels) (потолок \(model.snap.infraGfxMax) MHz)",
                                   "Thermal throttling: \(labels) (cap \(model.snap.infraGfxMax) MHz)")
                         : model.t("Ограничение по мощности: \(labels) · потолок \(model.snap.infraGfxMax) MHz",
                                   "Power limit active: \(labels) · cap \(model.snap.infraGfxMax) MHz"))
                        .font(.system(size: 10.5, weight: .medium))
                        .lineLimit(2)
                    Spacer()
                }
                .padding(.horizontal, 8)
                .padding(.vertical, 5)
                .background(RoundedRectangle(cornerRadius: 7).fill((model.snap.isThermalThrottled ? Color.red : Color.orange).opacity(0.14)))
            }

            LazyVGrid(columns: [GridItem(.flexible()), GridItem(.flexible()), GridItem(.flexible())], spacing: 6) {
                miniMetric("FCLK", "\(model.snap.fclkNow) MHz")
                miniMetric("MEM", "\(model.snap.memClk) MHz")
                miniMetric("SOC", "\(model.snap.socClk) MHz")
                miniMetric("VCLK / DCLK", "\(model.snap.vclk)/\(model.snap.dclk)")
                miniMetric("VDDGFX / SOC", "\(model.snap.vddGfxMv)/\(model.snap.vddSocMv) mV")
                miniMetric("VCN · GFXOFF", String(format: "%.0f%% · %@", model.snap.vcnActPct, model.snap.gfxoffLabel))
            }
        }
    }

    private func miniMetric(_ label: String, _ val: String) -> some View {
        VStack(alignment: .leading, spacing: 1) {
            Text(label)
                .font(.system(size: 9, weight: .medium))
                .foregroundStyle(.secondary)
            Text(val)
                .font(.system(size: 11, weight: .semibold, design: .monospaced))
                .lineLimit(1)
                .minimumScaleFactor(0.75)
        }
        .padding(.horizontal, 7)
        .padding(.vertical, 5)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 6).fill(Color.primary.opacity(0.035)))
    }

    private var presetsCard: some View {
        let opn = model.snap.effectiveStapmOpnW
        let balW = min(35, opn)
        let gamW = min(45, opn)
        let wUnit = model.t("Вт", "W")
        return CardBox(title: model.t("Быстрые пресеты", "Quick Presets"), icon: "sparkles") {
            HStack(spacing: 8) {
                presetButton(
                    title: model.t("Тихий", "Quiet"), subtitle: "Low · 25 \(wUnit)", icon: "leaf.fill", tint: .green,
                    active: model.snap.perfLevel == 2 && model.snap.kickUs == 300
                ) { model.applyPresetQuiet() }

                presetButton(
                    title: model.t("Баланс", "Balanced"), subtitle: "Auto · \(balW) \(wUnit)", icon: "scale.3d", tint: .blue,
                    active: model.snap.perfLevel == 0 && model.snap.kickUs == 200
                ) { model.applyPresetBalanced() }

                presetButton(
                    title: model.t("Игры / 3D", "Gaming / 3D"), subtitle: "\(gamW) \(wUnit) · 100 us", icon: "flame.fill", tint: .orange,
                    active: model.snap.kickUs == 100 && model.snap.effectiveStapmW >= gamW - 2
                ) { model.applyPresetGaming() }
            }
            .disabled(model.busy || !model.connected)
        }
    }

    private var powerLimitCard: some View {
        let maxW = model.snap.effectiveStapmOpnW
        let curW = model.snap.effectiveStapmW
        let wUnit = model.t("Вт", "W")
        let quickVals = Array(Set([25, 35, 45, maxW].filter { $0 <= maxW })).sorted()
        return CardBox(title: model.t("Лимит мощности APU (STAPM / PPT)", "APU Power Limit (STAPM / PPT)"), icon: "bolt.batteryblock.fill") {
            if model.snap.ecSupported {
                VStack(alignment: .leading, spacing: 5) {
                    HStack(spacing: 6) {
                        Text(model.t("Режим EC ноутбука (Fn+Q)", "Laptop EC Thermal Mode (Fn+Q)"))
                            .font(.system(size: 11, weight: .semibold))
                        Spacer()
                        Text(model.snap.ecBadgeLabel)
                            .font(.system(size: 9.5, weight: .medium, design: .monospaced))
                            .foregroundStyle(.cyan)
                    }
                    HStack(spacing: 5) {
                        modeChip(model.t("Тихий", "Quiet"), active: model.snap.ecProfile == 1) { model.setEcProfile(1) }
                        modeChip(model.t("Баланс", "Balanced"), active: model.snap.ecProfile == 2) { model.setEcProfile(2) }
                        modeChip(model.t("Произв.", "Performance"), active: model.snap.ecProfile == 3) { model.setEcProfile(3) }
                    }
                    .disabled(model.busy || !model.connected)
                }
                Divider().padding(.vertical, 2)
            }

            if model.snap.ecHasBatteryCtrl {
                HStack(spacing: 12) {
                    Toggle(model.t("Защита батареи (60–80%)", "Battery Conservation (60–80%)"), isOn: Binding(
                        get: { model.snap.ecConservation },
                        set: { model.setEcConservation($0) }
                    ))
                    .font(.system(size: 11))
                    .toggleStyle(.switch)
                    .controlSize(.small)
                    Spacer()
                    if model.snap.ecRapidSup {
                        Toggle(model.t("Быстр. заряд", "Rapid Charge"), isOn: Binding(
                            get: { model.snap.ecRapidCharge },
                            set: { model.setEcRapidCharge($0) }
                        ))
                        .font(.system(size: 11))
                        .toggleStyle(.switch)
                        .controlSize(.small)
                    }
                }
                .disabled(model.busy || !model.connected)
                Divider().padding(.vertical, 2)
            }

            HStack(spacing: 6) {
                Text(model.t("Текущий лимит: \(curW) Вт / \(maxW) Вт", "Current limit: \(curW) W / \(maxW) W"))
                    .font(.system(size: 11, weight: .semibold, design: .monospaced))
                Spacer()
                Text(model.snap.pwrTransportLabel(isRu: model.isRu))
                    .font(.system(size: 9.5, weight: .medium, design: .monospaced))
                    .foregroundStyle(model.snap.pwrSupported ? .green : .secondary)
            }

            HStack(spacing: 5) {
                ForEach(quickVals, id: \.self) { w in
                    modeChip("\(w) \(wUnit)", active: abs(curW - w) <= 1) {
                        model.setPowerLimit(w)
                    }
                }
            }
            .disabled(model.busy || !model.connected)

            VStack(spacing: 4) {
                HStack {
                    Text("STAPM (SPL)").font(.system(size: 11)).foregroundStyle(.secondary)
                    Spacer()
                    Text("\(Int(model.powerSliderW.rounded())) \(wUnit)")
                        .font(.system(size: 11, weight: .semibold, design: .monospaced))
                }
                Slider(
                    value: Binding(
                        get: { min(max(model.powerSliderW, 15), Double(maxW)) },
                        set: { model.powerSliderW = $0.rounded() }
                    ),
                    in: 15...Double(maxW),
                    step: 1
                )
                HStack(spacing: 8) {
                    if model.snap.pwrSpptMw > 0 || model.snap.pwrEffSpptMw > 0 {
                        let sp = (model.snap.pwrSpptMw > 0 ? model.snap.pwrSpptMw : model.snap.pwrEffSpptMw) / 1000
                        let fp = (model.snap.pwrFpptMw > 0 ? model.snap.pwrFpptMw : model.snap.pwrEffFpptMw) / 1000
                        Text("SPPT \(sp) \(wUnit) · FPPT \(fp) \(wUnit)")
                            .font(.system(size: 10, design: .monospaced))
                            .foregroundStyle(.secondary)
                    } else {
                        Text(String(format: model.t("Сейчас APU: %.1f Вт", "Live APU: %.1f W"), model.snap.apuPowerW))
                            .font(.system(size: 10, design: .monospaced))
                            .foregroundStyle(.secondary)
                    }
                    Spacer()
                    Button(model.t("Опрос", "Probe")) { model.probePower() }
                        .controlSize(.small)
                        .disabled(model.busy || !model.connected)
                    Button(model.t("Применить", "Apply")) { model.setPowerLimit(Int(model.powerSliderW.rounded())) }
                        .controlSize(.small)
                        .buttonStyle(.borderedProminent)
                        .disabled(model.busy || !model.connected)
                }
            }

            if model.snap.isPowerThrottled && !model.snap.isThermalThrottled {
                Text(model.t("Троттлинг вызван лимитом питания (\(curW) Вт), а не температурой — увеличьте STAPM до 35–45 Вт.",
                             "Throttling is power-limited (\(curW) W), not thermal — raise STAPM to 35–45 W."))
                    .font(.system(size: 10))
                    .foregroundStyle(.orange)
            }

            Divider().opacity(0.4)

            VStack(alignment: .leading, spacing: 6) {
                HStack(spacing: 6) {
                    Toggle(model.t("Умный Auto-Boost под 3D/видео", "Smart 3D/Video Auto-Boost"), isOn: Binding(
                        get: { model.snap.autoBoostOn },
                        set: { model.setAutoBoost($0) }
                    ))
                    .font(.system(size: 11.5))
                    .toggleStyle(.switch)
                    .controlSize(.small)
                    .disabled(model.busy || !model.connected)
                    Spacer()
                    if model.snap.autoBoostOn {
                        let stText: String = {
                            switch model.snap.autoBoostState {
                            case 1: return "BOOST \(model.snap.autoBoostActiveW)\(wUnit)"
                            case 2: return model.t("Охлажд. \(model.snap.autoBoostActiveW)\(wUnit)", "Thermal \(model.snap.autoBoostActiveW)\(wUnit)")
                            case 3: return model.t("Сон", "Sleep")
                            default: return model.t("Ожид.", "Idle")
                            }
                        }()
                        optPill(stText, active: model.snap.autoBoostState == 1)
                    }
                }
                if model.snap.autoBoostOn {
                    HStack(spacing: 6) {
                        Text(model.t("Цель:", "Target:"))
                            .font(.system(size: 10.5)).foregroundStyle(.secondary)
                        ForEach([35, 45, min(54, maxW)].reduce(into: [Int]()) { arr, v in
                            if v >= 25 && v <= maxW && !arr.contains(v) { arr.append(v) }
                        }, id: \.self) { w in
                            modeChip("\(w) \(wUnit)", active: model.snap.autoBoostTargetW == w) {
                                model.setAutoBoost(true, targetW: w)
                            }
                        }
                        Spacer()
                        Text("×\(model.snap.autoBoostTriggers)")
                            .font(.system(size: 10, design: .monospaced))
                            .foregroundStyle(.secondary)
                    }
                    .disabled(model.busy || !model.connected)
                }
            }
        }
    }

    private var kernelOptCard: some View {
        CardBox(title: model.t("Оптимизации ядра", "Kernel Optimizations"), icon: "cpu") {
            VStack(spacing: 7) {
                HStack {
                    Text("GC 10.3.3 Golden + SDMA 0x242")
                        .font(.system(size: 11.5))
                    Spacer()
                    optPill(
                        model.snap.sdmaSynced ? "0x\(String(model.snap.gcGbac, radix: 16))" : model.t("Не синхр.", "Unsynced"),
                        active: model.snap.sdmaSynced
                    )
                }

                HStack {
                    Text("Metal Private 64KB_R_X + DCC")
                        .font(.system(size: 11.5))
                    Spacer()
                    optPill(
                        model.snap.armed ? model.t("Активно (\(model.snap.mtlk2Patched))", "Active (\(model.snap.mtlk2Patched))") : model.t("Выкл", "Off"),
                        active: model.snap.armed
                    )
                }

                HStack {
                    Toggle("OpenGL 64KB_R_X (+24% FPS)", isOn: Binding(
                        get: { model.snap.glNative64k },
                        set: { model.setGlCave(!$0) }
                    ))
                    .font(.system(size: 11.5))
                    .toggleStyle(.switch)
                    .controlSize(.small)
                    .disabled(model.busy || !model.connected)
                    Spacer()
                    Text(model.snap.glNative64k ? model.t("Натив", "Native") : "NOX")
                        .font(.system(size: 10, design: .monospaced))
                        .foregroundStyle(.secondary)
                }

                HStack {
                    Text(model.t("Энергосбережение GC", "GC Idle Power Gating"))
                        .font(.system(size: 11.5))
                    Spacer()
                    HStack(spacing: 4) {
                        modeChip(model.t("Выкл", "Off"), active: model.snap.pmMode == 0) { model.setPmMode(0) }
                        modeChip("MGCG", active: model.snap.pmMode == 1) { model.setPmMode(1) }
                        modeChip("+3D", active: model.snap.pmMode == 2) { model.setPmMode(2) }
                    }
                    .frame(width: 156)
                    .disabled(model.busy || !model.connected)
                }

                HStack {
                    Text(model.t("VCN 3.1.1 (видео)", "VCN 3.1.1 (Video)"))
                        .font(.system(size: 11.5))
                    Spacer()
                    if model.snap.vcnBooted {
                        optPill(model.t("H.264/HEVC HW", "H.264/HEVC HW"), active: true)
                    } else if model.snap.vcnArmed && model.snap.vcnFwServed > 0 && model.snap.vcnGvaPublished {
                        optPill(model.t("Готов (HW)", "Ready (HW)"), active: true)
                    } else if model.snap.vcnInspectN > 0 {
                        let alive = model.snap.vcnPwrRc == 0 && model.snap.vcnStatus != 0 &&
                                    model.snap.vcnStatus != 0xFFFFFFFF && model.snap.vcnStatus != 0xDEADBEEF
                        optPill(
                            alive ? "FW OK" : String(format: "pwr=0x%x", model.snap.vcnPowerStatus),
                            active: alive
                        )
                    } else {
                        Text(model.snap.vcnArmed
                             ? model.t("Ожидание", "Armed")
                             : model.t("Откл (-rbgpunovcn)", "Off (-rbgpunovcn)"))
                            .font(.system(size: 10, design: .monospaced))
                            .foregroundStyle(.secondary)
                    }
                    Button(model.t("Тест", "Probe")) { model.inspectVcn() }
                        .controlSize(.mini)
                        .disabled(model.busy || !model.connected)
                }

                HStack {
                    Toggle(model.t("AppleGVA AMD Video (iMac SMBIOS)", "AppleGVA AMD Video (iMac SMBIOS)"), isOn: Binding(
                        get: { model.appleGvaAmdForced },
                        set: { model.setAppleGvaAmdForced($0) }
                    ))
                    .font(.system(size: 11.5))
                    .toggleStyle(.switch)
                    .controlSize(.small)
                    Spacer()
                    Text(model.appleGvaAmdForced ? "H.264/HEVC" : model.t("Авто", "Auto"))
                        .font(.system(size: 10, design: .monospaced))
                        .foregroundStyle(model.appleGvaAmdForced ? .green : .secondary)
                }
            }
        }
    }

    private func optPill(_ text: String, active: Bool) -> some View {
        Text(text)
            .font(.system(size: 9.5, weight: .semibold, design: .monospaced))
            .padding(.horizontal, 6)
            .padding(.vertical, 2)
            .background(Capsule().fill((active ? Color.green : Color.secondary).opacity(0.16)))
            .foregroundStyle(active ? .green : .secondary)
    }

    private var smuClocksCard: some View {
        let hwMin = Double(model.snap.effectiveHwMin)
        let hwMax = Double(model.snap.effectiveHwMax)
        return CardBox(title: model.t("Частоты и профиль SMU 13", "SMU 13 Clocks & Profile"), icon: "speedometer") {
            HStack(spacing: 6) {
                modeChip("Auto", active: model.snap.perfLevel == 0) { model.setPerf(0) }
                modeChip("High", active: model.snap.perfLevel == 1) { model.setPerf(1) }
                modeChip("Low", active: model.snap.perfLevel == 2) { model.setPerf(2) }
                modeChip(model.t("Ручной", "Manual"), active: model.snap.perfLevel == 3) { model.applyManualGfxRange() }
            }
            .disabled(model.busy || !model.connected)

            Divider().padding(.vertical, 2)

            VStack(spacing: 6) {
                HStack {
                    Text(model.t("Мин. GFXCLK", "Min GFXCLK")).font(.system(size: 11)).foregroundStyle(.secondary)
                    Spacer()
                    Text("\(Int(model.manualMin.rounded())) MHz")
                        .font(.system(size: 11, weight: .semibold, design: .monospaced))
                }
                Slider(
                    value: Binding(
                        get: { min(max(model.manualMin, hwMin), hwMax) },
                        set: { v in
                            let snapped = (v / 50.0).rounded() * 50.0
                            model.manualMin = min(max(snapped, hwMin), hwMax)
                            if model.manualMin > model.manualMax { model.manualMax = model.manualMin }
                        }
                    ),
                    in: hwMin...hwMax
                )

                HStack {
                    Text(model.t("Макс. GFXCLK", "Max GFXCLK")).font(.system(size: 11)).foregroundStyle(.secondary)
                    Spacer()
                    Text("\(Int(model.manualMax.rounded())) MHz")
                        .font(.system(size: 11, weight: .semibold, design: .monospaced))
                }
                Slider(
                    value: Binding(
                        get: { min(max(model.manualMax, hwMin), hwMax) },
                        set: { v in
                            let snapped = (v / 50.0).rounded() * 50.0
                            model.manualMax = min(max(snapped, hwMin), hwMax)
                            if model.manualMax < model.manualMin { model.manualMin = model.manualMax }
                        }
                    ),
                    in: hwMin...hwMax
                )

                HStack(spacing: 8) {
                    if model.snap.hardMinGfx > 0 && model.snap.softMaxGfx > 0 {
                        Text(model.t("Активно: \(model.snap.hardMinGfx)–\(model.snap.softMaxGfx) MHz",
                                     "Active: \(model.snap.hardMinGfx)–\(model.snap.softMaxGfx) MHz"))
                            .font(.system(size: 10, design: .monospaced))
                            .foregroundStyle(.secondary)
                    } else {
                        Text(model.t("Диапазон: \(Int(hwMin))–\(Int(hwMax)) MHz",
                                     "Range: \(Int(hwMin))–\(Int(hwMax)) MHz"))
                            .font(.system(size: 10, design: .monospaced))
                            .foregroundStyle(.secondary)
                    }
                    Spacer()
                    Button(model.t("Сброс", "Reset")) { model.resetManualGfxRange() }
                        .controlSize(.small)
                        .disabled(model.busy || !model.connected)
                    Button(model.t("Применить", "Apply")) { model.applyManualGfxRange() }
                        .controlSize(.small)
                        .buttonStyle(.borderedProminent)
                        .disabled(model.busy || !model.connected)
                }
            }
        }
    }

    private var kickCard: some View {
        CardBox(title: "Metal Fast Retire Kick", icon: "bolt.fill") {
            Toggle(model.t("Ускоренный опрос завершения GPU", "Fast GPU Completion Poll"), isOn: Binding(
                get: { model.snap.kickUs > 0 },
                set: { on in model.setKick(on ? max(Int(model.kickSlider.rounded()), 50) : 0) }
            ))
            .font(.system(size: 11.5))
            .toggleStyle(.switch)
            .controlSize(.small)
            .disabled(model.busy || !model.connected)

            if model.snap.kickUs > 0 {
                HStack(spacing: 5) {
                    ForEach([100, 150, 200, 300, 500], id: \.self) { us in
                        modeChip("\(us) us", active: model.snap.kickUs == us) { model.setKick(us) }
                    }
                }
                .disabled(model.busy || !model.connected)

                HStack(spacing: 8) {
                    Text("Burst:").font(.system(size: 11)).foregroundStyle(.secondary)
                    ForEach([1, 2, 3, 4], id: \.self) { b in
                        modeChip("\(b)×", active: model.snap.kickBurst == b) { model.setBurst(b) }
                    }
                }
                .disabled(model.busy || !model.connected)
            }

            Text("arms: \(model.snap.kickArms) · fires: \(model.snap.kickFires) · sub: \(model.snap.vblretSub)")
                .font(.system(size: 10, design: .monospaced))
                .foregroundStyle(.secondary)
        }
    }

    private var displayCard: some View {
        CardBox(title: model.t("Дисплей (DCN 3.1.2 · RBAMDFramebuffer)", "Display (DCN 3.1.2 · RBAMDFramebuffer)"), icon: "display") {
            VStack(spacing: 7) {
                HStack {
                    Toggle(model.t("Аппаратный курсор DCN", "DCN Hardware Cursor"), isOn: Binding(
                        get: { model.snap.curHwEnable },
                        set: { model.setCursor($0) }
                    ))
                    .font(.system(size: 11.5))
                    .toggleStyle(.switch)
                    .controlSize(.small)
                    Spacer()
                    Text("\(model.snap.curImgW)×\(model.snap.curImgH) · fail \(model.snap.curImgFail)")
                        .font(.system(size: 10, design: .monospaced))
                        .foregroundStyle(.secondary)
                }

                HStack {
                    Toggle("OTG0 VBlank Phase-Lock", isOn: Binding(
                        get: { model.snap.vblLockArmed },
                        set: { model.setVblLock($0) }
                    ))
                    .font(.system(size: 11.5))
                    .toggleStyle(.switch)
                    .controlSize(.small)
                    Spacer()
                    if let pct = model.snap.singleVSyncPct {
                        Text(String(format: "1-VSync %.1f%% · miss %d", pct, model.snap.vblLockMisses))
                            .font(.system(size: 10, design: .monospaced))
                            .foregroundStyle(.secondary)
                    } else {
                        Text("hits \(model.snap.vblLockHits) · miss \(model.snap.vblLockMisses)")
                            .font(.system(size: 10, design: .monospaced))
                            .foregroundStyle(.secondary)
                    }
                }

                HStack {
                    Toggle("2xo Anti-Flicker Hold", isOn: Binding(
                        get: { model.snap.holdEnable },
                        set: { model.setHold($0) }
                    ))
                    .font(.system(size: 11.5))
                    .toggleStyle(.switch)
                    .controlSize(.small)
                    Spacer()
                    Text(String(format: "%.1f FPS", model.snap.ftRateFps))
                        .font(.system(size: 10, design: .monospaced))
                        .foregroundStyle(.secondary)
                }

                if model.snap.dispPwrPm || model.snap.dispPwrArmed {
                    HStack {
                        Toggle(model.t("Сон дисплея (DCN Backlight Off)", "Display Sleep (DCN Backlight Off)"), isOn: Binding(
                            get: { model.snap.dispPwrArmed },
                            set: { model.setDispPowerArmed($0) }
                        ))
                        .font(.system(size: 11.5))
                        .toggleStyle(.switch)
                        .controlSize(.small)
                        Spacer()
                        Text(String(format: "PM %@ · off %d / on %d",
                                    model.snap.dispPwrPm ? "OK" : "—",
                                    model.snap.dispPwrOffs,
                                    model.snap.dispPwrOns))
                            .font(.system(size: 10, design: .monospaced))
                            .foregroundStyle(.secondary)
                    }
                }

                Divider().opacity(0.4)

                HStack(spacing: 6) {
                    Text(model.t("Внешние порты:", "External Ports:"))
                        .font(.system(size: 11)).foregroundStyle(.secondary)
                    Text("HDMI \(model.snap.extHdmi ? "ON" : "—") · DP \(model.snap.extDp ? "ON" : "—")")
                        .font(.system(size: 10.5, weight: .medium, design: .monospaced))
                        .foregroundStyle((model.snap.extHdmi || model.snap.extDp) ? .green : .secondary)
                    if model.snap.extEdidValid && model.snap.extPrefW > 0 {
                        let hz = Double(model.snap.extPrefHzMilli) / 1000.0
                        let lbl = model.snap.extMonitorName.isEmpty
                            ? String(format: "%dx%d@%.0fHz", model.snap.extPrefW, model.snap.extPrefH, hz)
                            : String(format: "%@ (%dx%d@%.0fHz)", model.snap.extMonitorName, model.snap.extPrefW, model.snap.extPrefH, hz)
                        Text(lbl)
                            .font(.system(size: 10, design: .monospaced))
                            .foregroundStyle(.secondary)
                            .lineLimit(1)
                    }
                    Spacer()
                    if model.snap.acpiFadtOk {
                        Text(model.snap.acpiS3Supported ? "ACPI S3" : (model.snap.acpiS0ix ? "S0ix" : "No S3"))
                            .font(.system(size: 9.5, weight: .semibold, design: .monospaced))
                            .padding(.horizontal, 5).padding(.vertical, 1)
                            .background(Color.secondary.opacity(0.14), in: Capsule())
                    }
                    Button(model.t("Опрос", "Probe")) { model.probeExtDisplay() }
                        .controlSize(.mini)
                        .disabled(model.busy || !model.connected)
                }

                if model.snap.hdmiArmed && model.snap.extHdmi {
                    HStack(spacing: 5) {
                        Text("HDMI Pipe 1:")
                            .font(.system(size: 10.5)).foregroundStyle(.secondary)
                        modeChip(model.t("Выкл", "Off"), active: !model.snap.hdmiActive) { model.setHdmiMode(0) }
                        modeChip("1080p", active: model.snap.hdmiActive && model.snap.hdmiMode == 1) { model.setHdmiMode(1) }
                        modeChip(model.t("Зеркало", "Mirror"), active: model.snap.hdmiActive && model.snap.hdmiMode == 2) { model.setHdmiMode(2) }
                        modeChip("4K30", active: model.snap.hdmiActive && model.snap.hdmiMode == 3) { model.setHdmiMode(3) }
                        Spacer()
                        if model.snap.hdmiRefuse != 0 {
                            Text("rc=\(model.snap.hdmiRefuse)/s\(model.snap.hdmiStep)")
                                .font(.system(size: 9.5, design: .monospaced))
                                .foregroundStyle(.orange)
                        }
                    }
                    .disabled(model.busy || !model.connected)
                }
            }
            .disabled(model.busy || !model.connected || !model.snap.fbFound)
        }
    }

    private var appSettingsCard: some View {
        CardBox(title: model.t("Настройки приложения", "App Settings"), icon: "gearshape") {
            HStack(spacing: 6) {
                Text(model.t("Язык / Language:", "Language / Язык:")).font(.system(size: 11)).foregroundStyle(.secondary)
                Picker("", selection: $model.language) {
                    ForEach(AppLanguage.allCases) { lang in Text(lang.chipTitle).tag(lang) }
                }
                .pickerStyle(.segmented)
                .labelsHidden()
            }

            Toggle(model.t("Значок в строке меню (трее)", "Show menu bar icon"), isOn: $model.showMenuBarItem)
                .font(.system(size: 11.5))
                .toggleStyle(.switch)
                .controlSize(.small)

            if model.showMenuBarItem {
                HStack(spacing: 6) {
                    Text(model.t("Текст в трее:", "Menu bar text:")).font(.system(size: 11)).foregroundStyle(.secondary)
                    Picker("", selection: $model.menuBarMode) {
                        ForEach(MenuBarMode.allCases) { m in Text(m.title(isRu: model.isRu)).tag(m) }
                    }
                    .pickerStyle(.segmented)
                    .labelsHidden()
                }

                Toggle(model.t("Клик по трею сразу открывает главное окно", "Menu bar click opens main window"), isOn: $model.trayOpensMainWindow)
                    .font(.system(size: 11.5))
                    .toggleStyle(.switch)
                    .controlSize(.small)
            }

            Toggle(model.t("Запускать при входе в macOS", "Launch at login"), isOn: Binding(
                get: { model.launchAtLogin },
                set: { model.toggleLaunchAtLogin($0) }
            ))
            .font(.system(size: 11.5))
            .toggleStyle(.switch)
            .controlSize(.small)

            Toggle(model.t("Восстанавливать профиль при запуске", "Restore saved profile on launch"), isOn: $model.applyOnLaunch)
                .font(.system(size: 11.5))
                .toggleStyle(.switch)
                .controlSize(.small)
        }
    }
}

// MARK: - Compact Fixed-Size Tray Popover View (Never Overflows Screen)

struct TrayPopoverView: View {
    @ObservedObject var model: GPUModel
    var onOpenMainWindow: () -> Void
    var onQuit: () -> Void

    private var tempColor: Color {
        let t = model.snap.gfxTempC
        if t >= 82 { return .red }
        if t >= 66 { return .orange }
        return .green
    }

    private var badge: (String, Color) {
        if !model.connected { return ("NO DAEMON", .red) }
        if !model.snap.armed { return ("UNARMED", .orange) }
        if model.snap.throttler != 0 {
            let lbl = model.snap.decodedThrottlerLabels.first ?? "THROT"
            return (lbl, model.snap.isThermalThrottled ? .red : .orange)
        }
        return ("METAL 3", .green)
    }

    var body: some View {
        let maxW = model.snap.effectiveStapmOpnW
        let curW = model.snap.effectiveStapmW
        let quickW = Array(Set([25, 35, 45, maxW].filter { $0 <= maxW })).sorted()
        VStack(spacing: 9) {
            // Compact header
            HStack(spacing: 8) {
                Image(systemName: "memorychip.fill")
                    .font(.system(size: 15, weight: .semibold))
                    .foregroundStyle(.orange)
                Text("Radeon 680M")
                    .font(.system(size: 13, weight: .bold))
                Spacer()
                let b = badge
                Text(b.0)
                    .font(.system(size: 9.5, weight: .bold, design: .monospaced))
                    .padding(.horizontal, 6)
                    .padding(.vertical, 2)
                    .background(Capsule().fill(b.1.opacity(0.18)))
                    .foregroundStyle(b.1)
            }

            // Live 4-tile strip
            HStack(spacing: 6) {
                kpiTile("\(model.snap.displayGfxClk)", "MHz", .blue)
                kpiTile(String(format: "%.0f%%", model.snap.gfxActPct), "GPU", .primary)
                kpiTile(String(format: "%.1f°", model.snap.gfxTempC), "Temp", tempColor)
                kpiTile(String(format: "%.1fW", model.snap.apuPowerW), "/\(curW)W", model.snap.isPowerThrottled ? .orange : .primary)
            }

            // Presets
            let wUnit = model.t("Вт", "W")
            HStack(spacing: 6) {
                presetButton(
                    title: model.t("Тихий", "Quiet"), subtitle: "25 \(wUnit)", icon: "leaf.fill", tint: .green,
                    active: model.snap.perfLevel == 2 && model.snap.kickUs == 300
                ) { model.applyPresetQuiet() }
                presetButton(
                    title: model.t("Баланс", "Balanced"), subtitle: "\(min(35, maxW)) \(wUnit)", icon: "scale.3d", tint: .blue,
                    active: model.snap.perfLevel == 0 && model.snap.kickUs == 200
                ) { model.applyPresetBalanced() }
                presetButton(
                    title: model.t("Игры", "Gaming"), subtitle: "\(min(45, maxW)) \(wUnit)", icon: "flame.fill", tint: .orange,
                    active: model.snap.kickUs == 100 && curW >= min(45, maxW) - 2
                ) { model.applyPresetGaming() }
            }
            .disabled(model.busy || !model.connected)

            // Lenovo EC thermal profile strip (shown only when VPC0 DYTC is supported)
            if model.snap.ecSupported {
                VStack(alignment: .leading, spacing: 4) {
                    HStack {
                        Text(model.t("Режим EC (Lenovo Fn+Q)", "EC Mode (Lenovo Fn+Q)"))
                            .font(.system(size: 10, weight: .semibold))
                            .foregroundStyle(.secondary)
                        Spacer()
                        Text(model.snap.ecBadgeLabel)
                            .font(.system(size: 9.5, design: .monospaced))
                            .foregroundStyle(.cyan)
                    }
                    HStack(spacing: 5) {
                        modeChip(model.t("Тихий", "Quiet"), active: model.snap.ecProfile == 1) { model.setEcProfile(1) }
                        modeChip(model.t("Баланс", "Balanced"), active: model.snap.ecProfile == 2) { model.setEcProfile(2) }
                        modeChip(model.t("Произв.", "Perf"), active: model.snap.ecProfile == 3) { model.setEcProfile(3) }
                    }
                }
                .disabled(model.busy || !model.connected)
            }

            // APU Power Limit (STAPM) quick strip
            VStack(alignment: .leading, spacing: 4) {
                HStack {
                    Text(model.t("Лимит APU (STAPM)", "APU Power Limit (STAPM)"))
                        .font(.system(size: 10, weight: .semibold))
                        .foregroundStyle(.secondary)
                    Spacer()
                    Text("\(curW) / \(maxW) \(wUnit)")
                        .font(.system(size: 10, design: .monospaced))
                        .foregroundStyle(.secondary)
                }
                HStack(spacing: 5) {
                    ForEach(quickW, id: \.self) { w in
                        modeChip("\(w)\(wUnit)", active: abs(curW - w) <= 1) { model.setPowerLimit(w) }
                    }
                }
            }
            .disabled(model.busy || !model.connected)

            // SMU profile quick strip
            VStack(alignment: .leading, spacing: 4) {
                Text(model.t("Профиль SMU 13", "SMU 13 Profile"))
                    .font(.system(size: 10, weight: .semibold))
                    .foregroundStyle(.secondary)
                HStack(spacing: 5) {
                    modeChip("Auto", active: model.snap.perfLevel == 0) { model.setPerf(0) }
                    modeChip("High", active: model.snap.perfLevel == 1) { model.setPerf(1) }
                    modeChip("Low", active: model.snap.perfLevel == 2) { model.setPerf(2) }
                }
            }
            .disabled(model.busy || !model.connected)

            // Kick quick strip
            VStack(alignment: .leading, spacing: 4) {
                HStack {
                    Text("Fast Retire Kick")
                        .font(.system(size: 10, weight: .semibold))
                        .foregroundStyle(.secondary)
                    Spacer()
                    Text(model.snap.kickUs > 0 ? "\(model.snap.kickUs) us · \(model.snap.kickBurst)×" : model.t("Выкл", "Off"))
                        .font(.system(size: 10, design: .monospaced))
                        .foregroundStyle(.secondary)
                }
                HStack(spacing: 5) {
                    modeChip(model.t("Выкл", "Off"), active: model.snap.kickUs == 0) { model.setKick(0) }
                    modeChip("100", active: model.snap.kickUs == 100) { model.setKick(100) }
                    modeChip("200", active: model.snap.kickUs == 200) { model.setKick(200) }
                    modeChip("300", active: model.snap.kickUs == 300) { model.setKick(300) }
                }
            }
            .disabled(model.busy || !model.connected)

            Divider()

            HStack(spacing: 8) {
                Button(action: onOpenMainWindow) {
                    Label(model.t("Открыть полное окно", "Open Full Window"), systemImage: "macwindow")
                        .font(.system(size: 11.5, weight: .semibold))
                        .frame(maxWidth: .infinity)
                }
                .buttonStyle(.borderedProminent)
                .controlSize(.regular)

                Button(model.t("Выход", "Quit"), role: .destructive, action: onQuit)
                    .controlSize(.regular)
            }
        }
        .padding(14)
        .frame(width: 344, height: 474, alignment: .top)
    }

    private func kpiTile(_ val: String, _ unit: String, _ color: Color) -> some View {
        VStack(spacing: 2) {
            Text(val)
                .font(.system(size: 15, weight: .bold, design: .rounded))
                .monospacedDigit()
                .foregroundStyle(color)
                .lineLimit(1)
                .minimumScaleFactor(0.8)
            Text(unit)
                .font(.system(size: 9.5))
                .foregroundStyle(.secondary)
        }
        .padding(.vertical, 7)
        .frame(maxWidth: .infinity)
        .background(RoundedRectangle(cornerRadius: 8).fill(Color.primary.opacity(0.05)))
    }
}

// MARK: - AppKit Delegate (Normal App Window + Fixed Optional Tray Popover)

@MainActor
final class AppDelegate: NSObject, NSApplicationDelegate, NSPopoverDelegate, NSWindowDelegate {
    private var statusItem: NSStatusItem?
    private var popover: NSPopover!
    private var mainWindow: NSWindow?
    private let model = GPUModel()
    private let startInTray = CommandLine.arguments.contains("--tray")

    private let popoverSize = NSSize(width: 344, height: 474)

    func applicationDidFinishLaunching(_ notification: Notification) {
        setupMainMenu()

        popover = NSPopover()
        popover.behavior = .transient
        popover.animates = true
        popover.contentSize = popoverSize
        popover.delegate = self

        let trayHost = NSHostingController(rootView: TrayPopoverView(
            model: model,
            onOpenMainWindow: { [weak self] in self?.openMainWindow() },
            onQuit: { NSApp.terminate(nil) }
        ))
        // Critical: stop NSHostingController from dynamically resizing NSPopover,
        // which otherwise shifts the popover upward past the top edge of the screen.
        trayHost.sizingOptions = []
        trayHost.preferredContentSize = popoverSize
        popover.contentViewController = trayHost

        model.onMenuBarUpdate = { [weak self] in self?.updateStatusTitle() }
        model.onMenuBarVisibilityChanged = { [weak self] show in self?.setMenuBarVisible(show) }
        model.onLanguageChanged = { [weak self] in self?.setupMainMenu() }
        model.isAppActive = NSApp.isActive

        setMenuBarVisible(model.showMenuBarItem)

        if !startInTray || !model.showMenuBarItem {
            openMainWindow()
        }
        refreshVisibilityState()
    }

    func applicationDidBecomeActive(_ notification: Notification) {
        model.isAppActive = true
        refreshVisibilityState()
    }

    func applicationDidResignActive(_ notification: Notification) {
        model.isAppActive = false
        refreshVisibilityState()
    }

    func applicationDidHide(_ notification: Notification) {
        refreshVisibilityState()
    }

    func applicationDidUnhide(_ notification: Notification) {
        refreshVisibilityState()
    }

    func applicationShouldHandleReopen(_ sender: NSApplication, hasVisibleWindows flag: Bool) -> Bool {
        openMainWindow()
        return true
    }

    private func refreshVisibilityState() {
        let winVisible: Bool
        if let w = mainWindow, !NSApp.isHidden {
            winVisible = w.isVisible && !w.isMiniaturized && w.occlusionState.contains(.visible)
        } else {
            winVisible = false
        }
        model.isPanelVisible = winVisible || popover.isShown
    }

    private func setupMainMenu() {
        let mainMenu = NSMenu()

        let appItem = NSMenuItem()
        let appMenu = NSMenu(title: "MAC-RDNA2")
        appMenu.addItem(withTitle: model.t("Открыть окно", "Open Window"), action: #selector(menuOpenWindow), keyEquivalent: "o")
        appMenu.addItem(NSMenuItem.separator())
        appMenu.addItem(withTitle: model.t("Скрыть MAC-RDNA2", "Hide MAC-RDNA2"), action: #selector(NSApplication.hide(_:)), keyEquivalent: "h")
        appMenu.addItem(NSMenuItem.separator())
        appMenu.addItem(withTitle: model.t("Завершить MAC-RDNA2", "Quit MAC-RDNA2"), action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")
        appItem.submenu = appMenu
        mainMenu.addItem(appItem)

        let winItem = NSMenuItem()
        let winMenu = NSMenu(title: model.t("Окно", "Window"))
        winMenu.addItem(withTitle: model.t("Закрыть окно", "Close Window"), action: #selector(NSWindow.performClose(_:)), keyEquivalent: "w")
        winMenu.addItem(withTitle: model.t("Свернуть", "Minimize"), action: #selector(NSWindow.performMiniaturize(_:)), keyEquivalent: "m")
        winItem.submenu = winMenu
        mainMenu.addItem(winItem)

        NSApp.mainMenu = mainMenu
    }

    @objc private func menuOpenWindow() {
        openMainWindow()
    }

    private func setMenuBarVisible(_ show: Bool) {
        if show {
            if statusItem == nil {
                let item = NSStatusBar.system.statusItem(withLength: NSStatusItem.variableLength)
                if let btn = item.button {
                    btn.image = NSImage(systemSymbolName: "memorychip", accessibilityDescription: "Radeon 680M")
                    btn.imagePosition = .imageLeading
                    btn.font = NSFont.monospacedDigitSystemFont(ofSize: 12, weight: .medium)
                    btn.action = #selector(onStatusItemClick(_:))
                    btn.target = self
                }
                statusItem = item
                updateStatusTitle()
            }
        } else {
            popover.performClose(nil)
            if let item = statusItem {
                NSStatusBar.system.removeStatusItem(item)
                statusItem = nil
            }
        }
    }

    private func updateStatusTitle() {
        guard let btn = statusItem?.button else { return }
        let newTitle: String
        if !model.connected {
            newTitle = model.menuBarMode == .iconOnly ? "" : " !"
        } else {
            let clk = model.snap.displayGfxClk
            let temp = Int(model.snap.gfxTempC.rounded())
            switch model.menuBarMode {
            case .iconOnly: newTitle = ""
            case .temp:     newTitle = temp > 0 ? " \(temp)°" : ""
            case .clock:    newTitle = clk > 0 ? " \(clk)" : ""
            case .both:
                if clk > 0 && temp > 0 { newTitle = " \(clk)MHz · \(temp)°" }
                else if clk > 0        { newTitle = " \(clk)MHz" }
                else                   { newTitle = "" }
            }
        }
        if btn.title != newTitle {
            btn.title = newTitle
        }
    }

    @objc private func onStatusItemClick(_ sender: Any?) {
        if model.trayOpensMainWindow {
            openMainWindow()
            return
        }
        guard let btn = statusItem?.button else { return }
        if popover.isShown {
            popover.performClose(sender)
        } else {
            popover.contentSize = popoverSize
            popover.show(relativeTo: btn.bounds, of: btn, preferredEdge: .minY)
            NSApp.activate(ignoringOtherApps: true)
            refreshVisibilityState()
        }
    }

    func popoverDidClose(_ notification: Notification) {
        refreshVisibilityState()
    }

    func openMainWindow() {
        popover.performClose(nil)
        if let w = mainWindow {
            w.makeKeyAndOrderFront(nil)
            NSApp.activate(ignoringOtherApps: true)
            refreshVisibilityState()
            return
        }
        let host = NSHostingController(rootView: MainWindowView(model: model))
        let win = NSWindow(contentViewController: host)
        win.title = "MAC-RDNA2 — AMD Radeon 680M"
        win.styleMask = [.titled, .closable, .miniaturizable, .resizable]
        win.setContentSize(NSSize(width: 820, height: 680))
        win.minSize = NSSize(width: 740, height: 540)
        win.center()
        win.isReleasedWhenClosed = false
        win.delegate = self
        win.makeKeyAndOrderFront(nil)
        NSApp.activate(ignoringOtherApps: true)
        mainWindow = win
        refreshVisibilityState()
    }

    func windowWillClose(_ notification: Notification) {
        DispatchQueue.main.async { [weak self] in self?.refreshVisibilityState() }
    }

    func windowDidMiniaturize(_ notification: Notification) {
        refreshVisibilityState()
    }

    func windowDidDeminiaturize(_ notification: Notification) {
        refreshVisibilityState()
    }

    func windowDidChangeOcclusionState(_ notification: Notification) {
        refreshVisibilityState()
    }
}

// MARK: - Entry Point

MainActor.assumeIsolated {
    let app = NSApplication.shared
    app.setActivationPolicy(.regular)
    let delegate = AppDelegate()
    app.delegate = delegate
    app.run()
}
