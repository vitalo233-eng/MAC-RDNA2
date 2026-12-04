<p align="center">
  <img src="assets/brand/mac-rdna2-hero.jpg" alt="MAC-RDNA2 — AMD Radeon 680M RDNA 2 Driver for macOS" width="840">
</p>

<h1 align="center">MAC-RDNA2</h1>

<p align="center">
  <b>Высокопроизводительный графический драйвер и центр управления для AMD Radeon 680M / 660M (RDNA 2 · Rembrandt · <code>1002:1681</code>) в macOS.</b><br>
  High-performance macOS GPU driver (<code>RembrandtGPU.kext</code> + <code>RBAMDFramebuffer.kext</code>) and native desktop/tray control center (<code>MAC-RDNA2.app</code>) for AMD RDNA 2 Rembrandt APUs.
</p>

<p align="center">
  <img alt="Build Status" src="https://github.com/vitalo233-eng/MAC-RDNA2/actions/workflows/build.yml/badge.svg">
  <img alt="macOS Sequoia and Tahoe" src="https://img.shields.io/badge/macOS-Sequoia%2015%20%7C%20Tahoe%2026-0B0D12?logo=apple&logoColor=white">
  <img alt="Rembrandt 1002:1681" src="https://img.shields.io/badge/GPU-Radeon%20680M%2F660M%20(1002%3A1681)-E0242B?logo=amd&logoColor=white">
  <img alt="Metal 3 + 64KB_R_X + DCC" src="https://img.shields.io/badge/Metal%203-64KB__R__X%20%2B%20DCC-00A86B">
  <img alt="OpenGL Native 64KB_R_X" src="https://img.shields.io/badge/OpenGL-Native%2064KB__R__X-FF6B35">
  <img alt="OpenCore" src="https://img.shields.io/badge/boot-OpenCore-7C5CFF">
  <img alt="License MIT" src="https://img.shields.io/badge/license-MIT-blue">
</p>

---

## Измеренная производительность / Measured Performance

<p align="center">
  <img src="assets/charts/benchmarks.svg" alt="MAC-RDNA2 Benchmarks on AMD Radeon 680M" width="860">
</p>

Все замеры выполнены на реальном оборудовании (**Lenovo IdeaPad, AMD Ryzen 7 7735HS, Radeon 680M 12 CU / 6 WGP, DDR5-4800, macOS 26.7.3 Tahoe**) с побитовой валидацией каждого графического конвейера.

| Тест / Сценарий | Базовый `LINEAR/NOX` | **MAC-RDNA2 (`64KB_R_X + DCC`)** | Результат |
| --- | ---: | ---: | ---: |
| Metal: транспонированное чтение текстуры `2048×2048` | `16.70 ms` (`8.0 GB/s`) | **`3.65 ms` (`36.8 GB/s`)** | **4.57× быстрее** |
| Metal: 16 слоёв 4-tap текстурированного блендинга (`1920×1200`) | `145.7 FPS` | **`213.4 FPS`** | **+46.5% FPS** |
| Metal: рендер-таргет RT1 → чтение RT2 с аппаратным DCC | `204.0 FPS` | **`280.5 FPS`** | **+37.5% FPS** |
| Metal: 32-слойный ROP-блендинг с DCC | базовая | ускорена | **+9.0% FPS** |
| OpenGL: 16 слоёв 4-tap rotated blend (`1920×1200`) | `276.9 FPS` | **`342.5 FPS`** | **+23.7% FPS** |
| Metal: задержка одиночного `MTLCommandBuffer` (`Fast Retire Kick 100 us`) | ~`16.6 ms` | **`0.235 ms`** (`12 822 buf/s`) | **~70× ниже** |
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

