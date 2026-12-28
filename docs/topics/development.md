# Development Workflow

Everything is built with CMake presets. [`vmxdeck.py`](../../vmxdeck.py) is
VMX Deck's workbench built on [Embr](https://github.com/kohsh/embr)'s
`embr.workbench` framework (`WorkbenchApp`, `PrereqRegistry`,
`packs.cmake`, `packs.quality`): it installs prerequisites, builds, runs and
tests, with every action also available as a command-line recipe. On startup
(or in standalone simulator/tool scripts), `sim/embr_paths.py` ensures
`.embr/src` is cloned and synced to the pinned `VMXDECK_EMBR_TAG` from
`cmake/VmxDeckEmbr.cmake` (or uses `EMBR_SOURCE_DIR` when developing against a
local Embr checkout).

## The Workbench

![The vmxdeck.py workbench](../workbench_demo.gif)

```console
python3 vmxdeck.py           # the keyboard workbench
python3 vmxdeck.py --plain   # a numbered menu instead
```

- Build actions, the docs, the emulator, the apps and the web mixer, paired
  server and client sessions, standalone tools and the tests are in one list.
- Items whose targets or tools aren't ready are grayed out with a
  `[needs: ...]` badge; `Enter` on one offers to build or install it.
- Keys: `↑`/`↓` (`k`/`j`) move, `Enter` runs, `Tab` switches between Debug
  and Release, `m` switches the active board, `b` picks presets to build, `p`
  opens the prerequisite installer.

## Prerequisites

The workbench checks for these on start and installs what's missing (`p`):

