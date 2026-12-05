# Stage 7A — External HDMI-A & Dual-Display Architecture (DCN 3.1.2)

This document covers the DCN 3.1.2 external HDMI-A output engine implemented and live-tested on silicon in **Stage 7A-1** (verified on LG `webOS TV`) and the exact blueprint for **Stage 7A-2** (independent second macOS extended desktop via a second `IOFramebuffer` port + HDMI Audio).

---

## 1. Stage 7A-1 (Live-Verified Signal + Experimental Desktop Mirror)

**Files:**
- `src/common/rb_hdmi.h` — Freestanding C register map, DMUB VBIOS command builders (`SET_PIXEL_CLOCK` v1.7, `DIGX_ENCODER_CONTROL` v1.5, `DIG1_TRANSMITTER_CONTROL` v1.7), CEA-861 AVI InfoFrame generator, HDMI 2.0 SCDC constants, and Pipe-0 safety guards.
- `src/fbkext/RBAMDFramebufferDMUB.cpp` — Automatic `REGION4` (`0x80000000`, `win 7`) DMCUB inbox selection so UEFI GOP's native DMCUB executes Pipe 1 HDMI commands without flashing external DMCUB firmware.
- `src/fbkext/RBAMDFramebufferHDMI.cpp` — Pipe 1 DCN 3.1.2 bring-up engine, post-transmitter DIO stream connect (`DIG1_BE_CNTL`, `DIG1_CLOCK_PATTERN=0x1F`, `DIG_SYMCLK_FE_ON`, `DIG_START`, `VPG1` SRAM power + AVI InfoFrame), live 60 FPS WindowServer flip mirror (`HUBP0 → HUBP1`), and live hardware cursor mirror (`CUR0 → CUR1`).
- `src/fbkext/RBAMDFramebufferDDC.cpp` — Added `ddcWriteByte()` for HDMI 2.0 SCDC (`I2C 0x54`, reg `0x20 = 0x03`, >= 340 MHz scrambling + 1/4 clock ratio).
- `src/common/rb_board_caps.h` — Dynamic ATOMBIOS v1.4 `DisplayObjectInfo` topology parser so HDMI `PHY` / `HPD` / `DDC` wiring is discovered per board (IdeaPad `UNIPHY_B / PHY1 / HPD1 / DDC2` as fallback).

### Verified Silicon Results (Ryzen 7 7735HS / Radeon 680M / LG `webOS TV`)
- **1080p@60 (`148.5 MHz`) `DPG1` RGB test pattern (`smupoll hdmi test`):** Visually confirmed on external TV (`PHYPLLB_RESYNC=0x103`, `DCCG PCLK=0x80000000`, `DIG1 FE=0x1000001`, `BE=0x10030200`, `BE_EN=0x101`, `DIO_FIFO_ERROR=0`).
- **4K@30 (`297 MHz`) & 4K@60 HDMI 2.0 (`594 MHz`, `SCDC=1`):** Hardware PLL / DIG1 / OTG1 / SCDC I2C (`0x54:0x20=0x03`) lock verified (`RESYNC=0x103`, `DIG1 FE=0x1000001`, `BE_EN=0x101`).
- **Live 1080p@60 Desktop Mirror (`smupoll hdmi mirror`, experimental):** Live macOS desktop pixels (`PIX1=0xd7d0c4c0`, `GSYNC1=0x104104`, `VMFLT=0`, `2,334` live WindowServer flips mirrored) visually rendered on external TV. Latest iteration switches `DPPCLK1` to full `DISPCLK` bypass, updates `HUBPREQ1_BLANK_OFFSET_0` for HDMI blanking, and forces pure 8bpc RGB bypass on `CM1 / MPCC_OGAM1 / FMT1` to fix horizontal underflow wrap and tint observed on the first live desktop run (awaiting visual re-check).
- **Safety note:** Always run `sudo smupoll hdmi off` (confirming `RBFBHdmiActive = No`) before rebooting or shutting down.

### Bring-Up Pipeline (Pipe 1 — Zero Pipe 0 Touches)
1. **Opt-in gate:** Requires `-rbgpufbhdmi` boot-arg + explicit runtime `RBFBExtHdmiMode` (`1..5`, `0` = off). Any attempt to address `crtc=0 / dig=0 / phy=0` returns `RB_HDMI_E_PANEL`.
2. **Power & Clocks:** DMUB `DOMAIN_CONTROL(inst=1, power_gate=0)` → `SET_PIXEL_CLOCK(CRTC2, COMBOPHY_PLL[hdmiPhy], pixclk_khz)`.
3. **Raster & Witness:** `OPP_PIPE1_CONTROL`, `FMT1_BIT_DEPTH_CNTL=0` (8bpc RGB), `OTG1` global sync (`VSTARTUP/VUPDATE/VREADY`), `rb_otgprog_build(1, ...)` (`ODM1 → OPP1`, `VTG1`, `OTG1_MASTER_EN`). Verifies `OTG1_FRAME_COUNT` advances monotonically (`RB_HDMI_E_OTG_STILL` if frozen).
4. **Encoder & Packets:** `DIG1` FE (`src=OTG1`), BE (`DIG[hdmiPhy]`, `HDMI` mode, board `HPD`), `DIG_CLOCK_PATTERN=0x1F`, DMUB `DIGX_ENCODER_CONTROL(STREAM_SETUP)`, `DIG_START` FIFO reset, `DIG1_HDMI_CONTROL` (+ scrambling & 1/4 clock rate if >= 340 MHz), `DIG1_HDMI_VBI_PKT_CNTL` (`NULL + GC + GC_CONT`), `AVMUTE=0`, and CEA-861 AVI InfoFrame via `VPG1`.
5. **HDMI 2.0 SCDC:** For >= 340 MHz (`3840×2160@60`), writes `0x03` to slave `0x54` reg `0x20` over the board's HDMI DDC bus.
6. **Pixel Source:**
   - **Modes `1` (`1080p@60`), `3` (`4K@30`), `4` (`4K@60`):** `DPG1` hardware RGB color squares (isolates PHY/TMDS/SCDC from memory/HUBP).
   - **Modes `2` (`Mirror 1080p@60`), `5` (`Mirror 4K@30`):** Clones `HUBP0` VM system aperture (`DCN_VM_SYSTEM_APERTURE_LOW/HIGH_ADDR`), `DCN_VM_MX_L1_TLB_CNTL`, `VMID_SETTINGS_0`, RQ/DLG/TTU/SRAM registers, `HUBP_VTG_SEL = 1` (VTG1), `DPP1` (`CNVC1` pixel format + `DSCL1` 1:1 bypass + `CM1`), `MPCC1` (`SEG3 0x9000`, `UPDATE_LOCK_SEL=1`, unity `GLOBAL_GAIN=0xFF`, `TOP_GAIN=0x1F000`, `MPC_OUT1_MUX=1`), and `CUR1`. Zero-allocation hot-path hooks in `RBAMDFramebufferHUBP.cpp` and `RBAMDFramebufferCursor.cpp` mirror every WindowServer flip and cursor move at 60 FPS.