### 2. Управление питанием APU (STAPM / PPT), Lenovo EC и частотами SMU 13
- **Снятие раннего троттлинга при ~60–65°C (`src/common/rb_smu13_pwr.h`):** на ноутбуках Lenovo/ASUS без фирменных утилит Windows BIOS оставляет лимит `STAPM = 25 Вт` (при паспортных `54 Вт` OPN), из-за чего под 3D/WebGL частота GPU падает до `1400 MHz` без перегрева. Реализовано управление лимитами **SPL (STAPM), SPPT, FPPT, Tctl** через почтовые ящики **AMD PMF**, **MP1** и **PSMU** (GPU BAR5 с fallback на Host Bridge `0:0:0` `pci1022,14b5` SMN `0x60/0x64`) со строгими аппаратными предохранителями (`15..54 Вт`, `Tctl <= 95°C`).
- **Профили питания Lenovo EC (`VPC0 / DYTC` — программный `Fn+Q`, `src/common/rb_ec_dytc.h`):** строго on-demand переключение аппаратных профилей охлаждения **Quiet / Balanced / Performance** (подтверждено на реальном `DYTC rev 5.0`: `Quiet` → `SPL 15 Вт / SPPT 17 Вт / FPPT 19 Вт`, `infra_max 1985 MHz`; `Performance` → `SPL 28–33 Вт / FPPT 33 Вт+`, `infra_max 2200 MHz`), а также управление режимами батареи Lenovo **`GBMD / SBMC`** — **Battery Conservation Mode (60–80%)** и **Rapid Charge**.
- **Безопасное энергосбережение GC 10.3.3 в простое (`src/common/rb_gc_pm.h`):** on-demand управление `MGCG / FGCG / MGLS` и 3D-клокированием `RLC_CGCG_CGLS_CTRL_3D = 0x0000363f` без затрагивания основного `RLC_CGCG_CGLS_CTRL = 0x0` (инвариант против остановки CP). В простое снижает `VDDGFX` с `~1439 mV` до **`794 mV`**, а мощность APU/Socket — до **`~6.2 Вт / 7.7 Вт`** с полным прохождением Metal 3 compute/blit и мгновенным откатом (`pm off`).
- **Живая телеметрия и частоты SMU 13 (`src/common/rb_smu13.h`):** `GFXCLK / FCLK / SOCCLK / MEMCLK / VCLK / DCLK`, загрузка GPU/VCN, температуры GPU/SoC, напряжения `VDDGFX/VDDSOC`, мощность Socket/APU, статус `GFXOFF`, потолок `infra_gfx_max` и побитовая расшифровка `ThrottlerStatus`. Профили `auto / high / low` и ручной диапазон `GFXCLK min..max`.
- **Диагностика видеоблока VCN 3.1.1 (`RBGPUVcnInspect`, `smupoll vcn`):** безопасная read-only проверка состояния `mmUVD_POWER_STATUS`, `mmUVD_STATUS`, `mmUVD_VCPU_CNTL`, `mmUVD_RBC_RB_CNTL`, `mmUVD_LMI_STATUS`.

### 3. Дисплейный драйвер `RBAMDFramebuffer.kext` (DCN 3.1.2)
- **Настоящий сон дисплея (Display Sleep / Screen Off) и мгновенное пробуждение (`src/common/rb_backlight.h`):** полноценная регистрация 3-ступенчатой таблицы питания IOPM (`0 = Sleep`, `1 = Doze`, `2 = Wake` с `kIOPMPreventSystemSleep` до реализации полного S3), выводящая `AppleDisplay` в рабочее состояние `CurrentPowerState = 3`. При `pmset displaysleepnow` и по таймеру простоя драйвер сохраняет яркость, скрывает аппаратный курсор, обнуляет ШИМ `PWRSEQ0_BL_PWM_CNTL` и снимает `PANEL_BLON` (`OVRD=1, BLON=0`), **не трогая `PANEL_DIGON` и `OTG0`** — eDP-линк остаётся обученным, GPU не сбрасывается, пробуждение занимает `< 20 мс`.
- **Аппаратный курсор DCN 3.1.2 (`HUBP0 CURSOR0_0 + DPP0 CNVC_CUR0`):** вывод курсора отдельной аппаратной плоскостью без перерисовки композитором.
- **OTG0 Hardware VBlank Phase-Lock:** фазовая привязка VBlank к аппаратному счётчику кадров OTG0 (`99.97%` попаданий в 1 VSync, `0` пропусков).
- Управление яркостью встроенной eDP-матрицы, лестница частот обновления экрана и защита от мерцания (`Anti-Flicker Hold`).