| Prerequisite | Needed for |
| :-- | :-- |
| Git, CMake 3.21 or later, a C++20 compiler | Everything (MSVC and the Windows SDK on Windows, Apple Clang from the Command Line Tools on macOS, GCC or Clang on Linux) |
| libpulse's headers: `libpulse-dev` (Debian, Ubuntu), `pulseaudio-libs-devel` (Fedora) or `libpulse` (Arch) | Host builds on Linux |
| X11's headers: `libx11-dev` and `libxext-dev` (Debian, Ubuntu), `libX11-devel` and `libXext-devel` (Fedora) or `libx11` and `libxext` (Arch) | The front-panel simulator on Linux, unless SDL2 is installed |
| PipeWire, WirePlumber, `pactl` and PulseAudio | `Integration.LinuxMixer` on Linux, skipped without them |
| Python 3 | `vmxdeck.py`, the integration tests and the emulator launcher |
| Arm GNU Toolchain (`arm-none-eabi-gcc`) | ARM firmware builds (Black Pill STM32F411, WeAct STM32G474, Pico 2 ARM). Optional: CMake fetches Arm GNU Toolchain 13.2.rel1 when absent |
| RISC-V GCC Toolchain (`riscv-none-elf-gcc`) | Pico 2 RISC-V (Hazard3) firmware builds. Optional: workbench installs into `.tools/riscv-gcc/` or CMake auto-fetches |
| Raspberry Pi `picotool` | Pico 2 (ARM & RISC-V) UF2 generation, image validation and BOOTSEL flashing. Workbench installs into `.tools/picotool/` |
| ESP-IDF v5.4.5 (with `esptool`) | Waveshare ESP32-P4-Pico and Adafruit ESP32-S3 Feather firmware builds, image validation and flashing. Workbench installs into `.espidf/` |
| Ninja | Required for ESP-IDF firmware builds on every host; optional elsewhere (`--run gate` uses it for CI parity) |
| Renode 1.17 or later | Multi-MCU emulation and end-to-end tests across all six boards |
| OpenOCD (or `probe-rs`, `pyocd`, `dfu-util`) | One-time SWD flashing on STM32F411 / STM32G474 (and optional SWD on Pico 2) |
| Swift 6 | The macOS app (macOS 26 or later; Xcode isn't needed) |
| .NET 10 SDK (or later), and Visual Studio with C++/CLI support and the .NET SDK component | The Windows app. The Visual Studio must have the MSBuild the .NET SDK asks for: Visual Studio 2026 (MSBuild 18) for .NET 10, which needs CMake 4.2 or later |
| Emscripten and Node 22 or later | The web mixer's `.wasm` and its tests. On Windows and Linux the workbench installs emsdk 7.0.5 (the version CI uses) into `.emsdk/`, which the builds find without `EMSDK` set |
| Doxygen and Graphviz | These docs |
| clang-format and clang-tidy | `--run format`, `--run format-check`, `--run lint` |

**On Linux,** the workbench installs system packages with `apt`, `dnf` or `pacman`,
and asks for your password through `sudo`. Tools that distributions ship too old for
this project go into the ignored `.tools/` and `.emsdk/` folders instead, in CI's
versions: clang-format and clang-tidy (from PyPI), Doxygen (on x86-64; its project has
no program for ARM) and Node (which comes with Emscripten). On a bare Ubuntu 24.04 with
Git and Python, `python3 vmxdeck.py --yes --build host-debug` installs what is needed
and builds.

CMake fetches every library with `FetchContent`, using an installed copy when
there is one: Embr (which supplies the firmware HAL/OS/drivers/board/codec,
Embr Boot, Embr Link, simulator libraries, Renode models, and toolchain CMake
recipes), VMX, Asio, Monocypher, Nayuki QR Code generator, CLI11, fmt, FTXUI,
Crow, GoogleTest, SDL2, stm32-cmake, STM32CubeF4/G4 CMSIS and HAL, the
Raspberry Pi Pico SDK, and FreeRTOS-Kernel (ESP-IDF is installed externally
into `.espidf/`). On Windows the STM32 and RP2350 firmware builds work under
the Visual Studio generator too, through Embr's `EmbrFirmwareVsBridge` Ninja
bridge; ESP-IDF presets use Ninja directly.

## Presets

| Preset | Builds |
| :-- | :-- |
| `host-debug`, `host-release` | The host programs, libraries and tests |
| `host-asan`, `host-tsan` | The same, with AddressSanitizer and UBSan, or ThreadSanitizer |
| `firmware-debug`, `firmware-release` | WeAct Black Pill (`stm32f411ce_blackpill`, STM32F411CE): `client.elf` (+ `client.embr`), `vmxdeck_bootloader`, and `vmxdeck_test_app_*` |
| `firmware-g474-debug`, `firmware-g474-release` | WeAct STM32G474CE (`stm32g474ce_weact`, STM32G474CE): `client.elf` (+ `client.embr`), `vmxdeck_bootloader`, and `vmxdeck_test_app_*` |
| `firmware-pico2-arm-debug`, `firmware-pico2-arm-release` | Raspberry Pi Pico 2, ARM (`rp2350_pico2_arm`, RP2350 Cortex-M33): `client.elf` (+ `client.embr`), `vmxdeck_bootloader`, and `vmxdeck_test_app_*` |
| `firmware-pico2-riscv-debug`, `firmware-pico2-riscv-release` | Raspberry Pi Pico 2, RISC-V (`rp2350_pico2_riscv`, RP2350 Hazard3): `client.elf` (+ `client.embr`), `vmxdeck_bootloader`, and `vmxdeck_test_app_*` |
| `firmware-esp32p4-debug`, `firmware-esp32p4-release` | Waveshare ESP32-P4-Pico (`esp32p4_pico`, ESP32-P4, ESP-IDF): `client.elf` / `client.bin` (+ `client.embr`), merged `vmxdeck_bootloader-full.bin`, and `vmxdeck_test_app_*` |
| `firmware-esp32s3-debug`, `firmware-esp32s3-release` | Adafruit ESP32-S3 Feather (`esp32s3_feather`, ESP32-S3, ESP-IDF): `client.elf` / `client.bin` (+ `client.embr`), merged `vmxdeck_bootloader-full.bin`, and `vmxdeck_test_app_*` |
| `web` | The web mixer's `.wasm`, and the C tests under Node (Emscripten) |
| `macos-app` | The macOS app, through SwiftPM |
| `windows-app` | The Windows app, through `dotnet` |

```console
cmake --preset host-debug
cmake --build --preset host-debug --parallel
ctest --preset host-debug
```

The same three commands work for every preset. Host builds also build and
embed the web mixer's `.wasm` when Emscripten is installed.

## Recipes

Every workbench action is also a recipe; `python3 vmxdeck.py --list-recipes`
lists them all. The most used:

```console
python3 vmxdeck.py --check                             # check prerequisites only
python3 vmxdeck.py --board <board> --build standard    # host-debug and the selected board's firmware
python3 vmxdeck.py --board <board> --run e2e           # 10-check Renode end-to-end suite
python3 vmxdeck.py --board <board> --run boot-e2e      # 14-check Renode bootloader suite (E1-E14)
python3 vmxdeck.py --board <board> --run boot-stack    # half of the bootloader's stack is left (not on the ESP32s)
python3 vmxdeck.py --board <board> --run boot-install  # the one-time install, rehearsed in Renode (STM32; needs OpenOCD)
python3 vmxdeck.py --board <board> --run emu-mock      # emulator + SDL2 front panel on the mock mixer
python3 vmxdeck.py --board <board> --run flash         # one-time bootloader + client install (SWD / UF2 / esptool)
python3 vmxdeck.py --board <board> --run flash-usb     # update the client over USB
python3 vmxdeck.py --run paired-tcp-mock               # server and test client over TCP
python3 vmxdeck.py --run web-mixer                     # serve the web mixer on port 8080
python3 vmxdeck.py --run macos-app-open                # build and open the macOS app
python3 vmxdeck.py --run windows-app-open              # build and start the Windows app
python3 vmxdeck.py --run linux-install                 # build the server and set it up on this Linux desktop
python3 vmxdeck.py --run linux-uninstall               # remove it again
python3 vmxdeck.py --run linux-mixer-test              # the server against real PipeWire and PulseAudio servers
python3 vmxdeck.py --run docs                          # build these docs
python3 vmxdeck.py --run format                        # format, then --run format-check
python3 vmxdeck.py --run lint                          # clang-tidy, one process per core
python3 vmxdeck.py --run gate-all-boards               # build + Renode E2E across all boards with installed toolchains
```

## Before Committing

Every change passes the local gate, `python3 vmxdeck.py --run gate` (pass
`--board <board>` to target any board, or `--run gate-all-boards` for all
installed boards; [`AGENTS.md`](../../AGENTS.md)): formatting, the board's
debug and release firmware builds, the host build and tests, both Renode
end-to-end suites, the docs and their site check, clang-tidy and the wasm
tests. `--run gate-full` adds the sanitizer presets, for threading or memory
changes.