7. **PHY Enable:** DMUB `DIG1_TRANSMITTER_CONTROL(phy=hdmiPhy, action=ENABLE, digmode=HDMI, lanes=4)` + `DIG_BE_EN_CNTL`.

### Live Verification Sequence (First Test on LG `webOS TV`)
```sh
sudo sh tools/stage_v150.sh --with-efi /dev/disk3s1 --enable-hdmi
# After reboot:
smupoll board                  # Verify ATOMBIOS topology & board capabilities
smupoll ext                    # Confirm HDMI HPD=CONNECTED & LG EDID 3840x2160@60
sudo smupoll hdmi test         # Mode 1: 1080p@60 DPG1 color squares on TV
sudo smupoll hdmi mirror       # Mode 2: Live 60 FPS desktop + cursor mirror on TV
sudo smupoll hdmi 4k30         # Mode 3: 3840x2160@30 DPG1 (297 MHz)
sudo smupoll hdmi 4k60         # Mode 4: 3840x2160@60 DPG1 (594 MHz + SCDC)
sudo smupoll hdmi off          # Clean teardown & DOMAIN1 re-gate
```

---

## 2. Stage 7A-2 Blueprint — Independent Extended Display & HDMI Audio

Once Stage 7A-1 confirms clean TMDS lock, AVI InfoFrame recognition, and `HUBP1` VRAM scanout on real hardware, Stage 7A-2 upgrades Pipe 1 from hardware mirror to a **native second macOS display** visible in *System Settings → Displays*:

### A. Multi-Port `IOFramebuffer` Architecture
1. **Shared DCN Controller Object (`RBAMDDisplayController`):**
   - Owns the single BAR5 `IOMemoryMap` (`512 KB`), `IOLock` for non-hot-path register sequences (DMUB inbox, DDC I2C, HPD), and shared board topology from `RembrandtGPUPeer`.
   - Publishes two `IOFramebuffer` child nubs (`port 0`: eDP internal panel; `port 1`: external HDMI-A) via `IOFramebuffer` matching with distinct `IOFBDependentIndex` (`0` and `1`).
2. **Port 1 `RBAMDFramebuffer` Instance (`pipeIndex = 1`):**
   - Reports real EDID read via `RBAMDFramebufferDDC` (`doI2CRequest` / `getDDCBlock`) so macOS automatically recognizes `"webOS TV"` and populates HiDPI / 1080p / 4K modes.
   - Connects its `setDisplayMode()` to `hdmiEnable()` using `rb_hdmi_mode_from_edid()` for arbitrary sink timings.
   - Receives independent VRAM scanout buffers from `AMDRadeonX6000Framebuffer` / `WindowServer` via `IOFBSetAperture` + `HUBPREQ1_PRI_ADDR_LO/HI` (each port owns its own `HUBP[pipeIndex]`, `CUR[pipeIndex]`, and VBL timer/interrupt).
   - Delivers HPD hotplug connect/disconnect notifications via `deliverFramebufferNotification(kIOFBNotifyConnectChange)` when `HPD[hdmiHpd]` changes state.
3. **AGDC Multi-Display Port Mapping (`RembrandtGPUPeer`):**
   - Extend `agdc_logical_out` / `AGDCGetPortDisplayInfo` to report `2` active display links (`link 0 = eDP`, `link 1 = HDMI-A`) when `RBFBExtHdmiConnected == 1`, binding `AGDC` port 1 to the Port 1 `IOFramebuffer` ID so Metal/WindowServer allocates a dedicated tiled swapchain for the external display.

### B. HDMI Digital Audio (`AFMT1` + `AZALIA`)
1. `DIG1_AFMT_CNTL` already enables `AFMT_AUDIO_CLOCK_EN` for AVI InfoFrames.
2. Bind AMD Azalia HDA audio endpoint (`0x1002:0x1640`, already visible on PCI bus `03:00.1`) stream `AZF0ENDPOINT1` → `AFMT1` (`DIG1_AFMT_AUDIO_SRC_CONTROL`), enable `HDMI_AUDIO_PACKET_CONTROL`, `HDMI_ACR_PACKET_CONTROL` (`AUTO_SEND=1`), and transmit CEA-861 Audio InfoFrame (`0x84`) in `DIG1_HDMI_INFOFRAME_CONTROL0` so macOS outputs 48 kHz LPCM stereo/surround directly to the TV alongside video.
