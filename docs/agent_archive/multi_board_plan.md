# Multi-Board Extension Plan: STM32G474, Pico 2 (RP2350), ESP32-P4 & ESP32-S3

**Status:** Implemented (phases 0-5 executed; released as vmx-deck v2.5.0 on Embr v2.5.0). The hardware bench bring-up in [section 5](#5-deferred-hardware-bench-bring-up-hardware_pending) is still open: none of the new boards has been run on hardware yet. Per-board wiring SVGs (section 3.5) were not drawn; the pin maps are in [`docs/topics/hardware.md`](../topics/hardware.md#other-boards-pin-maps).  
**Companion Embr plan:** [`embr/docs/design/multi_mcu_extension_plan.md`](https://github.com/kohsh/embr/blob/main/docs/design/multi_mcu_extension_plan.md)  
**Target boards:** `STM32G474CEU6` · `Raspberry Pi Pico 2 (RP2350 — ARM & RISC-V)` · `ESP32-P4` · `ESP32-S3`  
**Baseline:** `STM32F411CEU6` WeAct Black Pill (`vmx-deck` `main`, `embr v1.9.0`, `vmx v0.5.2`)

This plan covers every product-side change in `vmx-deck` — paired with the reusable framework extensions in `embr` — to make all four new MCUs **first-class hardware, simulator, desktop-app, and release targets** with out-of-the-box USB-C auto-detection and one-click in-app firmware updates.

---

## 1. Locked Decisions

| ID | Decision |
| :-: | :--- |
| **D1** | **RP2350 ships both ISAs as separate board IDs / release tags:** `pico2-rp2350-arm` (Cortex-M33) and `pico2-rp2350-riscv` (Hazard3 RISC-V). Both share one physical pinout and `spec.h`, while distinct board IDs guarantee an ARM bootloader refuses a RISC-V package and vice versa. |
| **D2** | **Canonical ESP32-S3 board:** **Adafruit ESP32-S3 Feather / Unexpected Maker FeatherS3** (narrow single-breadboard fit, USB-C native OTG, 21–23 usable GPIOs). |
| **D3** | **ESP32-S3 Tier 5 emulation:** Spike Renode's Xtensa LX7 core first; fall back to Espressif's **`qemu-system-xtensa`** integrated behind `embr.e2e` / `embr.emulator` if ESP-IDF ROM/SMP blocks Renode. |
| **D4** | **Embr `v2.0.0` clean break:** Upgrade `embr::hal`, `embr::boot_contract`, and `embr::boot_core` cleanly to `2.0.0` for 32-bit erase units, 4/8/256-byte flash program granules, flat GPIO numbering, and backend-neutral clock config. Existing deployed Black Pill F411 bootloaders remain wire-compatible (`boot_protocol` v1). |
| **D5** | **USB-C only in this plan:** Full parity with Black Pill (custom `VXD-<UID>`/`VXB-<UID>` descriptors, 1200-baud touch, suspend/resume, in-app updates). Cordless Wi-Fi deck mode on ESP32-S3 is deferred to a dedicated follow-up plan. |
| **D6** | **Simulation-first, zero-hardware execution:** None of the four new boards are physically on hand yet. Every phase is designed to be implemented and verified autonomously via cross-builds, host/fault-injection tests, vendor binary validators (`picotool info`, `esptool image_info`), and full-ELF Renode (plus `qemu-system-xtensa` fallback for ESP32-S3) E2E suites. Physical bench validation is tracked separately in Section 5 (`HARDWARE_PENDING`) and does not block phase sign-off. |

---

## 2. Canonical Board Catalog & Pinout Budgets

All five hardware boards (six firmware targets, counting RP2350 ARM & RISC-V) share the same 320×240 ST7789VW IPS screen (`GMT020-02`) and two 5-pin push-button rotary encoders (K1 nav/mode, K2 vol/mute), fitting cleanly on two 30-row breadboards (or one for narrow boards).

### 2.1 Board IDs & Release Tags (`src/host_service/BoardCatalog.cpp`)

| `VMXDECK_BOARD` | `VMXDECK_FLASH_BOARD_ID` | Release Tag (`boardReleaseTag`) | Display Name (`boardName`) | Dev Board (USB-C) |
| :--- | :---: | :--- | :--- | :--- |
| `stm32f411ce_blackpill` | `0x0F411B01` | `blackpill-f411` | `Black Pill STM32F411CE` | WeAct Black Pill F411CE *(baseline)* |
| `stm32g474ce_weact` | `0x04740B01` | `weact-g474` | `WeAct STM32G474CE` | **WeAct STM32G474CEU6 Core ("G4 Long")** (~$6) |
| `rp2350_pico2_arm` | `0x23500A01` | `pico2-rp2350-arm` | `Pico 2 RP2350 (ARM)` | **WeAct RP2350A Core V2.0** / Pico 2 / Pimoroni Pico Plus 2 (~$5) |
| `rp2350_pico2_riscv` | `0x23500501` | `pico2-rp2350-riscv` | `Pico 2 RP2350 (RISC-V)` | Same physical hardware as `rp2350_pico2_arm` |
| `esp32s3_feather` | `0xE5325301` | `esp32s3-feather` | `Feather ESP32-S3` | **Adafruit ESP32-S3 Feather** / Unexpected Maker FeatherS3 (~$15–20) |
| `esp32p4_pico` | `0xE5329401` | `esp32p4-pico` | `Waveshare ESP32-P4-Pico` | **Waveshare ESP32-P4-Pico** (~$20–25) |

### 2.2 Proposed Conflict-Free Pin Maps (to Verify on Bench Before Wiring SVGs)

Each board keeps USB-C data, SWD/JTAG, flash/PSRAM, and strapping pins free while grouping LCD pins on one header side and encoder pins on the other:

- **`stm32g474ce_weact` (WeAct G474 Core):**
  - LCD (right header): `PA7` MOSI, `PA5` SCK (`SPI1` + `DMAMUX`), `PA4` RST, `PA3` DC, `PA2` CS, `PA1` Backlight (`TIM2_CH2` PWM) — **identical pin positions to Black Pill!**
  - Encoders (left header): K1 `PB6`/`PB7` (`TIM4`) + `PB8` SW; K2 `PB4`/`PB5` (`TIM3`) + `PB3` SW — **identical to Black Pill!**
  - USB-C: `PA11`/`PA12` (`USB_FS`); Debug UART: `PA9`/`PA10` (`USART1`); LED: `PC6` (or WeAct G474 onboard LED pin); KEY: `PC13`.
- **`rp2350_pico2_{arm,riscv}` (WeAct RP2350A / Pico 2):**
  - Debug UART0: `GP0` TX / `GP1` RX
  - LCD (left header, contiguous): `GP2` SCK, `GP3` MOSI (`SPI0` + DMA), `GP4` RST, `GP5` DC, `GP6` CS, `GP7` Backlight (`PWM3_B`)
  - Encoders (right header, contiguous, adjacent A/B pairs required by PIO): K1 `GP10`/`GP11` (PIO0 SM0) + `GP12` SW; K2 `GP13`/`GP14` (PIO0 SM1) + `GP15` SW
  - Status LED: `GP25`; SWD: dedicated 3/4-pin header; USB-C: dedicated D-/D+ pins.
- **`esp32s3_feather` (Adafruit ESP32-S3 Feather):**
  - LCD: `GPIO35` MOSI, `GPIO36` SCK (`SPI2` + GDMA), `GPIO9` RST, `GPIO10` DC, `GPIO11` CS, `GPIO12` Backlight (`LEDC`)
  - Encoders: K1 `GPIO5`/`GPIO6` (`PCNT0`) + `GPIO14` SW; K2 `GPIO15`/`GPIO16` (`PCNT1`) + `GPIO17` SW
  - LED: `GPIO13` (onboard red LED); Debug UART0: `GPIO43`/`GPIO44` (TX/RX); USB-C OTG: `GPIO19`/`GPIO20` untouched; strapping pins `GPIO0`/`45`/`46` untouched.
- **`esp32p4_pico` (Waveshare ESP32-P4-Pico):**
  - Avoids strapping pins `GPIO34`–`GPIO38` and internal flash/PSRAM lines; assigns contiguous header pins for `SPI2`+GDMA LCD (6 pins), `PCNT0`/`PCNT1` K1+K2 encoders (6 pins), onboard LED, and `UART0` debug.
  - **Bench check before finalizing diagram:** Verify whether the board revision's USB-C port routes to HS USB-OTG or USB Serial/JTAG; if Serial/JTAG, document the 4-pin HS OTG breakout pigtail so `VXD-<UID>` USB-C works out of the box.

---

## 3. Product-Side Changes in `vmx-deck`

### 3.1 Board-Driven CMake Dispatch & Presets
1. **Per-board descriptor (`src/client/boards/<VMXDECK_BOARD>/board.cmake`):**
   - Declares `EMBR_HAL_BACKEND`, `EMBR_OS_BACKEND`, `VMXDECK_BOARD_ID`, `VMXDECK_BOARD_RELEASE_TAG`, and `VMXDECK_BOARD_CONFIG_DIR` (FreeRTOS/HAL/ESP-IDF `sdkconfig.defaults`).
   - Root [`CMakeLists.txt`](../../CMakeLists.txt) includes `src/client/boards/${VMXDECK_BOARD}/board.cmake` before configuring Embr instead of hardcoding `EMBR_HAL_BACKEND=stm32f4`.
2. **CMake presets ([`CMakePresets.json`](../../CMakePresets.json)):**
   - Keep `firmware-debug` / `firmware-release` pointing to `stm32f411ce_blackpill` for backward compatibility.
   - Add per-board presets:
     - `firmware-g474-debug`, `firmware-g474-release`
     - `firmware-pico2-arm-debug`, `firmware-pico2-arm-release`
     - `firmware-pico2-riscv-debug`, `firmware-pico2-riscv-release`
     - `firmware-esp32s3-debug`, `firmware-esp32s3-release`
     - `firmware-esp32p4-debug`, `firmware-esp32p4-release`
3. **Board packages (`src/client/boards/<board>/` & `src/bootloader/boards/<board>/`):**
   - Each board provides `board.cmake`, `board_config.c`, `board_boot.c`, `board_irqs.c` (where applicable), `include/vmxdeck/board/spec.h`, plus `src/bootloader/boards/<board>/` (`flash_map.cmake`, `bl_board.h`, `bl_board.c`, `bl_bsp.c` or ESP-IDF `partitions.csv` + `sdkconfig.defaults`).
   - `rp2350_pico2_arm` and `rp2350_pico2_riscv` share a common `src/client/boards/rp2350_pico2_common/` C source + `spec.h` so pinouts are defined once!
   - `src/client/main.c`, `system_context.c`, `tasks/task_*.c`, `src/client_core/`, and `src/wire_protocol/` require **zero** per-board `#ifdef`s.

### 3.2 Multi-Board Desktop Apps & `AppCore` (`src/app_core/`, `apps/macos/`, `apps/windows/`)
Currently the desktop apps carry only one bundled `client.embr`. Upgrading to multi-board support requires:

1. **`BoardCatalog` (`src/host_service/BoardCatalog.{h,cpp}`):** Add all 6 `KnownBoard` entries and unit tests in `tests/unit/BoardCatalogTest.cpp`.
2. **`AppCore` (`src/app_core/include/vmxdeck/app_core/AppCore.h`, `AppCore.cpp`):**
   - Add `bool setFirmwareDirectory(const std::string &dirPath) noexcept` scanning `*.embr` and indexing valid packages by `header.boardId` (`std::map<uint32_t, BundledPackage>`). Keep `setFirmwarePackage(path)` inserting into the same map for compatibility.
   - Add `FirmwarePackageInfo bundledFirmwareForBoard(uint32_t boardId) const noexcept`.
   - Update `canUpdateFirmware(client)` and `updateFirmware(clientId)` to look up the bundled package matching `client.boardId` (falling back to the sole package only when `client.boardId == 0` for legacy pre-board-ID decks).
   - Add multi-board unit tests in `tests/unit/AppCoreTest.cpp` (two decks of different boards connected simultaneously; each offered only its matching `.embr`; cross-board install refused).
3. **macOS app (`apps/macos/`):**
   - `tools/macos/bundle_app.sh`: copy `$VMXDECK_FIRMWARE_DIR/*.embr` into `VMX Deck.app/Contents/Resources/firmware/` (still supporting single `$VMXDECK_FIRMWARE_PACKAGE` for local single-board builds).
   - `VmxDeckModel.swift` & Settings → Devices view: call `core.setFirmwareDirectory(...)` and query `bundledFirmwareForBoard(client.boardId)` per connected deck.
4. **Windows app (`apps/windows/`):**
   - `VmxDeckBridge`: expose `SetFirmwareDirectory(String^)` and `BundledFirmwareForBoard(uint32_t)`.
   - `VmxDeckModel.cs` & `SettingsDevicesPage`: load `firmware/` directory beside `VmxDeckMixer.exe`; `installer/VmxDeck.iss` installs `firmware\*.embr`.
   - `tools/release/package.py`: bundle all built board `.embr` files into both apps' `firmware/` folders and verify every expected board asset is present before packaging.

### 3.3 Release Packaging & Signing (`tools/release/package.py`, `.github/workflows/release.yml`)
- The `firmware` job in `release.yml` runs a matrix across all 6 firmware targets (`blackpill-f411`, `weact-g474`, `pico2-rp2350-arm`, `pico2-rp2350-riscv`, `esp32s3-feather`, `esp32p4-pico`), signing each `.embr` with `VMXDECK_FIRMWARE_SIGNING_KEY` (key ID 1):
  - `vmxdeck-firmware-<v>-<tag>.embr` (for desktop apps & `server --update-firmware`)
  - `vmxdeck-firmware-<v>-<tag>-full.hex` (STM32 F4/G4 SWD install), `-full.uf2` (RP2350 BOOTSEL install), `-full.bin` (ESP32-S3/P4 `esptool` install)
  - `vmxdeck-firmware-<v>-<tag>.elf` (debug symbols)
- `SHA256SUMS` covers all assets; `embr::boot::ReleaseCatalog` in **Settings → Devices → Other Versions** already filters GitHub releases by `boardReleaseTag`, so multi-board downloads and SHA-256 verification work out of the box!

### 3.4 Workbench (`vmxdeck.py`), Simulator Scripts (`sim/`) & Testing Infrastructure Parity
Every new board must achieve **100% testing coverage parity with `stm32f411ce_blackpill`** across Tiers 1–5, desktop app test suites, tooling tests, and CI workflows:

- **Workbench (`vmxdeck.py`):** Adopt `embr.workbench`'s new board selector (`python3 vmxdeck.py --board <board>` and interactive `m` hotkey):
  - `--build firmware --board <board>` and `--build firmware-all`
  - `--run emu-mock --board <board>` — launches `sim/run_emulator.py --board <board>` with the board's `.repl`/`.resc` (or QEMU bridge for ESP32-S3 if needed) and unmodified `client_front_panel_sim`
  - `--run e2e --board <board>` — runs the full 10-check full-ELF E2E suite on that board
  - `--run boot-e2e --board <board>` — runs the full E1–E14 bootloader E2E suite on that board
  - `--run flash --board <board>` — dispatches to OpenOCD SWD (`blackpill-f411`, `weact-g474`), `picotool`/UF2 or OpenOCD (`pico2-rp2350-*`), or `esptool` (`esp32s3-feather`, `esp32p4-pico`)
  - `--run flash-usb --board <board>` — identical `server --update-firmware` / `embr_boot_tool` USB update flow across all 6 targets!
  - `--run gate-all-boards` — runs build + Tier 5 E2E (`e2e` + `boot-e2e`) across all boards whose toolchains are installed locally.
- **Full Black Pill Test-Coverage Parity Matrix:**
  - **Tiers 1–3 Host Unit Suites (`ctest` on `host-{debug,release,asan,tsan}` & `web` WASM):**
    - `BoardCatalogTest`: validates all 6 board IDs, release tags, and display names.
    - `AppCoreTest`: multi-board `setFirmwareDirectory()`, simultaneous multi-board decks, per-board `bundledFirmwareForBoard()`, cross-board and cross-ISA (`rp2350-arm` ↔ `rp2350-riscv`) refusal, and `ReleaseCatalog` board-tag filtering + `SHA256SUMS` verification for all 6 tags.
    - `ClientFrontPanelSimTest`: `DeckPanelSpec` and `BenchHostConfig` validated across board specs.
  - **Desktop App Test Suites (`macOS.VmxDeckKitTests`, `Windows.VmxDeckBridgeTests`, `Windows.VmxDeckKitTests`):**
    - Expand Swift `FirmwareReleasesTests.swift` / `VmxDeckModelTests.swift` and C# `VmxDeckCoreTests.cs` / `FirmwareReleasesTests.cs` to cover `setFirmwareDirectory` / `SetFirmwareDirectory`, `bundledFirmwareForBoard` / `BundledFirmwareForBoard`, and cross-board/cross-ISA matching across all 6 boards.
  - **Tier 4 Tooling Tests (`Tools.FirmwareTools` — `tests/tools/test_firmware_tools.py`):**
    - Parameterized over **all 6 boards**: flash-map parsing, full-image assembly (`.hex` for F411/G474, `.uf2` for Pico 2 ARM/RISC-V, `-full.bin` + `partitions.csv` for ESP32-P4/S3), and `--dry-run` flashing script output.
  - **Tier 5 Full-ELF Emulation (`sim/`):**
    - `sim/renode/deck_firmware.py --board <board>`: assembles the exact release full image (bootloader + trial client slot) for each board.
    - `sim/renode/run_e2e.py --board <board>`: runs **all 10 checks** (1–7: FreeRTOS boot, ST7789 SPI+DMA flush, UART handshake/snapshot + LED, encoder volume, button mute, Settings PWM backlight, 5 SHA-256 distinct modes, 700 ms long-press sleep/wake; 8–10: USB-C `VXD-<UID>` enumeration, idle suspend → open → sync, sleep > heartbeat → wake → resync) on every board.
    - `sim/renode/run_bootloader_e2e.py --board <board>`: runs **all 14 checks (E1–E14)** on every board (bootloader splash display, 1200-baud touch, Ed25519 `.embr` flashing, power-cut resume, crash rollback, corrupt-data retry, forged signature refusal, and wrong-board / cross-ISA refusal).
    - `sim/bootloader_packages.py --board <board>` & `sim/bootloader_tour.py --board <board>`: narrated headless/GUI bootloader fault-injection tour works for every board.
    - `sim/run_emulator.py --board <board>`: interactive SDL2 `client_front_panel_sim` + `server` works for every board.
  - **CI Reusable Workflows (`.github/workflows/`):**
    - Parameterize `_reusable-firmware.yml` (`board`, building `debug`, `release`, `debug Ninja`, bootloader + test apps, `.embr`, full image, and `picotool info` / `esptool image_info` validators) and `_reusable-renode.yml` (`board`, running both `run_e2e.py` 10-check and `run_bootloader_e2e.py` E1–E14).
    - `ci-ubuntu.yml` runs the full 6-target firmware + Tier 5 E2E matrix on every PR; `ci-macos.yml` and `ci-windows.yml` keep fast Black Pill on PRs and run the full matrix on `main` and nightly schedules.

### 3.5 Hardware Documentation & Wiring Diagrams
- Expand [`docs/topics/hardware.md`](../topics/hardware.md) with a board comparison table and per-board wiring schematics + breadboard diagrams (`docs/wiring_<board>.svg`, `docs/breadboard_<board>.svg`), flashing steps (OpenOCD / `BOOTSEL` UF2 / `esptool`), and udev/driver notes.
- Update [`tools/docs/generate_build_graph.py`](../../tools/docs/generate_build_graph.py), [`docs/topics/build_architecture.md`](../topics/build_architecture.md), [`docs/topics/emulation.md`](../topics/emulation.md), and [`docs/topics/testing_strategy.md`](../topics/testing_strategy.md) as each board lands.

---

## 4. Phased Execution Plan & Automated Exit Gates

All exit gates below run **100% automatically with zero physical hardware attached**. Every new board must pass full-ELF client E2E (10 checks: ST7789 display frames, backlight PWM, K1/K2 quadrature encoders + buttons + 700 ms long-press sleep/wake, USB suspend/resume, real `server` wire protocol) **and** full bootloader E2E (E1–E14: `VXD-` → 1200-baud touch → `VXB-`, Ed25519 `.embr` flashing, splash screen, power-cut recovery, rollback, auto-confirm, and cross-board / cross-ISA refusal) inside Renode (or the `qemu-system-xtensa` bridge for ESP32-S3).

| Phase | Target | Embr Work | VMX Deck Work | Automated Exit Gate (Zero Hardware Required) |
| :---: | :--- | :--- | :--- | :--- |
| **0** | **Foundations (`embr v2.0.0`)** | `hal 2.0.0`, `boot_contract/core 2.0.0` (32-bit erase units, 4/8/256 B granules, strided state words), `lite_dwc2`, `EmbrUsbHostServer.cs`, modular `EmbrFirmwareTarget.cmake`, `embr.workbench` board selector | `board.cmake` dispatch, `BoardCatalog` IDs, multi-board `AppCore::setFirmwareDirectory()`, macOS/Windows `firmware/` bundling, multi-board `AppCoreTest` | `embr` full gate + `PowerCut` 4/8/256 B & strict ECC tests green; `vmx-deck` full `gate` green on `stm32f411ce_blackpill` + multi-board `AppCoreTest` (cross-board refusal) passing with zero regressions |
| **1** | **STM32G474CEU6** (`weact-g474`) | `hal_stm32g4`, `lite_stm32g4`, `boot_port_stm32g4` + display, `board_stm32g474ce_weact`, Renode G4 `.repl` + `EmbrStm32G4Flash.cs` (strict 64-bit ECC `PGSERR`) + `EmbrStm32UsbFs.cs`, OpenOCD G4 install | `boards/stm32g474ce_weact` (client + bootloader), `firmware-g474-*` presets, `stm32g474ce_vmxdeck.repl`, wiring SVGs | `firmware-g474-{debug,release}` + `.embr` + `-full.hex` build cleanly; Embr `renode-boot` (E1–E9) + VMX Deck 10-check E2E + E1–E14 pass in Renode (including USB `VXD-`/`VXB-` descriptor assertions & cross-board F411↔G474 refusal) |
| **2** | **Pico 2 RP2350** (`pico2-rp2350-arm` & `pico2-rp2350-riscv`) | `EmbrPicoSdk.cmake`, `EmbrRiscvToolchain.cmake`, `hal_rp2350` (PIO quadrature + DPRAM USB PCD), `boot_port_rp2350` + UF2 output, Renode RP2350 ARM & RISC-V `.repl` + C# models, workbench `riscv-gcc`/`picotool` prereqs | `boards/rp2350_pico2_{common,arm,riscv}` (client + bootloader), `firmware-pico2-{arm,riscv}-*` presets, `rp2350_vmxdeck.repl`, wiring SVGs | Both ARM & RISC-V presets + `.embr` + `-full.uf2` build cleanly; `picotool info -a` verifies valid `PICOBIN` `IMAGE_DEF` (`ARM-S` vs `RISC-V`); 10-check E2E + E1–E14 pass in Renode for **both** ISAs; cross-ISA (`arm` ↔ `riscv`) `.embr` refusal verified in Renode and `AppCoreTest` |
| **3** | **ESP-IDF + ESP32-P4** (`esp32p4-pico`) | `EmbrEspIdf.cmake`, `hal_espidf` (GPIO/LEDC/PCNT/SPI+GDMA/UART/`lite_dwc2`), `os_espidf`, `boot_port_espidf` (recovery partition + `install_esp.py`), Renode P4 RISC-V `.repl` + `EmbrEspPcnt.cs` + `EmbrEspFlash.cs` + reused `EmbrUsbOtgFs.cs`, workbench `esp-idf` installer | `boards/esp32p4_pico` (client + bootloader `partitions.csv`), `firmware-esp32p4-*` presets, `esp32p4_vmxdeck.repl`, wiring SVGs | `firmware-esp32p4-*` + `.embr` + `-full.bin` build cleanly via ESP-IDF bridge; `esptool image_info` + partition-table checks pass; 10-check E2E + E1–E14 pass in Renode (including `factory` ↔ `ota_0` recovery & rollback) |
| **4** | **ESP32-S3** (`esp32s3-feather`) | `esp32s3` target in `EmbrEspIdf.cmake` + DWC2 `0x60080000` config; spike Renode Xtensa `.repl` (fallback: `qemu-system-xtensa` adapter in `embr.e2e`/`embr.emulator`) | `boards/esp32s3_feather` (client + bootloader `partitions.csv`), `firmware-esp32s3-*` presets, Feather wiring SVGs | `firmware-esp32s3-*` + `.embr` + `-full.bin` build cleanly; `esptool image_info` + partition-table checks pass; 10-check E2E + E1–E14 pass in Renode (or `qemu-system-xtensa` bridge) |
| **5** | **CI Matrix, Multi-Board Releases & Docs** | Embr multi-MCU Ubuntu PR matrix + macOS/Windows `main`/nightly matrix; publish `embr v2.x` releases | Multi-board `ci-ubuntu.yml` + `release.yml` (all 6 `.embr` + `-full.*` + `SHA256SUMS` bundled in macOS DMG & Windows EXE); full docs & build graph refresh | Full multi-board CI matrix green; dry-run `release.yml` produces verified multi-board DMG/EXE/`SHA256SUMS`; simulated multi-board `AppCore` test confirms simultaneous detection and per-board `.embr` selection across all 6 board IDs |

---

## 5. Deferred Hardware Bench Bring-Up (`HARDWARE_PENDING`)

> **Open:** these items remain after the plan's execution; tick them off here as boards are brought up on the bench.

Automated simulation verifies **all** cross-compilation, linker maps, FreeRTOS tasks, HAL register logic against datasheet models, strict ECC/QSPI flash & power-cut state machines, Ed25519 verification, custom USB descriptors, 1200-baud touch, cross-board refusal, desktop bundling, and release packaging.

The items below **cannot** be proved without real silicon and are deferred until physical boards are purchased (non-blocking for autonomous swarm execution):
- [ ] **Real silicon clock & USB PHY electrical bring-up:** Verify crystal/HSI48/CRS tuning, USB-C enumeration timing on physical macOS/Windows USB hubs, and Waveshare ESP32-P4-Pico USB-C routing (HS OTG vs Serial/JTAG pigtail on the purchased board revision).
- [ ] **1st-stage ROM & physical flash install:** Run one-time initial install (`install_bootloader.py` / `BOOTSEL` `.uf2` / `install_esp.py`) on real silicon and verify boot into `client`.
- [ ] **USB-C host discovery & sleep/wake:** Confirm `"VMX Deck Audio Controller"` + `VXD-<UID>` auto-connects in macOS menu bar app, Windows tray app, and `server`, and resyncs cleanly across laptop lid-close / wake.
- [ ] **Real display & encoder signal integrity:** Confirm 40 FPS ST7789 SPI DMA rendering without tearing/crosstalk, smooth `0%–100%` backlight PWM, and zero missed detents or mechanical bounce on physical K1/K2 encoders (including 700 ms long-press sleep/wake).
- [ ] **Physical in-app update & unplug recovery:** Run in-app **Update Firmware** on macOS & Windows (1200-baud touch → `VXB-<UID>` → flash → confirm) and verify mid-flash USB unplug recovers cleanly into bootloader mode.
