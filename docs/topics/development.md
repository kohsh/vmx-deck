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
  and Release, `b` picks presets to build, `p` opens the prerequisite
  installer.

## Prerequisites

The workbench checks for these on start and installs what's missing (`p`):

| Prerequisite | Needed for |
| :-- | :-- |
| Git, CMake 3.21 or later, a C++20 compiler | Everything (MSVC and the Windows SDK on Windows, Apple Clang from the Command Line Tools on macOS, GCC or Clang on Linux) |
| Python 3 | `vmxdeck.py`, the integration tests and the emulator launcher |
| Arm GNU Toolchain (`arm-none-eabi-gcc`) | The firmware. Optional: CMake fetches Arm GNU Toolchain 13.2.rel1 when it's absent |
| Renode 1.17 or later | The emulator and the end-to-end tests |
| OpenOCD (or `probe-rs`, `pyocd`, `dfu-util`) | Flashing a real board |
| Swift 6 | The macOS app (macOS 26 or later; Xcode isn't needed) |
| .NET 10 SDK (or later), and Visual Studio with C++/CLI support and the .NET SDK component | The Windows app. The Visual Studio must have the MSBuild the .NET SDK asks for: Visual Studio 2026 (MSBuild 18) for .NET 10, which needs CMake 4.2 or later |
| Emscripten and Node 22 or later | The web mixer's `.wasm` and its tests. On Windows and Linux the workbench installs emsdk 7.0.5 (the version CI uses) into `.emsdk/`, which the builds find without `EMSDK` set |
| Doxygen and Graphviz | These docs |
| clang-format and clang-tidy | `--run format`, `--run format-check`, `--run lint` |
| Ninja | Optional: `--run gate` also builds and tests with it, as CI does |

CMake fetches every library with `FetchContent`, using an installed copy when
there is one: Embr (which supplies the firmware HAL/OS/drivers/board/codec,
Embr Boot, Embr Link, simulator libraries, Renode models, and toolchain CMake
recipes), vmx, Asio, Monocypher, Nayuki QR Code generator, CLI11, fmt, FTXUI,
Crow, GoogleTest, SDL2, stm32-cmake, STM32CubeF4's CMSIS and HAL, and
FreeRTOS-Kernel. On Windows the firmware builds under the Visual Studio
generator too, through Embr's `EmbrFirmwareVsBridge` Ninja bridge.

## Presets

| Preset | Builds |
| :-- | :-- |
| `host-debug`, `host-release` | The host programs, libraries and tests |
| `host-asan`, `host-tsan` | The same, with AddressSanitizer and UBSan, or ThreadSanitizer |
| `firmware-debug`, `firmware-release` | `client.elf` (plus `client.embr` when `EMBR_BOOT_TOOL` is set), `vmxdeck_bootloader` (`.elf`/`.bin`/`.hex`), and `vmxdeck_test_app_*` for the STM32F411CE |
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
python3 vmxdeck.py --check                   # check prerequisites only
python3 vmxdeck.py --build standard          # host-debug and firmware-debug
python3 vmxdeck.py --run e2e                 # the Renode end-to-end tests
python3 vmxdeck.py --run emu-mock            # the emulator on the mock mixer
python3 vmxdeck.py --run flash               # bootloader + client over SWD (once)
python3 vmxdeck.py --run flash-usb           # update the client over USB
python3 vmxdeck.py --run paired-tcp-mock     # server and test client over TCP
python3 vmxdeck.py --run web-mixer           # serve the web mixer on port 8080
python3 vmxdeck.py --run macos-app-open      # build and open the macOS app
python3 vmxdeck.py --run windows-app-open    # build and start the Windows app
python3 vmxdeck.py --run docs                # build these docs
python3 vmxdeck.py --run format              # format, then --run format-check
python3 vmxdeck.py --run lint                # clang-tidy, one process per core
```

## Before Committing

Every change passes the local gate, `python3 vmxdeck.py --run gate`
([`AGENTS.md`](../../AGENTS.md)): formatting, both firmware builds, the host
build and tests, both Renode end-to-end suites, the docs and their site check,
clang-tidy and the wasm tests. `--run gate-full` adds the sanitizer presets,
for threading or memory changes.
