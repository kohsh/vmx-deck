# <img src="docs/app_icon.png" alt="" width="40" align="top"> VMX Deck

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
macOS CoreAudio and Windows WASAPI) and [`Embr`](https://github.com/kohsh/embr)
(the embedded firmware HAL, OS, drivers, board support, frame codec, USB
bootloader, Embr Link encrypted networking and pairing, Renode digital-twin
models and simulator libraries, and the `embr.workbench` Python framework
behind `vmxdeck.py`).

## Download

Get the latest release from the
[Releases page](https://github.com/kohsh/vmx-deck/releases/latest): a disk
image for macOS, an installer for Windows, the command-line server for macOS,
Windows and Linux, and the deck's firmware. The release notes say how to open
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

## Off-Host Clients

### The Hardware Deck

An STM32F411 "Black Pill" board with a 320×240 screen and two push-button
knobs, plugged in over USB-C. It runs FreeRTOS and has five screens: a mixer
list, a big level meter, a fader bank, settings and link diagnostics.
[More](src/client/README.md)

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
- **Firmware:** the Arm GNU Toolchain (`arm-none-eabi-gcc`)
- **Simulator:** Renode
- **Flashing:** OpenOCD
- **Apps:** Swift 6 (macOS), the .NET 10 SDK (Windows), Emscripten and Node (web mixer)
- **Docs and code quality:** Doxygen and Graphviz, clang-format and clang-tidy

CMake fetches the libraries itself (Embr, vmx, Asio, Monocypher, Nayuki QR Code
generator, CLI11, fmt, FTXUI, Crow, GoogleTest, SDL2, FreeRTOS, the STM32 HAL
and CMSIS), and the Arm toolchain too if it isn't installed. See
[Development Workflow](docs/topics/development.md) for the presets and the
command-line recipes.

## Hardware Simulator

The firmware runs unmodified in [Renode](https://renode.io/), an emulator of
the STM32 chip, using Embr's digital-twin peripheral models (`EmbrSt7789`,
`EmbrQuadEncoder`, `EmbrPanelBridge`, `EmbrUsbOtgFs`, `EmbrStm32F4Flash`) and
a virtual front panel built on Embr's `embr::sim_panel` and `embr::boot_bench`
showing the screen, knobs and host controls. It is the same firmware a deck
runs, started by the same USB bootloader, with no simulator-only code.

| Simulator | Actual hardware |
| :---: | :---: |
| <img src="docs/emulator_demo.gif" alt="The firmware running in Renode" width="340"> | <img src="docs/hardware_deck.jpg" alt="The deck on a breadboard: a Black Pill, the screen and two knobs" width="340"> |
| The same firmware, unmodified, in the emulator | On a breadboard, plugged in over USB-C |

```console
python3 sim/run_emulator.py --mock-mixer
```

See [Emulation](docs/topics/emulation.md).

## Building the Deck

The deck fits on two 30-row breadboards. The full wiring, parts list and
flashing guide are in [Hardware](docs/topics/hardware.md).

![Breadboard wiring](docs/breadboard_wiring_diagram.svg)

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

Contributors and coding agents start at [`AGENTS.md`](AGENTS.md).
