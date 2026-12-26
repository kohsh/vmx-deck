# <img src="docs/logo.svg" alt="" width="40" align="top"> VMX Deck

[![Ubuntu CI](https://github.com/kohsh/vmx-deck/actions/workflows/ci-ubuntu.yml/badge.svg)](https://github.com/kohsh/vmx-deck/actions/workflows/ci-ubuntu.yml)
[![macOS CI](https://github.com/kohsh/vmx-deck/actions/workflows/ci-macos.yml/badge.svg)](https://github.com/kohsh/vmx-deck/actions/workflows/ci-macos.yml)
[![Windows CI](https://github.com/kohsh/vmx-deck/actions/workflows/ci-windows.yml/badge.svg)](https://github.com/kohsh/vmx-deck/actions/workflows/ci-windows.yml)
[![Windows App CI](https://github.com/kohsh/vmx-deck/actions/workflows/ci-windows-app.yml/badge.svg)](https://github.com/kohsh/vmx-deck/actions/workflows/ci-windows-app.yml)
[![Docs](https://github.com/kohsh/vmx-deck/actions/workflows/docs.yml/badge.svg)](https://kohsh.github.io/vmx-deck/)

VMX Deck is a volume mixer for your desk. It shows every audio device on your
computer and every app playing on it, each with its own volume, mute and live
level meter, and lets you control them from a menu bar or tray app, from a
dedicated hardware deck with a screen and two knobs, or from a phone.

It is built on [`vmx`](https://github.com/kohsh/vmx) (per-app volume control on
macOS CoreAudio, Windows WASAPI, and PipeWire and PulseAudio on Linux) and [`Embr`](https://github.com/kohsh/embr)
(the embedded firmware HAL, OS, drivers, board support, frame codec, USB
bootloader, Embr Link encrypted networking and pairing, Renode digital-twin
models and simulator libraries, and the `embr.workbench` Python framework
behind `vmxdeck.py`).

## Download

Get the latest release from the
[Releases page](https://github.com/kohsh/vmx-deck/releases/latest): a disk
image for macOS, an installer for Windows, the server for
[Linux](#linux) (and for the command line elsewhere), and the deck's firmware. The release notes say how to open
the apps, which aren't code-signed yet. What changed in each release is in
[CHANGELOG.md](CHANGELOG.md).

## Desktop Apps

The desktop app is the hub: it controls the mixer itself and serves the
off-host clients below. Both apps are built on the same C++ core.

| macOS menu bar app | Windows tray app |
| :---: | :---: |
| <img src="docs/macos_menu_bar.png" alt="VMX Deck's menu bar panel" width="340"> | <img src="docs/windows_tray.png" alt="VMX Deck's tray flyout on Windows" width="340"> |
| macOS 26 or later, in Swift. [More](apps/macos/README.md) | Windows 10 2004 or later, in WinUI 3. [More](apps/windows/README.md) |

Each app's settings turn on the serial port for hardware decks, network
clients and the web mixer. **Add Device…** in the panel or flyout pairs a
phone, tablet or computer, and a device waiting to be let in shows up there
with **Approve** (see [Pairing](#pairing)).

### Linux

Linux has no app of its own. The server runs in the background, and the web
mixer is its screen. Unpack `vmxdeck-server-<version>-linux-x64.tar.gz` and run:

```console
./server --install                    # start whenever you log in; offers to set up USB access
./server --install --max-volume 150   # the same, and allow volumes up to 150 %
```

<img src="docs/linux_web_mixer.png" alt="The web mixer on Ubuntu, with a volume of 130 % highlighted in red" width="480">

Then plug in a deck, or open <http://127.0.0.1:8080>. It needs PipeWire or
PulseAudio, and is tested on Ubuntu 22.04 and 24.04 and Debian 12.
[More](src/server/README.md#on-linux)

## Off-Host Clients

### The Hardware Deck

A microcontroller board with a 320×240 IPS screen (`GMT020-02`, ST7789VW) and
two push-button rotary encoders, plugged in over USB. It runs FreeRTOS and has
five screens: a mixer list, a big level meter, a fader bank, settings and link
diagnostics. [More](src/client/README.md)

Six board targets are supported as first-class equals — the desktop apps and
`server` treat them all alike, matching each board's signed `.embr` update
package by board ID ([Hardware](docs/topics/hardware.md)):

| Board (`VMXDECK_BOARD`) | MCU | ISA | One-Time Install |
| :-- | :-- | :-- | :-- |
| WeAct Black Pill (`stm32f411ce_blackpill`) | STM32F411CEU6 | Arm Cortex-M4F | SWD (`-full.hex`) |
| WeAct STM32G474CE (`stm32g474ce_weact`) | STM32G474CEU6 | Arm Cortex-M4F | SWD (`-full.hex`) |
| Raspberry Pi Pico 2, ARM (`rp2350_pico2_arm`) | RP2350 | Arm Cortex-M33 | BOOTSEL UF2 (`-full.uf2`) |
| Raspberry Pi Pico 2, RISC-V (`rp2350_pico2_riscv`) | RP2350 | Hazard3 RISC-V | BOOTSEL UF2 (`-full.uf2`) |
| Waveshare ESP32-P4-Pico (`esp32p4_pico`) | ESP32-P4 | RISC-V (2 cores) | `esptool` (`-full.bin`) |
| Adafruit ESP32-S3 Feather (`esp32s3_feather`) | ESP32-S3 | Xtensa LX7 (2 cores) | `esptool` (`-full.bin`) |

![The hardware deck's screens](docs/firmware_modes.png)

### The Web Mixer

Any phone or tablet on the same Wi-Fi can be a volume remote. The page runs
the same C client code as the hardware deck, compiled to WebAssembly. It is
on by default, and a browser must pair before it can control anything.
[More](src/web_client/README.md)

<p align="center"><img src="docs/web_mixer.png" alt="The web mixer on a phone-sized screen" width="340"></p>

### Pairing

Clients on the network (web browsers, and wire clients over TCP) must pair
with the desktop app before they connect. The deck over USB and clients on
the same computer need not. There are two ways:

- **Scan or type a code.** Choose **Add Device…** in the menu bar panel or
  tray flyout (or Settings → Paired Devices). It shows a QR code and a
  six-digit code, valid for five minutes. Scanning the QR code opens the web
  mixer and pairs at once; or open the web mixer's address and type the code.
- **Approve it on the computer.** Open the web mixer's address on the phone.
  While it waits for a code, the panel or flyout lists it as "*iPhone ·
  Safari* wants to pair", with its address, and **Approve** lets it in.

Either way the browser keeps a token and connects on its own from then on;
**Revoke** under Paired Devices forgets it. Every connection from the
network is encrypted, and a browser paired by QR code checks it is talking
to the same computer each time. See [Security](docs/topics/security.md).

## Quick Start

![The vmxdeck.py workbench](docs/workbench_demo.gif)

```console
python3 vmxdeck.py
```

[`vmxdeck.py`](vmxdeck.py) (built on Embr's `embr.workbench`) opens a
keyboard-driven workbench for building, running and testing everything here. On
first run it checks for these and offers to install what's missing (Homebrew on
macOS, apt, dnf or pacman on Linux, winget or Chocolatey on Windows):

- **Required:** Git, CMake 3.21 or later, a C++20 compiler
- **Firmware:** Arm GNU Toolchain (`arm-none-eabi-gcc`, for STM32F4/G4 & Pico 2 ARM), RISC-V GCC (`riscv-none-elf-gcc`, for Pico 2 RISC-V), `picotool` (Pico 2 UF2), Ninja & ESP-IDF (`esptool`, for ESP32-P4/S3)
- **Simulator:** Renode (multi-MCU emulator for all six supported boards)
- **Flashing:** OpenOCD (STM32 SWD), `picotool` (Pico 2 BOOTSEL UF2), `esptool` (ESP32)
- **Linux:** the headers of libpulse and X11, and PipeWire for its mixer test
- **Apps:** Swift 6 (macOS), the .NET 10 SDK (Windows), Emscripten and Node (web mixer)
- **Docs and code quality:** Doxygen and Graphviz, clang-format and clang-tidy

CMake fetches the libraries itself (Embr, vmx, Asio, Monocypher, Nayuki QR Code
generator, CLI11, fmt, FTXUI, Crow, GoogleTest, SDL2, FreeRTOS, STM32CubeF4/G4,
and the Pico SDK), and the Arm/RISC-V toolchains too if they aren't installed
(ESP-IDF installs into `.espidf/` via the workbench). Pass `--board <board>`
(or press `m` in the workbench) to select any of the six boards. See
[Development Workflow](docs/topics/development.md) for the presets and the
command-line recipes.

## Hardware Simulator

The firmware runs unmodified in [Renode](https://renode.io/), a multi-MCU
emulator supporting all six deck boards (STM32F4, STM32G4, RP2350 ARM &
RISC-V, ESP32-P4, ESP32-S3), using Embr's digital-twin peripheral models
(`EmbrSt7789`, `EmbrQuadEncoder`, `EmbrRp2350PioEncoder`, `EmbrEspPcnt`,
`EmbrPanelBridge`, and each family's USB and flash twins) and a virtual front
panel built on Embr's `embr::sim_panel` and `embr::boot_bench` showing the
screen, knobs and host controls. It is the same firmware a deck runs, started
by the same USB bootloader, with no simulator-only code.

| Simulator | Actual hardware |
| :---: | :---: |
| <img src="docs/emulator_demo.gif" alt="The firmware running in Renode" width="340"> | <img src="docs/hardware_deck.jpg" alt="An example deck on a breadboard: MCU board, 320x240 screen and two rotary encoders" width="340"> |
| The same firmware, unmodified, in the emulator | Example bench build on a breadboard, over USB-C |

```console
python3 sim/run_emulator.py --mock-mixer                  # default board
python3 sim/run_emulator.py --board <board> --mock-mixer  # any of the 6 boards
```

It runs on macOS, Linux and Windows. See [Emulation](docs/topics/emulation.md).

## Building the Deck

Every supported board has a physical-header wiring schematic and a two-30-row
breadboard layout in [Hardware](docs/topics/hardware.md), alongside the parts
list and per-board flashing guide.

![Example breadboard wiring](docs/breadboard_wiring_diagram.svg)

## Documentation

The [documentation site](https://kohsh.github.io/vmx-deck/) has the
developer guides and the reference for every app, program and library:

- [Architecture](docs/topics/architecture.md): how the pieces fit together
- [Development Workflow](docs/topics/development.md): building, presets and `vmxdeck.py`
- [Testing Strategy](docs/topics/testing_strategy.md): the test tiers and CI
- [Hardware](docs/topics/hardware.md) and [Emulation](docs/topics/emulation.md)
- [Host server](src/server/README.md) and [test client](src/server_test_client/README.md): running without an app
- [Build Architecture](docs/topics/build_architecture.md) and [Coding Style](docs/topics/coding_style.md)
- [Releasing](docs/topics/releasing.md): packaging, installers, signing and publishing a release

## Contributing and Security

See [CONTRIBUTING.md](CONTRIBUTING.md); coding agents start at [`AGENTS.md`](AGENTS.md).
Please report vulnerabilities in private, as [SECURITY.md](SECURITY.md) describes.

## Licence

MIT ([LICENSE](LICENSE)). The downloads contain other projects' software, listed
in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Each release says exactly what is in each
file in a software bill of materials (`vmxdeck-<version>.spdx.json`).