### 4. Нативное приложение `MAC-RDNA2.app` v1.3.0
Полноценное мультиязычное (**Auto / EN / RU**) десктопное приложение macOS (SwiftUI + AppKit) + компактный виджет в строке меню (трее) фиксированного размера с привилегированным демоном `macrdna2-daemon` (`/var/run/macrdna2.sock`, работа без запросов пароля и с минимальным фоновым CPU):
- Графики `GFXCLK` и температуры в реальном времени, потолок частоты `infra_gfx_max` и понятная расшифровка причины троттлинга (`STAPM / PPT / Перегрев`).
- Быстрые пресеты (**Тихий**, **Баланс**, **Игры / 3D**), панель **Lenovo EC (`Fn+Q` + Battery Conservation / Rapid Charge)**, управление лимитом мощности **APU STAPM / PPT** (`25 / 35 / 45 / 54 Вт` + слайдер), профили и ручной диапазон `GFXCLK`, **Fast Retire Kick**.
- Панель **«Оптимизации ядра»**: статус `GC 10.3.3 Golden + SDMA 0x242`, `Metal Private 64KB_R_X + DCC`, живой переключатель `OpenGL 64KB_R_X`, переключатель **GC Idle Power Gating (`Off / MGCG / +3D`)** и тест `VCN 3.1.1`.
- Переключатели дисплея DCN 3.1.2 (включая **Сон дисплея DCN Backlight Off**), переключение языка интерфейса на лету (`--lang=en|ru`) и автозапуск с восстановлением профиля.

---

## English Overview

**MAC-RDNA2** is a macOS graphics driver suite (`RembrandtGPU.kext` + `RBAMDFramebuffer.kext`) and native multilingual control app (`MAC-RDNA2.app` v1.3.0) for **AMD Radeon 680M / 660M (Rembrandt / RDNA 2 / GC 10.3.3 / DCN 3.1.2 / SMU 13, `1002:1681`)** on **macOS Sequoia (15) and Tahoe (26)**:

- **GC 10.3.3 Golden Settings & SDMA 5.2.3 `0x242` Sync:** Aligns SDMA read/write tiling with GC `mmGB_ADDR_CONFIG`, validated bit-exact across 100M+ pixels (0 errors).
- **Native `64KB_R_X` + DCC for Metal & OpenGL + AddrLib2 Depth/MSAA Filter:** Up to **4.57×** transposed texture bandwidth, **+46.5% FPS** Metal multi-layer blend, **+37.5% FPS** RT DCC sampling, and **+23.7% FPS** OpenGL, keeping depth/stencil/FMASK/MSAA/3D surfaces natively tiled (`rb_surf_linear.h`) while preserving crisp `Managed` macOS UI rendering.
- **SMU 13 Telemetry, Clocks & APU Power Limit Control (STAPM/PPT):** Eliminates early ~60°C 25 W power throttling via AMD PMF / MP1 / PSMU mailboxes (BAR5 with Host Bridge `0:0:0` SMN fallback) within strict OPN (`<= 54 W`) and thermal (`<= 95°C`) guards.
- **Lenovo EC Thermal (`VPC0/DYTC` software `Fn+Q`) & Battery (`GBMD/SBMC`):** On-demand Quiet / Balanced / Performance EC profile switching plus Battery Conservation Mode (60–80%) and Rapid Charge toggles, matching Linux `ideapad-laptop.c`.
- **Safe Runtime GC 10.3.3 Idle Clock Gating (`MGCG/FGCG/MGLS + 3D CGCG/CGLS`):** Lowers idle `VDDGFX` from `~1439 mV` down to **`794 mV`** (`~6.2 W` APU / `7.7 W` Socket) while keeping main `RLC_CGCG_CGLS_CTRL = 0` untouched and passing Metal 3 compute/blit validation with zero faults.
- **Submit-Driven Metal Fast Retire Kick:** `0.235 ms` serial command buffer latency (`12,822 buf/s` pipelined).
- **DCN 3.1.2 Display Engine & True Display Sleep:** Canonical 3-state IOPM power driver (`pmset displaysleepnow` & idle sleep -> `BL_PWM = 0` + `PANEL_BLON = 0` with `PANEL_DIGON` & `OTG0` untouched for `< 20 ms` instant wake), native hardware cursor plane (`CUR0`), and OTG0 hardware VBlank phase-lock (`99.97%` 1-VSync, `0` misses).
- **Native Multilingual `MAC-RDNA2.app` v1.3.0 & `smupoll` CLI:** Full EN/RU desktop & tray UI with throttler decoder, Lenovo EC & battery controls, power slider, clock/PM controls, kernel optimization switches, and VCN 3.1.1 read-only diagnostics.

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
- `third_party/amd-fw` — бинарные микрокоды AMD из `linux-firmware`, загружаются скриптом `sh tools/fetch_amd_fw.sh` (распространяются под `third_party/LICENSE.amdgpu`)

```sh
sh tools/fetch_linux_ref.sh
sh tools/fetch_amd_fw.sh

# 1. Прогон всех unit-тестов (обязательно перед сборкой kext)
make hosttest

# 2. Сборка драйверов и CLI-утилиты
make fbkext                     # RBAMDFramebuffer.kext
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
sudo ./build/out/smupoll                  # снимок телеметрии SMU 13
sudo ./build/out/smupoll --watch 1000     # живой мониторинг раз в секунду
sudo ./build/out/smupoll perf auto|high|low
sudo ./build/out/smupoll gfx 800 2200     # ручной диапазон GFXCLK (или reset)
sudo ./build/out/smupoll power peek       # read-only проверка регистров PMF/MP1/PSMU
sudo ./build/out/smupoll power            # активный опрос доступных почтовых ящиков
sudo ./build/out/smupoll power 45         # задать STAPM = 45 Вт (до OPN 54 Вт)
sudo ./build/out/smupoll glcave 0|1       # 0 = нативный OpenGL 64KB_R_X, 1 = NOX
sudo ./build/out/smupoll ec               # read-only проверка Lenovo EC (DYTC/GBMD)
sudo ./build/out/smupoll ec quiet|balanced|performance   # программный Fn+Q
sudo ./build/out/smupoll ec conservation|rapid on|off    # режимы батареи Lenovo
sudo ./build/out/smupoll pm [off|mgcg|3d] # безопасное GC 10.3.3 clock gating
sudo ./build/out/smupoll vcn              # read-only диагностика VCN 3.1.1
```

---

## Тестирование / Automated Host Tests

