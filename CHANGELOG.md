# Changelog

What changed in each release of VMX Deck. Newest first; the downloads are on
[GitHub Releases](https://github.com/kohsh/vmx-deck/releases).

## 0.4.0 - 2026-12-12

### Added

- **host:** System Sounds on macOS: alerts and sound effects are one "System
  Sounds" session with the Sound settings icon, always listed on the device
  macOS plays them on (vmx v0.3.0)

## 0.3.0 - 2026-12-12

### Added

- **apps:** Serve the web mixer by default
- **apps:** Settings, Add Device and Quit as menu rows on macOS

### Fixed

- **firmware:** Keep the USB configuration across suspend, so the deck
  reconnects when the host wakes from sleep
- **server:** Reconnect a deck whose session lapsed while the host slept

## 0.2.0 - 2026-12-12

### Added

- Pair network clients before they connect, by code, QR or approval
- Encrypt network clients' connections
- Approve devices from the menu bar and tray, and add them there
- **apps:** Settings in General, Network and Paired Devices tabs

### Fixed

- Send secure transport bytes outside their locks

## 0.1.2 - 2026-12-12

### Fixed

- **apps:** Open the tray flyout above other windows
- **apps:** A sharp faders tray icon on Windows, as on macOS
- **vmxdeck:** Install and check every Windows prerequisite
- **cmake:** Build with CMake 4.4

## 0.1.1 - 2026-12-12

### Fixed

- **release:** Embed the web client in every released host build

## 0.1.0 - 2026-12-12

The first release.

### Added

- The hardware deck: firmware for a Black Pill STM32F411 with a 320x240
  screen and two knobs, connected over USB-C
- The host server, which mirrors the computer's audio devices and app sessions
  to the deck and applies its volume and mute changes
- A macOS menu bar app and a Windows tray app
- A web mixer for phones and other computers, served by the host
- Installers, a command-line server for macOS, Windows and Linux, and
  firmware images
