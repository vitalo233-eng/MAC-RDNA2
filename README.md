<p align="center">
  <img src="assets/brand/mac-rdna2-hero.jpg" alt="MAC-RDNA2 — AMD Radeon 680M RDNA 2 Driver for macOS" width="840">
</p>

<h1 align="center">MAC-RDNA2</h1>

<p align="center">
  <b>Высокопроизводительный графический драйвер и центр управления для AMD Radeon 680M / 660M (RDNA 2 · Rembrandt · <code>1002:1681</code>) в macOS.</b><br>
  High-performance macOS GPU driver (<code>RembrandtGPU.kext</code> + <code>RBAMDFramebuffer.kext</code>) and native desktop/tray control center (<code>MAC-RDNA2.app</code> v1.5.0) for AMD RDNA 2 Rembrandt APUs.
</p>

<p align="center">
  <img alt="Build Status" src="https://github.com/vitalo233-eng/MAC-RDNA2/actions/workflows/build.yml/badge.svg">
  <img alt="macOS Sequoia and Tahoe" src="https://img.shields.io/badge/macOS-Sequoia%2015%20%7C%20Tahoe%2026-0B0D12?logo=apple&logoColor=white">
  <img alt="Rembrandt 1002:1681" src="https://img.shields.io/badge/GPU-Radeon%20680M%2F660M%20(1002%3A1681)-E0242B?logo=amd&logoColor=white">
  <img alt="Metal 3 + 64KB_R_X + DCC" src="https://img.shields.io/badge/Metal%203-64KB__R__X%20%2B%20DCC-00A86B">
  <img alt="OpenGL Native 64KB_R_X" src="https://img.shields.io/badge/OpenGL-Native%2064KB__R__X-FF6B35">
  <img alt="VCN 3.1.1 H.264/HEVC HW" src="https://img.shields.io/badge/VCN%203.1.1-H.264%2FHEVC%20HW-8A2BE2">
  <img alt="OpenCore" src="https://img.shields.io/badge/boot-OpenCore-7C5CFF">
  <img alt="License MIT" src="https://img.shields.io/badge/license-MIT-blue">
</p>

---

## Статус поддержки / Feature Support Matrix

Сводная таблица состояния всех подсистем (проверено на реальном оборудовании: **Lenovo IdeaPad, Ryzen 7 7735HS, Radeon 680M `1002:1681`, macOS 26.7.3 Tahoe**):

