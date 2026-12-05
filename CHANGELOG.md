# Changelog — MAC-RDNA2

Все заметные изменения, улучшения и живые результаты тестирования на реальном железе (AMD Ryzen 7 7735HS · Radeon 680M `1002:1681` · macOS 26.7.3 Tahoe).

---

## v1.5.0

### Что нового и улучшено (RU)

- **Внешний HDMI-A конвейер DCN 3.1.2 (Этап 7A — opt-in `-rbgpufbhdmi`, экспериментальный вывод рабочего стола):**
  - Реализован полный стек вывода на второй конвейер **Pipe 1 / OTG1 / DIG1 / UNIPHY_B (`PHY 1`)** (`src/common/rb_hdmi.h`, `src/fbkext/RBAMDFramebufferHDMI.cpp`, `src/fbkext/RBAMDFramebufferDDC.cpp`) со строгим отказом при попытке затронуть встроенный экран eDP (`Pipe 0`).
  - В `RBAMDFramebufferDMUB.cpp` добавлен автоматический выбор **`REGION4` (`0x80000000`, `win 7`)** для DMCUB `INBOX1`: штатный DMCUB из UEFI GOP самостоятельно исполняет `DOMAIN_CONTROL`, `SET_PIXEL_CLOCK`, `DIGX_ENCODER_CONTROL` и `DIG1_TRANSMITTER_CONTROL` без внешней перепрошивки DMCUB.
  - Реализовано повторное подключение DIO-потока после `DIG1_TRANSMITTER_CONTROL` (`DIG1_BE_CNTL`, `DIG1_CLOCK_PATTERN = 0x1F`, ожидание `DIG_SYMCLK_FE_ON`, сброс FIFO `DIG_START`, питание `VPG1` SRAM + CEA-861 AVI InfoFrame), а также запись **HDMI 2.0 SCDC** по I2C (`0x54:0x20 = 0x03`, >= 340 МГц).
  - **Живые результаты на реальном телевизоре (LG `webOS TV`, `3840×2160 @ 60 Hz`):**
    - **1080p@60 (`148.5 МГц`) `DPG1` тестовый паттерн (`smupoll hdmi test`):** визуально подтверждён на экране ТВ (`RESYNC = 0x103`, `DCCG PCLK = 0x80000000`, `DIG1 FE = 0x1000001`, `BE = 0x10030200`, `BE_EN = 0x101`, `DIO_FIFO_ERROR = 0`).
    - **4K@30 (`297 МГц`) и 4K@60 HDMI 2.0 (`594 МГц`, `SCDC = 1`):** подтверждён аппаратный захват PLL / DIG1 / OTG1 / SCDC I2C (`smupoll hdmi 4k30` / `4k60`).
    - **Живое зеркалирование рабочего стола (`smupoll hdmi mirror`, экспериментально):** живой рабочий стол macOS уже выводится на внешний экран по `HUBP1 → DPP1 → MPCC1 → OPP1 → ODM1 → OTG1` (`2334` живых flip'а WindowServer, `PIX1 = 0xd7d0c4c0`, `GSYNC1 = 0x104104`, `VMFLT = 0`); добавлены исправления под underflow/сдвиг и оттенок (`DPPCLK1` без делителя DTO на полном `DISPCLK`, HDMI-тайминг `HUBPREQ1_BLANK_OFFSET_0`, чистый 8bpc RGB bypass на `CM1 / MPCC_OGAM1 / FMT1`, ожидает финальной визуальной проверки).
    - *Важно:* перед перезагрузкой обязательно выключать HDMI командой `sudo smupoll hdmi off` (`RBFBHdmiActive = No`).
- **VCN 3.1.1 Pro — 10-bit HDR, Zero-Copy Metal и Multi-Stream 4K (Этап 7B — подтверждено на железе):**
  - Новый бенчмарк `tools/vcnbench.m` (`make vcnbench`) с живой проверкой на Radeon 680M (`0` `gpuRestart`, `vmf_status = 0`, возврат в DPG-сон `0x901`):
    - **HEVC Main10 10-bit (`P010`) HDR HW Decode:** **175.7 fps** (1080p) / **93.7 fps** (4K)
    - **Zero-Copy `CVMetalTextureCache` (VCN → Metal 3):** **223 fps** (1080p) / **117 fps** (4K)
    - **4× параллельных потока 4K H.264 HW Decode:** **164.2 агрегированных fps** одновременно
  - В `MAC-RDNA2.app` добавлен переключатель пользовательских настроек **AppleGVA** (`gvaForceAMD*`) в один клик.
- **3D / Игры и умный адаптивный Auto-Boost (Этап 7C — подтверждено на железе):**
  - Реализован **Smart Auto-Boost** (`src/common/rb_autoboost.h`, `macrdna2-daemon`, `MAC-RDNA2.app`): автоматический разгон `GFXCLK` и STAPM/PPT под 3D-нагрузкой с гистерезисом, температурным предохранителем, ограничением OPN (`<= 54 Вт`) и автоматической уступкой при воспроизведении видео VCN и во время Display Sleep.
  - Добавлены инструменты верификации 3D-стека: `tools/mtlfmtbench.m` (`make mtlfmtbench` — Metal 3 тайлинг форматов и масштабирование GTT 4–5 ГБ) и `tools/glbench.m` (`make glbench` — OpenGL 4.1 3D FBO + `MSAA 4x`).
- **Мультиплатная переносимость через ATOMBIOS v1.4 (Этап 7D — подтверждено на железе):**
  - Реализован динамический парсер **`ATOMBIOS v1.4 DisplayObjectInfo`** (`src/common/rb_board_caps.h`): автоматически определяет привязку `PHY / HPD / DDC / AUX` и поддержку HDMI 2.0 6 Gbps для разных ноутбуков и мини-ПК на Rembrandt (с fallback на Lenovo IdeaPad).
  - `RembrandtGPUPeer` публикует топологию платы в `IORegistry`, а `RBAMDFramebufferDDC` и `RBAMDFramebufferHDMI` используют её динамически.
  - Новые команды `smupoll board`, `smupoll hdmi`, скрипт установки `tools/stage_v150.sh`, обновлённое приложение **`MAC-RDNA2.app` v1.5.0** и новые unit-тесты `make hosttest` (`autoboost_test`, `hdmi_test`, `board_caps_test`).

### What's New & Improved (EN)

- **DCN 3.1.2 External HDMI-A Output Engine (Stage 7A — opt-in `-rbgpufbhdmi`, experimental desktop mirror):**
  - Full Pipe 1 / OTG1 / DIG1 / UNIPHY_B (`PHY 1`) bring-up engine (`src/common/rb_hdmi.h`, `src/fbkext/RBAMDFramebufferHDMI.cpp`, `src/fbkext/RBAMDFramebufferDDC.cpp`) with strict Pipe 0 (eDP panel) protection guards.
  - Automatic DMCUB `INBOX1` `REGION4` (`0x80000000`, `win 7`) selection in `RBAMDFramebufferDMUB.cpp` — UEFI GOP's native DMCUB executes Pipe 1 HDMI commands with zero external DMCUB flashing.
  - Post-transmitter DIO stream connect (`DIG1_BE_CNTL`, `DIG1_CLOCK_PATTERN=0x1F`, `DIG_SYMCLK_FE_ON`, `DIG_START`, `VPG1` SRAM power + CEA-861 AVI InfoFrame) and HDMI 2.0 SCDC I2C write (`0x54:0x20=0x03`, >= 340 MHz).
  - **Live Silicon Results (LG `webOS TV` `3840×2160 @ 60 Hz`):**
    - **1080p@60 `DPG1` RGB test pattern (`smupoll hdmi test`):** visually confirmed on TV (`RESYNC=0x103`, `DIG1 FE=0x1000001`, `BE=0x10030200`, `BE_EN=0x101`, `DIO_FIFO_ERROR=0`).
    - **4K@30 (`297 MHz`) & 4K@60 HDMI 2.0 (`594 MHz`, `SCDC=1`):** hardware PLL/DIG/OTG/SCDC lock verified.
    - **Live 1080p@60 Desktop Mirror (`smupoll hdmi mirror`, experimental):** live macOS desktop rendered on external TV (`2,334` live WindowServer flips, `PIX1=0xd7d0c4c0`, `GSYNC1=0x104104`, `VMFLT=0`); includes full-speed `DPPCLK1` bypass, HDMI `HUBPREQ1_BLANK_OFFSET_0`, and pure 8bpc RGB bypass on `CM1 / MPCC_OGAM1 / FMT1` to eliminate underflow shift/tint seen in initial test (awaiting final visual check).
    - *Note:* always run `sudo smupoll hdmi off` (`RBFBHdmiActive = No`) before reboot/shutdown.
- **VCN 3.1.1 Pro — 10-bit HDR, Zero-Copy Metal & Multi-Stream 4K (Stage 7B — live-verified):**
  - New `tools/vcnbench.m` (`make vcnbench`): **HEVC Main10 (`P010`) HDR HW Decode** **175.7 fps** (1080p) / **93.7 fps** (4K), **Zero-Copy `CVMetalTextureCache`** **223 fps** (1080p) / **117 fps** (4K), **4× Concurrent 4K H.264 HW Decode** **164.2 aggregate fps**, plus one-click **AppleGVA** toggle in `MAC-RDNA2.app`.
- **3D / Gaming & Smart Load-Adaptive Auto-Boost (Stage 7C — live-verified):**
  - **Smart Auto-Boost** (`src/common/rb_autoboost.h`, `macrdna2-daemon`, `MAC-RDNA2.app`) with hysteresis, OPN clamp (`<= 54 W`), thermal backoff, and automatic VCN / Display Sleep yield, plus `tools/mtlfmtbench.m` and `tools/glbench.m`.
- **Multi-Board ATOMBIOS v1.4 Topology Portability (Stage 7D — live-verified):**
  - Dynamic `DisplayObjectInfo` parser (`src/common/rb_board_caps.h`) feeding `RembrandtGPUPeer` → `RBAMDFramebufferDDC/HDMI`, new `smupoll board` / `smupoll hdmi`, `MAC-RDNA2.app` v1.5.0, `tools/stage_v150.sh`, and expanded `make hosttest` (`autoboost_test`, `hdmi_test`, `board_caps_test`).

---

## v1.4.0

### Что нового и улучшено (RU)

- **Аппаратное декодирование и кодирование видео VCN 3.1.1 (Этап 6C — включено по умолчанию, opt-out `-rbgpunovcn`):**
  - Встроен микрокод `yellow_carp_vcn.bin` (загружается через PSP 13 TMR, питание управляется SMU 13 с возвратом VCN0 в DPG-сон `mmUVD_POWER_STATUS = 0x901` при простое).
  - Реализован ремаппинг **MMHUB 2.4** (`mmhub_2_3_0`, `BASE_IDX 1 = 0x1A000`, `src/common/rb_mmhub23.h`) и зеркалирование `MMVM_CONTEXT0_PAGE_TABLE_BASE_ADDR` (`+vram_base_offset`), апертур `AGP/SYSTEM_APERTURE` и сброса L1/L2 TLB, устранившее MMHUB VM-фолты `VCN0` на `VMID 0`.
  - Реализованы патч `fw_shared` для APU SMU 13 (`AMDGPU_VCN_SMU_VERSION_INFO_FLAG`, `smu_interface_type = APU`), подмена `device-id` (`0x73ff`) в `AMDAccelVideoContext::getHWInfo` и синтетический ответ `sendPMCommand` (`rb_vcn31_pm_reply`) для `AMDRadeonVADriver2` при работе с `RBAMDFramebuffer.kext`.
  - **Живые результаты VideoToolbox (0 `gpuRestart`, `vmf_status = 0`, `avg_luma_err <= 0.07`):**
    - **H.264 HW Decode 1080p:** **184.6 – 213.2 fps** (`avg_luma_err = 0.02`)
    - **HEVC HW Decode 1080p:** **178.0 – 194.2 fps** (`avg_luma_err = 0.00`, бит-в-бит)
    - **H.264 HW Decode 4K (3840×2160):** **129.9 – 149.6 fps** (`avg_luma_err = 0.07`)
    - **HEVC HW Decode 4K (3840×2160):** **90.9 – 96.3 fps** (`avg_luma_err = 0.00`, бит-в-бит)
    - **H.264 HW Encode 1080p:** **83.6 – 84.5 fps** (HW→HW round-trip `avg_luma_err = 0.05`)
    - **H.264 HW Encode 4K (3840×2160):** **26.4 – 26.7 fps** (HW→HW round-trip `avg_luma_err = 0.00`)
- **Автоприменение GC 10.3.3 3D Clock Gating при загрузке (Этап 5D — включено по умолчанию, opt-out `-rbgpunogcpm`):**
  - При старте GPU автоматически выставляется безопасный профиль `RLC_CGCG_CGLS_CTRL_3D = 0x0000363f` (при неприкосновенном `RLC_CGCG_CGLS_CTRL = 0x0`), снижающий потребление APU в простое до `~8.7 Вт` без потери производительности в 3D.
  - `MAC-RDNA2.app` сохраняет и восстанавливает выбранный PM-профиль (`savedPmMode`).
- **Определение внешнего HDMI / USB-C DP и чтение EDID по аппаратному DDC2 (Этап 6B):**
  - В `RBAMDFramebuffer.kext` (`src/common/rb_ddc.h`, `src/fbkext/RBAMDFramebufferDDC.cpp`) добавлен опрос HPD1 (HDMI-A) / HPD2 (USB-C DP) и аппаратный DCN 3.1.2 HW I2C / DDC2 ридер 128-байтного EDID с парсингом производителя, названия монитора и нативного режима (подтверждено на LG `webOS TV` `3840×2160 @ 60.000 Hz`).
  - Добавлены вывод в `smupoll ext` и панель внешних портов в `MAC-RDNA2.app`.
- **Зонд ACPI S3/S0ix и Deep Display Sleep (Этап 6D):**
  - В ядре добавлена автоматическая проверка таблиц `FACP`/`DSDT` (`src/common/rb_acpi_s3.h`) для честного определения S3 vs Modern Standby (`LOW_POWER_S0_IDLE = 1`), обработчик восстановления настроек после пробуждения (`registerPrioritySleepWakeInterest`) и опциональный флаг `-rbgpus3` для плат с аппаратным S3.
  - В `macrdna2-daemon` добавлен **Deep Display Sleep**: при выключении экрана автоматически ограничивает `GFXCLK` до `200..400 MHz`, а при пробуждении мгновенно возвращает исходный диапазон (исправлено чтение `smu_gfx_hard_min` / `smu_gfx_soft_max`).
- **`MAC-RDNA2.app` v1.4.0 и `smupoll`:**
  - Новые команды `smupoll ext`, `smupoll acpi`, расширенная диагностика `smupoll vcn` (состояние колец VCN0, doorbell, `sendPMCommand`, `fw_shared`, MMHUB 2.4 PTB).
  - В `MAC-RDNA2.app` добавлены индикатор аппаратного статуса `VCN 3.1.1 (H.264/HEVC HW)`, панель внешних портов HDMI/DP + EDID и бейдж режима сна `ACPI S3 / S0ix`.
  - Расширен набор unit-тестов `make hosttest` (`mmhub23_test`, `ddc_test`, `acpi_s3_test`, тесты `rb_vcn31_pm_reply`).

### What's New & Improved (EN)

- **VCN 3.1.1 Hardware Video Decode & Encode (Stage 6C — default-on, opt-out `-rbgpunovcn`):**
  - Embeds `yellow_carp_vcn.bin` (PSP 13 TMR authenticated, SMU 13 power managed with automatic DPG idle sleep `mmUVD_POWER_STATUS = 0x901`).
  - Implements **MMHUB 2.4** (`mmhub_2_3_0`, `BASE_IDX 1 = 0x1A000`, `src/common/rb_mmhub23.h`) register remapping and mirrors `MMVM_CONTEXT0_PAGE_TABLE_BASE_ADDR` (`+vram_base_offset`), `AGP/SYSTEM_APERTURE`, and L1/L2 TLB invalidation, resolving `VCN0` VMID 0 MMHUB faults.
  - Patches VCN 3.1.1 APU `fw_shared` (`AMDGPU_VCN_SMU_VERSION_INFO_FLAG`, `smu_interface_type = APU`), spoofs `AMDAccelVideoContext::getHWInfo` device ID to `0x73ff`, and provides synthetic `sendPMCommand` replies (`rb_vcn31_pm_reply`) for `AMDRadeonVADriver2` alongside `RBAMDFramebuffer.kext`.
  - **Live VideoToolbox Benchmarks (0 `gpuRestart`, `vmf_status = 0`, `avg_luma_err <= 0.07`):**
    - **H.264 HW Decode:** 1080p **184.6–213.2 fps**, 4K **129.9–149.6 fps**
    - **HEVC HW Decode:** 1080p **178.0–194.2 fps** (bit-exact `0.00`), 4K **90.9–96.3 fps** (bit-exact `0.00`)
    - **H.264 HW Encode:** 1080p **83.6–84.5 fps** (`0.05` RT err), 4K **26.4–26.7 fps** (`0.00` RT err)
- **Boot-Time GC 10.3.3 3D Clock Gating (Stage 5D — default-on, opt-out `-rbgpunogcpm`):** Automatically applies safe `RLC_CGCG_CGLS_CTRL_3D = 0x0000363f` (`RLC_CGCG_CGLS_CTRL = 0x0` untouched) at boot and persists PM mode in `MAC-RDNA2.app`.
- **DCN 3.1.2 External HDMI/DP HPD + HW DDC2 EDID Reader (Stage 6B):** Live HPD1/HPD2 detection and 128-byte DDC2 EDID parsing in `RBAMDFramebuffer.kext`, `smupoll ext`, and `MAC-RDNA2.app` (verified on LG `webOS TV` `3840×2160 @ 60 Hz`).
- **ACPI S3/S0ix Hardware Probe & Deep Display Sleep (Stage 6D):** Automatic `FACP`/`DSDT` S3 vs S0ix detection, wake restoration hook, opt-in `-rbgpus3`, plus `macrdna2-daemon` GFXCLK capping (`200..400 MHz`) while display is off with automatic restore on wake.
- **`MAC-RDNA2.app` v1.4.0, `smupoll` & `hosttest`:** Live VCN HW badge, external display/EDID panel, ACPI sleep badge, extended `smupoll vcn/ext/acpi`, and new unit tests (`mmhub23`, `ddc`, `acpi_s3`, `rb_vcn31_pm_reply`).

---

## v1.3.0

- **Lenovo EC `VPC0/DYTC` (программный `Fn+Q`):** переключение профилей Quiet / Balanced / Performance и режимов батареи `GBMD/SBMC` (Battery Conservation 60–80%, Rapid Charge).
- **Безопасный GC 10.3.3 Idle Clock Gating (`MGCG/FGCG/MGLS + 3D CGCG/CGLS`):** снижение `VDDGFX` в простое до `794 mV` (`~6.2 W` APU / `7.7 W` Socket).
- **Настоящий сон дисплея (Display Sleep):** 3-ступенчатая таблица IOPM + выключение ШИМ/BLON без сброса `PANEL_DIGON` и `OTG0` (`< 20 ms` пробуждение).
- **Мультиязычное приложение `MAC-RDNA2.app` v1.3.0 (RU/EN)** с демоном `macrdna2-daemon` и расшифровкой `ThrottlerStatus`.

---

## v1.2.0

- **Нативный `64KB_R_X + DCC` в Metal и OpenGL + фильтр AddrLib2 для Depth/Stencil/MSAA**, синхронизация `SDMA 5.2.3 = 0x242`, 17/18 регистров `GC 10.3.3 Golden Settings`.
- **Управление лимитами мощности APU STAPM/PPT (`15..54 Вт`, `Tctl <= 95°C`)** через PMF / MP1 / PSMU.
- **Metal Fast Retire Kick (`0.235 ms`)**, аппаратный курсор DCN 3.1.2 (`CUR0`) и `OTG0 VBlank Phase-Lock` (`99.97%` 1-VSync).