Вся платформонезависимая логика ядра (`src/common/`) покрыта набором тестов `make hosttest`:
- `smu13_pwr`: проверка PMF/MP1/PSMU почтовых ящиков, cold-boot, защитных лимитов `15..54 Вт` / `70..95°C` и OOB-границ MMIO.
- `ec_dytc`: проверка протокола Lenovo ACPI `VPC0/DYTC` (v4+/v5, CQL lap-mode bracket) и последовательностей `GBMD/SBMC`.
- `gc_pm`: проверка масок `MGCG/FGCG/MGLS/3D-CG` и инварианта неприкосновенности основного `RLC_CGCG_CGLS_CTRL`.
- `gc_golden`: проверка 18 регистров `golden_settings_gc_10_3_3` и синхронизации `mmSDMA0_GB_ADDR_CONFIG(_READ)`.
- `backlight`: проверка ШИМ подсветки, `PWRSEQ0_PANEL_PWRSEQ_CNTL` (`PANEL_BLON` override с неприкосновенностью `PANEL_DIGON`) и состояний IOPM.
- `osver_test`: 50 000 исполняемых x86_64 тест-кейсов для Metal code-cave (`Darwin 24` & `Darwin 25`).
- `vbl_lock`, `cursor`, `smu13`, `dcn_addr`, `hubp`, `otgprog`, `agdc`, `atombios`, `vfct`, `fwhdr`.

---

## Аварийные параметры загрузки / Rescue Boot-Args

| Параметр / действие | Эффект |
| --- | --- |
| *(автоматически)* | Сбой загрузки в первые 60 с автоматически переводит следующий старт в безопасный stock-режим |
| `sudo nvram rbgpu-arm=0` | Отключить ускорение при следующей загрузке |
| `-rbgpunofbdisppwr` | Отключить сон дисплея DCN (IOPM + `PWRSEQ0 BLON/PWM`) |
| `-rbgpuforceglcave` | Принудительно использовать legacy `NOX`-режим для OpenGL |
| `-rbgpunogctune` | Отключить автоприменение GC 10.3.3 Golden + SDMA `0x242` |
| `-rbgpustock` | Загрузить плагин без патчей |
| `-rbgpuoff` | Полностью отключить плагин (аварийный откат) |

---

## Структура проекта / Project Layout

- `src/common/` — ядро логики и таблицы регистров (`rb_smu13.h`, `rb_smu13_pwr.h`, `rb_gc_golden.h`, `rb_cursor.h`, `rb_vbl_lock.h`, `rb_retire.h` и др.).
- `src/plugin/` — Lilu-плагин `RembrandtGPU.kext` (`kern_start.cpp`, `RembrandtGPUPeer.cpp`, `mtlcave/`).
- `src/fbkext/` — дисплейный драйвер `RBAMDFramebuffer.kext` (DCN 3.1.2).
- `src/kext/` — read-only зонд `RembrandtProbe`.
- `tools/MacRDNA2Control/` — нативное macOS-приложение `MAC-RDNA2.app` и демон `macrdna2-daemon`.
- `tools/` — `smupoll.m`, `cachepatch.py`, `vbios_plist.py`, `hosttest/`, `efi.sh`, `fbinstall.sh`.
- `assets/` — фирменная графика и диаграммы производительности/архитектуры.

---

## Благодарности и лицензия / Acknowledgements & License

Проект **MAC-RDNA2** использует отдельные ранние наработки и базовую инфраструктуру инициализации Lilu/IOKit из открытого проекта [Radeonized](https://github.com/FranciumOS-org/Radeonized) (MIT), существенно переработанные и расширенные собственными подсистемами производительности графического конвейера (`GC 10.3.3` / `SDMA 0x242` / нативный `64KB_R_X + DCC` для Metal и OpenGL), управления питанием и частотами SMU 13 (STAPM/PPT), Fast Retire Kick, аппаратным курсором и VBlank Phase-Lock DCN 3.1.2, а также нативным центром управления `MAC-RDNA2.app`.

Регистры и последовательности инициализации сверены с исходным кодом ядра Linux v6.6 (`amdgpu`, `amd-pmf`).

Исходный код распространяется под лицензией **MIT** (см. [`LICENSE`](LICENSE)). Внешние компоненты (`Lilu`, `MacKernelSDK`, заголовки Linux, бинарные микрокоды AMD из `linux-firmware`, VBIOS) не включены в репозиторий и сохраняют свои лицензии (`third_party/LICENSE.amdgpu`).