| Подсистема / Feature | Статус | Подробности / Details |
| :--- | :---: | :--- |
| **Metal 3 (`64KB_R_X + DCC`) & Fast Retire Kick** | ✅ Работает | До **4.57×** быстрее чтение текстур, **+46.5% FPS**, `0.235 ms` latency, `160/160` побитовых тестов (`0` ошибок на >100 млн пикселей) |
| **OpenGL (`64KB_R_X + DCC` + фильтр Depth/MSAA)** | ✅ Работает | **+23.7% FPS** (`342.5 FPS`), нативный 3D-тайлинг без `GL_OUT_OF_MEMORY` (Unity / Steam) |
| **VCN 3.1.1 HW Decode (H.264, HEVC 8-bit & Main10 10-bit HDR, 4×4K)** | ✅ Работает | Включено по умолчанию (`MMHUB 2.4` + `yellow_carp_vcn.bin`): до **213 fps** 1080p / **149 fps** 4K H.264, **194 fps** 1080p / **96 fps** 4K HEVC, **175.7 / 93.7 fps** HEVC Main10 (`P010`), **223 / 117 fps** Zero-Copy Metal, **164.2 fps** (4× 4K одновременно) |
| **VCN 3.1.1 HW Encode (H.264, 1080p / 4K)** | ✅ Работает | До **84.5 fps** 1080p и **26.7 fps** 4K (`UsingHW=YES`, побитовый HW→HW round-trip `avg_luma_err = 0.00–0.05`) |
| **Встроенный дисплей eDP (DCN 3.1.2 `RBAMDFramebuffer`)** | ✅ Работает | Яркость, HiDPI, аппаратный курсор `CUR0`, `OTG0 VBlank Phase-Lock` (**99.97%** 1-VSync, `0` промахов) |
| **Сон дисплея (True Display Sleep + Deep Display Sleep)** | ✅ Работает | 3-ступенчатый IOPM, выключение `BL_PWM + BLON` без сброса `DIGON/OTG0` (`< 20 ms` пробуждение) + авто-ограничение `GFXCLK 200..400 MHz` при погашенном экране |
| **SMU 13, Smart Auto-Boost, STAPM/PPT и GC 3D Clock Gating** | ✅ Работает | Живая телеметрия, лимиты `15..54 Вт` (PMF/MP1/PSMU), адаптивный **Smart Auto-Boost** (`rb_autoboost.h`), автоприменение `RLC_CGCG_CGLS_CTRL_3D = 0x363f` при старте (`~6.2–8.7 Вт` в простое) |
| **Мультиплатная переносимость (`ATOMBIOS v1.4 DisplayObjectInfo`)** | ✅ Работает | Динамический разбор топологии `PHY/HPD/DDC/AUX` и HDMI 2.0 6 Gbps для разных плат Rembrandt (`rb_board_caps.h`, `smupoll board`) |
| **Lenovo EC (`VPC0/DYTC` Fn+Q + `GBMD/SBMC` батарея)** | ✅ Работает | Профили Quiet / Balanced / Performance + Battery Conservation (60–80%) и Rapid Charge |
| **Внешние порты HDMI / USB-C DP — HPD и чтение EDID (DDC2)** | ✅ Работает | Живой опрос `HPD1/HPD2` и аппаратное чтение 128-байтного EDID по DCN 3.1.2 DDC2 (проверено на LG `webOS TV 3840×2160 @ 60 Hz`) |
| **Внешний HDMI-A (Pipe 1 / DIG1 / PHY B, opt-in `-rbgpufbhdmi`)** | 🔧 Экспериментально | **1080p@60 `DPG1` паттерн** визуально подтверждён на LG TV; аппаратный захват **4K@30 / 4K@60 HDMI 2.0 (`SCDC=1`)** подтверждён; живой **desktop mirror** (`HUBP1→OTG1`, 2334 flip'а) уже выводит картинку, продолжается полировка (расширенный рабочий стол — план v1.6) |
| **Приложение `MAC-RDNA2.app` v1.5.0 + `macrdna2-daemon` + `smupoll`** | ✅ Работает | RU/EN интерфейс, трей, Smart Auto-Boost, переключатель AppleGVA, панель HDMI / EDID / Board / ACPI S3-S0ix |
| **VCN 3.1.1 HEVC HW Encode на T2 SMBIOS (`iMac20,1`)** | 🔧 Частично | Акселератор публикует `IOGVAHEVCEncode = 1`, однако на SMBIOS с чипом T2 (`iMac20,1`) VideoToolbox перенаправляет `hevc.gva` на T2 (`-12903`); на T2-less SMBIOS (`MacPro7,1`) ограничение отсутствует |
| **Аппаратное декодирование VP9 / AV1** | ❌ Нет | Отсутствует нативная поддержка в `AMDRadeonVADriver2` (macOS использует программный декодер) |
| **Глубокий системный сон S3 на ноутбуках с S0ix-only BIOS** | ❌ Ограничение BIOS | При `FACP LOW_POWER_S0_IDLE = 1` платформа не поддерживает ACPI S3 (компенсируется True Display Sleep + Deep Display Sleep). На платах с реальным S3 доступен опциональный флаг `-rbgpus3` |
| **Стоковый Apple DAL (`AMDRadeonX6000Framebuffer`)** | ❌ Несовместим | Рассчитан на DCN 3.0.2 (Navi 21), полностью заменён собственным `RBAMDFramebuffer.kext` для DCN 3.1.2 |

> Подробный список изменений по версиям см. в [`CHANGELOG.md`](CHANGELOG.md) и во вкладке **[Releases](https://github.com/vitalo233-eng/MAC-RDNA2/releases)**.

---

## Измеренная производительность / Measured Performance

<p align="center">
  <img src="assets/charts/benchmarks.svg" alt="MAC-RDNA2 Benchmarks on AMD Radeon 680M" width="860">
</p>

Все замеры выполнены на реальном оборудовании (**Lenovo IdeaPad, AMD Ryzen 7 7735HS, Radeon 680M 12 CU / 6 WGP, DDR5-4800, macOS 26.7.3 Tahoe**) с побитовой валидацией каждого графического и видеоконвейера (`0` `gpuRestart`, `vmf_status = 0`).

| Тест / Сценарий | Базовый `LINEAR/NOX` / SW | **MAC-RDNA2 v1.5.0** | Результат |
| :--- | ---: | ---: | ---: |
| Metal: транспонированное чтение текстуры `2048×2048` | `16.70 ms` (`8.0 GB/s`) | **`3.65 ms` (`36.8 GB/s`)** | **4.57× быстрее** |
| Metal: 16 слоёв 4-tap текстурированного блендинга (`1920×1200`) | `145.7 FPS` | **`213.4 FPS`** | **+46.5% FPS** |
| Metal: рендер-таргет RT1 → чтение RT2 с аппаратным DCC | `204.0 FPS` | **`280.5 FPS`** | **+37.5% FPS** |
| Metal: 32-слойный ROP-блендинг с DCC | базовая | ускорена | **+9.0% FPS** |
| OpenGL: 16 слоёв 4-tap rotated blend (`1920×1200`) | `276.9 FPS` | **`342.5 FPS`** | **+23.7% FPS** |
| Metal: задержка одиночного `MTLCommandBuffer` (`Fast Retire Kick 100 us`) | ~`16.6 ms` | **`0.235 ms`** (`12 822 buf/s`) | **~70× ниже** |
| VCN 3.1.1: **H.264 HW Decode** `1920×1080` / `3840×2160` 4K | CPU | **`213.2 fps`** / **`149.6 fps`** | `UsingHW=YES`, err `0.02–0.07` |
| VCN 3.1.1: **HEVC HW Decode** `1920×1080` / `3840×2160` 4K | CPU | **`194.2 fps`** / **`96.3 fps`** | `UsingHW=YES`, err `0.00` (бит-в-бит) |
| VCN 3.1.1: **HEVC Main10 10-bit (`P010`) HDR Decode** `1080p` / `4K` | CPU | **`175.7 fps`** / **`93.7 fps`** | `UsingHW=YES`, `0` ошибок |
| VCN 3.1.1: **Zero-Copy `CVMetalTextureCache`** `1080p` / `4K` | CPU copy | **`223.0 fps`** / **`117.0 fps`** | VCN → Metal 3 без копий |
| VCN 3.1.1: **4× параллельных потока 4K H.264 Decode** | CPU | **`164.2 agg fps`** | 4 потока одновременно, DPG `0x901` |
| VCN 3.1.1: **H.264 HW Encode** `1920×1080` / `3840×2160` 4K | CPU | **`84.5 fps`** / **`26.7 fps`** | HW→HW round-trip err `0.00–0.05` |
| Матрица корректности (`SDMA`, `TA/TC`, `UAV`, `CB`, `MSAA4x`, `Mipmaps`) | — | **0 ошибок на >100 млн пикселей** | **160/160 PASS** |
| Дисплей DCN 3.1.2 (`OTG0 VBlank Phase-Lock`) | — | **`1:3598 2:1`, `0` промахов** | **99.97% 1-VSync** |

---

## Архитектура / Architecture

<p align="center">
  <img src="assets/charts/architecture.svg" alt="MAC-RDNA2 System Architecture" width="860">
</p>

---

## Ключевые возможности драйвера

### 1. Ядро графики RDNA 2 (`GC 10.3.3` + `SDMA 5.2.3`)
- **Эталонные настройки `GC 10.3.3 Golden Settings` (`src/common/rb_gc_golden.h`):** при старте GPU автоматически применяются 17/18 регистров из Linux v6.6 `gfx_v10_0.c` (`golden_settings_gc_10_3_3`), настраивающие L2-кэш, геометрический и растровый конвейеры.
- **Синхронизация тайлинга SDMA (`0x00000242`):** оба регистра `mmSDMA0_GB_ADDR_CONFIG` и `mmSDMA0_GB_ADDR_CONFIG_READ` приводятся в соответствие с `mmGB_ADDR_CONFIG`, устраняя рассинхронизацию адресации `64KB_R_X` между графическими блоками и движком копирования SDMA.
- **Нативный `64KB_R_X` + сжатие `DCC` в Metal (`tools/cachepatch.py`, `src/plugin/mtlcave/`):** раздельный x86_64 code-cave для macOS Sequoia (Darwin 24) и Tahoe (Darwin 25), проверенный на 50 000 автотестов (`osver_test.c`). Поверхности `MTLStorageModeManaged` остаются линейными (идеальная чёткость шрифтов и интерфейса macOS), а все GPU-текстуры и рендер-таргеты `MTLStorageModePrivate` работают в нативном **`64KB_R_X` (`sw=27`)** с аппаратным **Delta Color Compression (`DCC = 1`)**.
- **Нативный OpenGL `64KB_R_X + DCC` и фильтр AddrLib2 для Depth/Stencil/MSAA (`src/common/rb_surf_linear.h`, `rbgpu_glc_try`, `RBGPUGlCave`):** при активной синхронизации `SDMA0 = 0x242` автоматически включается аппаратный тайлинг OpenGL (`glc_on = 4`), а буферы глубины/трафарета/FMASK/MSAA/3D (`64KB_Z_X` и др.) защищены от принудительной линеаризации, устраняя `GL_OUT_OF_MEMORY` / чёрный экран в 3D OpenGL-играх (Unity, Steam).
- **Submit-Driven Metal Fast Retire Kick (`RBGPUKickUs`, `RBGPUKickBurst`):** ускоренная фиксация завершения командных буферов GPU (`100–500 us`) вместо ожидания VBlank.

### 2. Аппаратное видео VCN 3.1.1 (`H.264 / HEVC Decode` + `H.264 Encode`, по умолчанию)
- **Полный стек VCN 3.1.1 + MMHUB 2.4 (`src/common/rb_mmhub23.h`, `src/common/rb_gc_golden.h`):**
  - Встраивается и загружается через PSP 13 TMR оригинальный микрокод `yellow_carp_vcn.bin`; SMU 13 управляет питанием VCN0 с автоматическим возвратом в DPG-сон (`mmUVD_POWER_STATUS = 0x901`) в простое.
  - Реализован ремаппинг регистров **MMHUB 2.4** (`mmhub_2_3_0`, `BASE_IDX 1 = 0x1A000`, AoS stride-8) и зеркалирование `MMVM_CONTEXT0_PAGE_TABLE_BASE_ADDR` (`+vram_base_offset`) + `AGP/SYSTEM_APERTURE` + сброс L1/L2 TLB, устранившее MMHUB VM-фолты движка `VCN0`.
  - Реализован APU-патч `fw_shared` (`AMDGPU_VCN_SMU_VERSION_INFO_FLAG`, `smu_interface_type = APU`), подмена `device-id = 0x73ff` в `AMDAccelVideoContext::getHWInfo` и синтетический ответ `sendPMCommand` (`rb_vcn31_pm_reply`) для `AMDRadeonVADriver2`.
- **Настройка `AppleGVA` для SMBIOS с Intel iGPU (например, `iMac20,1`):**
  На SMBIOS без Intel iGPU (`MacPro7,1`, `iMacPro1,1`) VideoToolbox выбирает AMD VCN автоматически. На `iMac20,1` выполните один раз от обычного пользователя (без `sudo`), чтобы Safari / QuickTime / Chrome / FFmpeg сразу использовали аппаратный VCN:
  ```sh
  defaults write com.apple.AppleGVA gvaForceAMDAVCDecode -bool YES
  defaults write com.apple.AppleGVA gvaForceAMDHEVCDecode -bool YES
  defaults write com.apple.AppleGVA gvaForceAMDAVCEncode -bool YES
  defaults write com.apple.AppleGVA gvaForceAMDKE -bool YES
  ```

### 3. Управление питанием APU (STAPM / PPT), Lenovo EC и частотами SMU 13
- **Снятие раннего троттлинга при ~60–65°C (`src/common/rb_smu13_pwr.h`):** управление лимитами **SPL (STAPM), SPPT, FPPT, Tctl** через почтовые ящики **AMD PMF**, **MP1** и **PSMU** (GPU BAR5 с fallback на Host Bridge `0:0:0` `pci1022,14b5` SMN `0x60/0x64`) со строгими аппаратными предохранителями (`15..54 Вт`, `Tctl <= 95°C`).
- **Профили питания Lenovo EC (`VPC0 / DYTC` — программный `Fn+Q`, `src/common/rb_ec_dytc.h`):** переключение аппаратных профилей охлаждения **Quiet / Balanced / Performance** и управление батареей **`GBMD / SBMC`** (**Battery Conservation Mode 60–80%** и **Rapid Charge**).
- **Автоматическое энергосбережение GC 10.3.3 при загрузке (`src/common/rb_gc_pm.h`, opt-out `-rbgpunogcpm`):** при старте GPU автоматически включается `RLC_CGCG_CGLS_CTRL_3D = 0x0000363f` без затрагивания основного `RLC_CGCG_CGLS_CTRL = 0x0` (инвариант против остановки CP). В простое снижает `VDDGFX` до **`794 mV`**, а мощность APU — до **`~6.2–8.7 Вт`** с сохранением полного ускорения Metal 3 и VCN.
- **Живая телеметрия и частоты SMU 13 (`src/common/rb_smu13.h`):** `GFXCLK / FCLK / SOCCLK / MEMCLK / VCLK / DCLK`, загрузка GPU/VCN, температуры GPU/SoC, напряжения `VDDGFX/VDDSOC`, мощность Socket/APU, статус `GFXOFF`, потолок `infra_gfx_max` и побитовая расшифровка `ThrottlerStatus`.

### 4. Дисплейный драйвер `RBAMDFramebuffer.kext` (DCN 3.1.2), HDMI-A и сон (S3 / S0ix)
- **Настоящий сон дисплея (Display Sleep) + Deep Display Sleep:** 3-ступенчатая таблица IOPM (`pmset displaysleepnow` и таймер простоя → `BL_PWM = 0` + `PANEL_BLON = 0`, не трогая `PANEL_DIGON` и `OTG0`, пробуждение `< 20 мс`). Одновременно `macrdna2-daemon` ограничивает `GFXCLK` до `200..400 MHz` на время погашенного экрана и мгновенно возвращает исходный диапазон при пробуждении.
- **Зонд ACPI S3/S0ix (`src/common/rb_acpi_s3.h`):** автоматическая проверка `FACP LOW_POWER_S0_IDLE` и `DSDT _S3_`, обработчик восстановления настроек после пробуждения (`registerPrioritySleepWakeInterest`) и опциональный `-rbgpus3` для систем с аппаратным S3.
- **Внешние порты HDMI / USB-C DP (`src/common/rb_ddc.h`, `src/common/rb_hdmi.h`, `src/common/rb_board_caps.h`):** динамическая топология `ATOMBIOS v1.4 DisplayObjectInfo`, опрос `HPD1`/`HPD2`, чтение 128-байтного EDID по DDC2 и экспериментальный HDMI-A Pipe 1 (`-rbgpufbhdmi`: визуально подтверждён 1080p60 `DPG1`, аппаратный захват 4K30/4K60 HDMI 2.0 `SCDC=1`, живой desktop mirror в доработке; см. [`docs/HDMI_DUAL_DISPLAY.md`](docs/HDMI_DUAL_DISPLAY.md)).
- **Аппаратный курсор DCN 3.1.2 (`CUR0`)** и **OTG0 Hardware VBlank Phase-Lock** (`99.97%` 1-VSync, `0` пропусков).

### 5. Нативное приложение `MAC-RDNA2.app` v1.5.0
Мультиязычное (**Auto / EN / RU**) нативное приложение macOS (SwiftUI + AppKit) + виджет в строке меню с привилегированным демоном `macrdna2-daemon` (`/var/run/macrdna2.sock`, `0%` idle CPU):
- Графики `GFXCLK` и температуры в реальном времени, потолок частоты `infra_gfx_max` и расшифровка `ThrottlerStatus`.
- Быстрые пресеты (**Тихий**, **Баланс**, **Игры / 3D**), адаптивный **Smart Auto-Boost** (`rb_autoboost.h`), панель **Lenovo EC (`Fn+Q` + батарея)**, управление **APU STAPM / PPT** (`25 / 35 / 45 / 54 Вт`), профили и ручной диапазон `GFXCLK`, **Fast Retire Kick**.
- Панель **«Оптимизации ядра»**: `GC 10.3.3 Golden + SDMA 0x242`, `Metal Private 64KB_R_X + DCC`, `OpenGL 64KB_R_X`, сохраняемый профиль **GC Idle Power Gating (`Off / MGCG / +3D`)**, живой статус **`VCN 3.1.1 (H.264/HEVC HW)`** и переключатель **AppleGVA** в один клик.
- Панель дисплея DCN 3.1.2: аппаратный курсор, VBlank Phase-Lock, **Display Sleep**, внешние порты **HDMI / DP + EDID + управление HDMI Pipe 1** и индикатор **ACPI S3 / S0ix**.

---

## English Overview

**MAC-RDNA2 v1.5.0** is a macOS graphics driver suite (`RembrandtGPU.kext` + `RBAMDFramebuffer.kext`) and native multilingual control app (`MAC-RDNA2.app`) for **AMD Radeon 680M / 660M (Rembrandt / RDNA 2 / GC 10.3.3 / VCN 3.1.1 / DCN 3.1.2 / SMU 13, `1002:1681`)** on **macOS Sequoia (15) and Tahoe (26)**:

- **VCN 3.1.1 Pro Hardware Video Decode & Encode (Default-On, Opt-Out `-rbgpunovcn`):** Embeds `yellow_carp_vcn.bin`, remaps **MMHUB 2.4** (`mmhub_2_3_0`, `0x1A000`) and mirrors `MMVM_CONTEXT0_PAGE_TABLE_BASE_ADDR` (`+vram_base_offset`) + L1/L2 TLB flush, patches APU `fw_shared`, spoofs `AMDAccelVideoContext` device ID to `0x73ff`, and handles `sendPMCommand` for `AMDRadeonVADriver2`. Live-verified up to **213.2 fps** 1080p / **149.6 fps** 4K H.264 decode, **194.2 fps** 1080p / **96.3 fps** 4K HEVC decode (bit-exact), **175.7 / 93.7 fps** 10-bit HEVC Main10 (`P010`) HDR decode, **223 / 117 fps** Zero-Copy `CVMetalTextureCache`, **164.2 agg fps** across 4× concurrent 4K streams, and **84.5 fps** 1080p / **26.7 fps** 4K H.264 encode with automatic DPG idle sleep (`0x901`).
- **GC 10.3.3 Golden Settings, Boot-Time 3D Clock Gating & SDMA 5.2.3 `0x242` Sync:** Automatically applies 17/18 golden registers, SDMA tiling sync (160/160 bit-exact across 100M+ pixels), and safe `RLC_CGCG_CGLS_CTRL_3D = 0x363f` (`RLC_CGCG_CGLS_CTRL = 0` untouched, opt-out `-rbgpunogcpm`).
- **Native `64KB_R_X` + DCC for Metal & OpenGL + AddrLib2 Depth/MSAA Filter:** Up to **4.57×** transposed texture bandwidth, **+46.5% FPS** Metal multi-layer blend, **+37.5% FPS** RT DCC sampling, and **+23.7% FPS** OpenGL, with `0.235 ms` Metal Fast Retire Kick latency.
- **SMU 13 Telemetry, Smart Auto-Boost, APU Power Limits (STAPM/PPT) & Lenovo EC:** Load-adaptive **Smart Auto-Boost** (`rb_autoboost.h`) with hysteresis, thermal backoff, OPN clamp (`<= 54 W`), and VCN/display-sleep yield, plus AMD PMF / MP1 / PSMU power control and on-demand Lenovo `VPC0/DYTC` & `GBMD/SBMC` battery controls.
- **Multi-Board ATOMBIOS v1.4 Topology, DCN 3.1.2 HDMI-A Pipe 1 & Sleep (S0ix/S3):** Dynamic per-board `DisplayObjectInfo` discovery (`rb_board_caps.h`), True Display Sleep (`< 20 ms` wake) + daemon Deep Display Sleep, ACPI `FACP`/`DSDT` S3 vs S0ix probe, live HDMI HPD1 + HW DDC2 EDID reader, and opt-in (`-rbgpufbhdmi`) external HDMI-A Pipe 1 engine (visually confirmed 1080p60 `DPG1`, hardware-locked 4K30/4K60 HDMI 2.0 `SCDC=1`, experimental live desktop mirror).
- **Native Multilingual `MAC-RDNA2.app` v1.5.0 & `smupoll` CLI:** Full EN/RU desktop & tray UI with Smart Auto-Boost, one-click AppleGVA toggle, VCN HW status, external HDMI/EDID/board panel, ACPI sleep badge, Lenovo EC & battery controls, power slider, and clock/PM controls.

---

## Готовые сборки (GitHub Actions / Releases)

Каждый коммит в `main` и каждый тег `v*` автоматически прогоняют `make hosttest` и собирают на нативном macOS x86_64 раннере (`.github/workflows/build.yml`) два готовых архива:
- **`MAC-RDNA2-App-macOS.zip`** — готовое приложение `MAC-RDNA2.app`, демон `macrdna2-daemon`, `smupoll` и скрипт быстрой установки `./install-app.sh` (Xcode не требуется).
- **`MAC-RDNA2-Drivers-macOS.zip`** — готовые кексты `RembrandtGPU.kext` (`RELEASE=1`, без чужого VBIOS) и `RBAMDFramebuffer.kext`, плюс `vbios_plist.py`, `efi.sh`, `fbinstall.sh`, `UUIDs.txt` и `SHA256SUMS.txt`.

Сборки доступны во вкладке **[Actions](https://github.com/vitalo233-eng/MAC-RDNA2/actions)** и **[Releases](https://github.com/vitalo233-eng/MAC-RDNA2/releases)** (также можно вручную запустить релиз через *Run workflow* -> `publish_release = true`).

---

## Сборка и установка / Building & Installation

Требуется macOS с Xcode Command Line Tools и внешние зависимости (не включены в репозиторий):
- `third_party/MacKernelSDK`
- `third_party/Lilu` (BSD-3-Clause)
- `third_party/linux-ref` — загружается скриптом `sh tools/fetch_linux_ref.sh` (заголовок Linux v6.6 для host-тестов)
- `third_party/amd-fw` — бинарные микрокоды AMD из `linux-firmware` (включая `yellow_carp_vcn.bin`), загружаются скриптом `sh tools/fetch_amd_fw.sh` (распространяются под `third_party/LICENSE.amdgpu`)

```sh
sh tools/fetch_linux_ref.sh
sh tools/fetch_amd_fw.sh

# 1. Прогон всех unit-тестов (обязательно перед сборкой kext)
make hosttest

# 2. Сборка драйверов и CLI-утилиты
make fbkext                     # build/out/RBAMDFramebuffer.kext
make plugin RELEASE=1           # build-release/out/RembrandtGPU.kext
make smupoll                    # build/out/smupoll

# 3. Установка MAC-RDNA2.app и привилегированного демона
sh tools/MacRDNA2Control/install.sh
```

### Подготовка VBIOS конкретной платы и установка

VBIOS принадлежит конкретной материнской плате и **не хранится в репозитории**. Извлеките его из ACPI-таблицы `VFCT` и запишите в `Info.plist` собранного `RembrandtGPU.kext`:

```sh
sudo tools/efi.sh sysreport-on
sudo tools/efi.sh vbios
python3 tools/vbios_plist.py build-release/out/RembrandtGPU.kext firmware/680m-vbios.rom
python3 tools/vbios_plist.py build-release/out/RembrandtGPU.kext --check
plutil -lint build-release/out/RembrandtGPU.kext/Contents/Info.plist
```

Скопируйте `RembrandtGPU.kext` в `EFI/OC/Kexts/` (в `config.plist` после `Lilu.kext`), а `RBAMDFramebuffer.kext` установите через `sudo tools/fbinstall.sh`.

### Утилита командной строки `smupoll`

```sh
sudo smupoll                            # снимок телеметрии SMU 13
sudo smupoll --watch 1000               # живой мониторинг раз в секунду
sudo smupoll perf auto|high|low         # профиль частот SMU 13
sudo smupoll gfx 800 2200               # ручной диапазон GFXCLK (или reset)
sudo smupoll power peek                 # read-only проверка регистров PMF/MP1/PSMU
sudo smupoll power                      # активный опрос доступных почтовых ящиков
sudo smupoll power 45                   # задать STAPM = 45 Вт (до OPN 54 Вт)
sudo smupoll glcave 0|1                 # 0 = нативный OpenGL 64KB_R_X, 1 = NOX
sudo smupoll ec                         # read-only проверка Lenovo EC (DYTC/GBMD)
sudo smupoll ec quiet|balanced|performance   # программный Fn+Q
sudo smupoll ec conservation|rapid on|off    # режимы батареи Lenovo
sudo smupoll pm [off|mgcg|3d]           # безопасное GC 10.3.3 clock gating
sudo smupoll vcn                        # диагностика VCN 3.1.1, MMHUB 2.4 и колец VCN0
sudo smupoll ext                        # опрос HPD1/HPD2 и чтение EDID (HDMI/DP)
sudo smupoll hdmi [test|mirror|4k30|4k60|off]  # управление внешним HDMI-A Pipe 1 (-rbgpufbhdmi)
sudo smupoll board                      # топология ATOMBIOS v1.4, VRAM/GART и возможности платы
sudo smupoll acpi                       # отчёт ACPI FACP/DSDT S3 vs S0ix
```

---

## Тестирование / Automated Host Tests

Вся платформонезависимая логика ядра (`src/common/`) покрыта набором тестов `make hosttest`:
- `hdmi`: проверка DCN 3.1.2 Pipe 1 DMUB-команд, CEA-861 AVI InfoFrame, HDMI 2.0 SCDC, `DPG1`, разбора EDID и инварианта защиты Pipe 0.
- `board_caps`: проверка парсера `ATOMBIOS v1.4 DisplayObjectInfo` (мультиплатная привязка HDMI/DP `PHY/HPD/DDC/AUX`).
- `autoboost`: проверка гистерезиса, температурного ограничителя, потолка OPN и уступки для VCN / Display Sleep.
- `mmhub23`: проверка ремаппинга MMHUB 2.4 (`mmhub_2_3_0`, `0x1A000`, stride-8) и сдвига `MMVM_CONTEXT0_PAGE_TABLE_BASE_ADDR` (`rb_mmhub23_patch_ptb`).
- `ddc`: проверка парсинга 128-байтного EDID, контрольной суммы, производителя, названия монитора и таймингов DCN 3.1.2 HW I2C / DDC2.
- `acpi_s3`: проверка разбора флагов `FACP` (`LOW_POWER_S0_IDLE`) и `_S3_` в `DSDT`.
- `gc_golden`: проверка 18 регистров `golden_settings_gc_10_3_3`, синхронизации `mmSDMA0_GB_ADDR_CONFIG(_READ)`, смещений VCN 3.1.1 и синтетических ответов `rb_vcn31_pm_reply`.
- `gc_pm`: проверка масок `MGCG/FGCG/MGLS/3D-CG` и инварианта неприкосновенности основного `RLC_CGCG_CGLS_CTRL`.
- `smu13_pwr`: проверка PMF/MP1/PSMU почтовых ящиков, cold-boot, защитных лимитов `15..54 Вт` / `70..95°C` и OOB-границ MMIO.
- `ec_dytc`: проверка протокола Lenovo ACPI `VPC0/DYTC` (v4+/v5, CQL lap-mode bracket) и последовательностей `GBMD/SBMC`.
- `backlight`: проверка ШИМ подсветки, `PWRSEQ0_PANEL_PWRSEQ_CNTL` (`PANEL_BLON` override с неприкосновенностью `PANEL_DIGON`) и состояний IOPM.
- `osver_test`: 50 000 исполняемых x86_64 тест-кейсов для Metal code-cave (`Darwin 24` & `Darwin 25`).
- `vbl_lock`, `cursor`, `smu13`, `dcn_addr`, `hubp`, `otgprog`, `agdc`, `atombios`, `vfct`, `fwhdr`.

---

## Аварийные параметры загрузки / Rescue Boot-Args

> На некоторых ноутбуках Lenovo IdeaPad запись `nvram` из macOS может приводить к зависанию UEFI — рекомендуется менять `boot-args` напрямую в `EFI/OC/config.plist`.

| Параметр / действие | Эффект |
| :--- | :--- |
| *(автоматически)* | Сбой загрузки в первые 60 с автоматически переводит следующий старт в безопасный stock-режим |
| `-rbgpufbhdmi` | Включить экспериментальный вывод на внешний HDMI-A Pipe 1 (`smupoll hdmi`; выключать через `smupoll hdmi off` перед ребутом) |
| `-rbgpunovcn` | Отключить аппаратный стек VCN 3.1.1 (откат к программному видео) |
| `-rbgpunogcpm` | Отключить автоприменение GC 10.3.3 3D Clock Gating при загрузке |
| `-rbgpus3` | Разрешить системный сон S3 в `RBAMDFramebuffer` (только для плат с аппаратным ACPI S3) |
| `-rbgpunofbdisppwr` | Отключить сон дисплея DCN (IOPM + `PWRSEQ0 BLON/PWM`) |
| `-rbgpuforceglcave` | Принудительно использовать legacy `NOX`-режим для OpenGL |
| `-rbgpunogctune` | Отключить автоприменение GC 10.3.3 Golden + SDMA `0x242` |
| `-rbgpustock` | Загрузить плагин без патчей |
| `-rbgpuoff` | Полностью отключить плагин (аварийный откат) |

---

## Структура проекта / Project Layout

- `src/common/` — ядро логики и таблицы регистров (`rb_hdmi.h`, `rb_board_caps.h`, `rb_autoboost.h`, `rb_mmhub23.h`, `rb_gc_golden.h`, `rb_gc_pm.h`, `rb_ddc.h`, `rb_acpi_s3.h`, `rb_smu13.h`, `rb_smu13_pwr.h`, `rb_ec_dytc.h`, `rb_cursor.h`, `rb_vbl_lock.h`, `rb_retire.h` и др.).
- `src/plugin/` — Lilu-плагин `RembrandtGPU.kext` (`kern_start.cpp`, `RembrandtGPUPeer.cpp`, `fw_blobs.S`, `mtlcave/`).
- `src/fbkext/` — дисплейный драйвер `RBAMDFramebuffer.kext` (DCN 3.1.2: scanout, backlight, cursor, VBL lock, HDMI/DP DDC2 EDID, Pipe 1 HDMI-A).
- `src/kext/` — read-only зонд `RembrandtProbe`.
- `tools/MacRDNA2Control/` — нативное macOS-приложение `MAC-RDNA2.app` v1.5.0 и демон `macrdna2-daemon` (Smart Auto-Boost + Deep Display Sleep).
- `tools/` — `smupoll.m`, `vcnbench.m`, `mtlfmtbench.m`, `glbench.m`, `stage_v150.sh`, `cachepatch.py`, `vbios_plist.py`, `hosttest/`, `efi.sh`, `fbinstall.sh`.
- `assets/` — фирменная графика и диаграммы производительности/архитектуры.

---

## Благодарности и лицензия / Acknowledgements & License

Проект **MAC-RDNA2** использует отдельные ранние наработки и базовую инфраструктуру инициализации Lilu/IOKit из открытого проекта [Radeonized](https://github.com/FranciumOS-org/Radeonized) (MIT), существенно переработанные и расширенные собственными подсистемами производительности графического конвейера (`GC 10.3.3` / `SDMA 0x242` / нативный `64KB_R_X + DCC` для Metal и OpenGL), аппаратного видео (`VCN 3.1.1` + `MMHUB 2.4`), управления питанием и частотами SMU 13 (STAPM/PPT / Lenovo EC / 3D Clock Gating), Fast Retire Kick, дисплейного стека DCN 3.1.2 (Display Sleep, курсор, VBlank Phase-Lock, DDC2 EDID), а также нативным центром управления `MAC-RDNA2.app`.

Регистры и последовательности инициализации сверены с исходным кодом ядра Linux v6.6 (`amdgpu`, `amd-pmf`, `ideapad-laptop`).

Исходный код распространяется под лицензией **MIT** (см. [`LICENSE`](LICENSE)). Внешние компоненты (`Lilu`, `MacKernelSDK`, заголовки Linux, бинарные микрокоды AMD из `linux-firmware`, VBIOS) не включены в репозиторий и сохраняют свои лицензии (`third_party/LICENSE.amdgpu`).
