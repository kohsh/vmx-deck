# Changelog

What changed in each release of VMX Deck. Newest first; the downloads are on
[GitHub Releases](https://github.com/kohsh/vmx-deck/releases).

## 0.8.7 - 2026-12-31

### Changed

- **windows app:** The flyout slides up from behind the taskbar when it opens and drops back when
  it closes, as the volume and network flyouts do, and it is acrylic from its first frame (it used
  to show dark grey until it had the focus). With Windows' animation effects off, as over Remote
  Desktop, it appears at once, as the system's own do.

## 0.8.6 - 2026-12-31

### Changed

- **deps:** Update to VMX `v0.6.2`, which fixes a deadlock on Windows: when an output went away
  (a monitor's HDMI audio or a USB device on waking, say), the device list stopped changing,
  sometimes empty, and Quit hung. Native Windows volume controls were unaffected.
- **deps:** Update to Embr `v5.2.0`. Its STM32 app template sorts the C library's assembly and
  constants by member, so the F411's and the G474's clients built on Linux move `memcpy` before
  `strlen` (and printf's padding tables) once, and a client built on Windows has the same layout
  as one built on Linux.

### Added

- **ci:** `layout.yml` checks that the bootloader, its test apps and the client have the same
  layout on every host and with every build tool, and that the linker scripts leave nothing to
  the order of a toolchain archive's members (Embr's `layout.py`). The bootloader writes its
  linker map (`embr_link_map()`); its bytes are unchanged.

### Fixed

- **windows app:** Quit can no longer leave a process behind with no tray icon or window, which
  kept every later launch from opening: the app releases its single-instance lock before it stops
  the audio backend, and ends itself if stopping takes more than 10 s.
- **bootloader:** The STM32 bootloader's script places the C library's and libgcc's assembly
  (`memcpy`, `strlen`) sorted by member. It kept the order of `libc.a`'s members, which
  differs between Arm's Linux and Windows packages of the same toolchain, so a bootloader built
  on Windows had another layout than the released one, built on Linux. The F411's and the
  G474's bootloaders built on Linux move `memcpy` before `strlen` once and keep version 0.1.1:
  the same code, listed in `same_behaviour.txt`.

## 0.8.5 - 2026-12-30

### Changed

- **deck:** The Diagnostics pages have a scroll bar at the right, with one piece for each of the
  five pages, in place of "[2/5]" behind the last value. The stack that each task has left is
  in bytes, as on the CPU page, not in words.

### Fixed

- **deck:** Diagnostics says that the heap is "not used" where the firmware takes nothing from it
  (the Black Pill, the G474 and the Pico 2). It showed "0 B", as if the deck had run out of
  memory.

## 0.8.4 - 2026-12-30

### Changed

- **deps:** Update to Embr `v5.0.0`.
- **bootloader:** The bootloader is 0.1.1. Every release from 0.5.0 to 0.8.3 has a bootloader that
  says 0.1.0, though they differ, so a deck whose bootloader says 0.1.0 may well have all of the
  fixes below. From now on a release whose bootloader changed raises its version
  ([Releasing](docs/topics/releasing.md#the-bootloaders-version)), and CI refuses one that
  doesn't. What it has that 0.5.0's has not, from Embr Boot and VMX Deck:
  - going back to the installed version works after power was lost in the first moments of an
    update; on the Black Pill such an update could fail with `FINISH failed` every time (0.6.3);
  - a version that used up its three trial starts can be installed again (0.6.3);
  - waking up from the app's power-off uses none of the trial starts (0.7.6);
  - the Pico 2's reserves the stack that it uses (0.7.6);
  - the ESP32 boards program an update in 256-byte pages, more than three times as fast in the
    simulator (0.8.2);
  - its code is laid out in name order, so that Ninja and Makefiles give the same image (0.8.3).

  A bootloader stays as it was installed: a deck in use keeps its own, which works with this
  version as before.

### Fixed

- **firmware:** The ESP32 firmware builds on Windows again: 0.8.3's board package lost its
  include folders there. The 0.8.3 downloads aren't affected.
- **tools (`vmxdeck.py`):** On Windows the Renode suites find the bootloader and the other files
  a firmware build makes in its inner Ninja build; the Visual Studio build copies out only
  `client.elf` and `client.bin`, so `gate-all-boards` stopped at the first board's suite.

## 0.8.3 - 2026-12-29

### Changed

- **deps:** Update to Embr `v4.4.0`.
- **firmware:** Ninja and Makefiles give the same firmware, byte for byte, on the F411, the G474
  and the Pico 2 in Arm and RISC-V: the bootloaders' code and data go in by name, not in the order
  of the link line, and the board package's files compile into each image. Nothing that an
  installed deck relies on moves: a bootloader stays as it was installed, and works with this
  version as before.
- **emulator:** The update tests count their limits in the simulated deck's time as well as the
  computer's, so a busy computer no longer makes a deck look like one that doesn't answer.

## 0.8.2 - 2026-12-29

### Changed

- **deps:** Update to Embr `v4.3.0`.
- **emulator:** The emulated deck's panel, serial port and USB sockets, and the test server, take
  any free port and say which, so that two emulators or test runs can go side by side.
  `run_emulator.py` finds the panel's port itself; `--panel-port` is gone. The Python tools say
  which Embr they took (`EMBR_SOURCE_DIR` or the pinned tag), and an ESP32 board's missing mask
  ROM is named with the command that fetches it.

### Fixed

- **bootloader:** On the ESP32 boards the bootloader takes an update faster: it programs 256-byte
  pages, not 4 bytes at a time. In the simulated ESP32-S3 an update of 191 KB takes 4.6 s instead
  of 16.2 s; not measured on a chip. A bootloader stays as it was installed, so this is for new
  installs: an ESP32 deck that is in use keeps its own, and works with this version as before.
  (`programGranuleBytes` is 256; the state words stay 4 bytes apart. Needs Embr's `boot_core`
  2.1.2.)

## 0.8.1 - 2026-12-28

### Changed

- **deps:** Update to Embr `v4.2.0`.

## 0.8.0 - 2026-12-28

### Added

- **firmware:** Diagnostics has a fourth page: how much of the CPU each task uses, on average over
  4 seconds and over a minute, the whole load, and the stack that each task has left.
- **firmware:** A fifth page has the deck's performance: the delay from a knob to the screen, how
  long the mixer's frames take and how many there are, how much of the time the CPU is idle and
  its core stands still, and how often it wakes up.

### Changed

- **firmware:** The deck answers the knobs sooner. It sends the display only the parts of the
  picture that have changed. On the simulated Black Pill a volume step is on the screen after
  14 ms instead of 73, and another item is selected after 28 ms instead of 63.
- **deps:** Update to Embr `v4.1.1`.

## 0.7.6 - 2026-12-28

### Fixed

- **bootloader (Pico 2):** It reserves the stack that it uses. It used 3 KB of 2, which did no
  harm, as nothing else is in that memory.
- **install (WeAct G474):** The new option bytes take effect at once, not at the next power
  cycle. Until then the bootloader had no write protection and refused every update, and after
  it a second install failed.

### Changed

- **deps:** Update to Embr `v4.0.1`.

### Tested

- **bootloader:** The one-time install is rehearsed in Renode, starting from v0.4.0, and the
  bootloader's stack is measured: half is left on every board that has one.

## 0.7.5 - 2026-12-28

### Changed

- **deps:** Update to Embr `v4.0.0`, whose OS interface is new.
- **firmware:** The tasks, their stacks, queues and locks have a fixed place in memory.
  They can no longer fail to start for want of it.

## 0.7.4 - 2026-12-27

### Changed

- **firmware (STM32, Pico 2):** The core stops while the deck has nothing to do. The
  ESP32s did that already. What it saves in current hasn't been measured.
- **deps:** Update to Embr `v3.1.0`. The simulated ESP32-P4 is five times faster again,
  which its update tests need on a slow machine.

### Fixed

- **firmware (ESP32-P4):** The stack of the task that confirms an update was too small and
  overflowed there, 10 s after the first start. The deck either went on with damaged memory
  or, with this version of Embr, stopped and restarted until the update was given up.

## 0.7.3 - 2026-12-26

### Changed

- **deps:** Update to Embr `v3.0.0`. The boards are described by what they need, a pin or
  a frequency, and no longer by register values.
- **emulator:** Every board's machine is Embr's own with the deck's panel on it. The STM32
  and Pico 2 machines were copies.
- **firmware (ESP32):** Stack sizes are in words, as on every board. Embr took them as
  bytes, which the deck had made up for.

### Fixed

- **server:** A firmware update of a slow deck is no longer reported as failed. When the
  deck took longer than 5 s to check the new image, the answer was thrown away, although
  the image was installed.

## 0.7.2 - 2026-12-26

### Fixed

- **firmware (Pico 2):** The deck's millisecond clock keeps time. Small delays of
  its interrupt added up, and it fell behind.
- **firmware (ESP32):** Delays and the millisecond clock use the same timer.
- **server:** A web port that is taken gives the same reason every time.

### Changed

- **deps:** Update to Embr `v2.6.8`.

## 0.7.1 - 2026-12-26

### Fixed

- **server (Linux):** An app that moves to another output while a deck or the
  web mixer shows its level no longer stays on the old device.
- **server (Linux):** After a program let go of a deck's port, another could be
  refused it for as long as a third one had it open.
- **server:** `--web` on a port that is taken fails and says so. It claimed to
  be listening, on port 0, or on Windows shared the port with the other program.
- **server (Windows):** `--tcp` no longer shares a port that another program
  listens on.
- **simulator (Linux):** The front panel's title is readable. Without a display
  the panel says so, where it ran without ever showing a window, and the build
  asks for the headers that a window needs.
- **workbench (Linux):** It checks for and installs the headers of libpulse and
  X11, and no longer accepts a clang-format, clang-tidy, Doxygen or Node that is
  too old. Without Git it says so.

### Added

- **workbench (Linux):** `linux-install`, `linux-uninstall` and
  `linux-mixer-test`, in the menu and as recipes.

### Changed

- **deps:** Update to VMX `v0.6.1` and Embr `v2.6.7`.
- **tests:** The installer, the USB permission check, serial ports on Linux and
  a taken web port are tested.

## 0.7.0 - 2026-12-26

VMX Deck now works on Linux.

### Added

- **server:** The Linux server controls the computer's real sound, on PipeWire
  and PulseAudio. It used to run only with `--mock-mixer`. An app's streams,
  such as a browser's tabs, are one entry. It runs on Ubuntu 22.04 and Debian
  12 or newer, and needs libpulse, which desktops have. This is new: other
  distributions, Bluetooth, headphone jacks and many sound cards are still
  untested, so please report what you find.
- **server:** `server --install` starts it whenever you log in, and offers to
  set up access to decks on USB. `server --uninstall` undoes it.
- **deck, server:** Volumes above 100 %, up to 150 %, with
  `server --max-volume 150` on Linux. Turning the knob up stops at 100 %; to go
  on, pause and turn again. This needs new firmware on the deck. Decks with
  older firmware keep working up to 100 %.
- **deck, web mixer:** A volume above 100 %, set here or by another program,
  shows its real number, highlighted in red. The web mixer's own slider ends at
  100 %.
- **server:** If it may not open a deck's USB port, it says so and how to fix it.

### Changed

- **server, apps:** With more devices or apps than a deck can hold, it now gets
  the default device and those playing first.
- **deps:** Update to VMX `v0.6.0`.

### Fixed

- **release:** The Linux server is built on Ubuntu 22.04. The earlier downloads
  needed a newer C library than most distributions have, and didn't start.

## 0.6.4 - 2026-12-25

### Added

- **release:** Each release comes with a software bill of materials
  (`vmxdeck-0.6.4.spdx.json`, SPDX 2.3). It lists every download with its
  checksum, and every library in it with its version, commit and licence.
- **docs:** `SECURITY.md` says how to report a vulnerability in private, and
  `CONTRIBUTING.md` how to work on a change.

### Fixed

- **release:** The Windows app comes with the licence of every package in it.
  WebView2, Windows ML and the Windows SDK's .NET files, which the Windows App
  SDK brings along, were missing theirs. The release now takes the list from
  the app itself and refuses a package without a licence.

### Changed

- **deps:** Update to Embr `v2.6.5` and VMX `v0.5.4`, which come with bills of
  materials of their own. Fetched libraries and GitHub Actions are pinned to
  commits.

## 0.6.3 - 2026-12-25

### Fixed

- **deck:** A deck no longer gets stuck while syncing. If the end of the
  mixer's state was lost on the way, it ignored its knobs until the desktop
  app gave up on it. It now starts over after a second.
- **deck:** A deck that lost part of the mixer's state asks for it again. It
  used to look ready with an app or a device missing until it reconnected.
- **server, apps:** A volume or mute change made while a deck was syncing no
  longer gets undone on the deck.
- **updates:** Going back to the installed firmware works after power was lost
  in the first moments of an update. Firmware that was unplugged three times
  before it confirmed itself can be installed again; that used to report
  success and change nothing. Updating again right after an update was cut off
  waits for the erase still running. The apps handle all three for decks with
  an older bootloader too.
- **pairing:** A damaged line with an impossible time in the pairing file is
  skipped, like any other damaged line.
- **web mixer:** Only a port may follow a bracketed address in a request's
  `Host`.
- **release:** Every download carries the full licence text of each library
  it contains, and the release refuses one that doesn't.

### Changed

- **deps:** Update to Embr `v2.6.4` and VMX `v0.5.3`. In VMX, an observer that
  throws no longer costs the others their first notifications, and on Windows
  a program's description is read with every offset checked.

## 0.6.2 - 2026-12-21

### Fixed

- **firmware / deps:** Update to Embr `v2.6.0`:
  - Shared `<embr/hal/atomic.h>` and `<embr/hal/mmio.h>` (`hal 2.1.0`) with
    acquire/release atomics on all SPSC RX/TX ring buffers, atomic
    `usbEvents` handling for dual-core ESP32-S3/P4 SMP, tear-resistant USB
    CDC baud reads, and volatile flash/DPRAM copy/zero helpers.
  - Masked USB and UART interrupt-enable / endpoint register RMWs against
    concurrent ISRs across STM32F4, STM32G4, RP2350, and ESP-IDF; fixed
    STM32 GPIO clock-before-`BSRR`, `FLASH->ACR` readbacks, SPI APB RCC
    readbacks, DMA `__DSB()`, `IWDG->SR` waits, and `SCB->VTOR` `__ISB()`.
  - Fixed STM32G4 flash unlock `__ISB()` and debounced `EmbrStm32G4Flash.cs`
    hook plus ESP32-P4 Renode quantum/XIP tuning (`v2.5.5`–`v2.5.6`).
- **client (`system_context.h`):** Remove redundant `volatile` qualifier on
  `dirtyStrips` (already guarded by `embrOsEnterCritical`/`ExitCritical`).

### Changed

- **ci:** Combine per-board firmware builds and Renode E2E runs into single
  jobs, reuse fetched toolchain/SDK downloads across all six boards, cache
  `picotool`/Emscripten/pip wheels, and order longest-running boards first.

## 0.6.1 - 2026-12-21

### Fixed

- **firmware (`stm32g474ce_weact`):** Move Encoder 1's push switch from `PB8`
  (tied to `BOOT0` pull-down and unexposed on the WeAct Long header) to the
  adjacent `PB9` pin.
- **firmware (`esp32p4_pico`):** Move all display and encoder signals off
  unexposed bottom test pads onto the physical 2×20 header with zero-crossing
  1:1 display wiring (`GPIO20`/`21`/`22`/`23`/`26`/`27`) and left-header
  encoders (`GPIO18`–`14`, `GPIO6`), preserving the onboard CH343P USB-C
  `UART0` bridge.
- **sim / ci (`stm32g474ce_weact`):** Update to Embr `v2.5.4`, speeding up
  STM32G474 Renode emulation ~7× (`EmbrStm32G4Flash.cs` dynamic memory-access
  hook) and removing the macOS CI known-failure workaround (#49).

### Changed

- **firmware (`rp2350_pico2_*`, `esp32s3_feather`):** Align right-header
  display pins (`SPI1` `GP27`/`26` + `GP21`–`18` on Pico 2; native FSPI
  `D12`/`D11` + `D10`/`D9`/`D6`/`D5` on ESP32-S3 Feather) and left-header
  encoder order across all six boards for clean dual-breadboard assembly.
- **docs:** Treat all six supported boards as first-class equals across all
  READMEs and topic pages; upgrade `generate_wiring.py` to draw physical
  headers for every board; add dual-30-row breadboard diagrams with
  hole-by-hole tables (`generate_breadboard.py`) for every board; refresh
  all tracked README GIFs and `build_dependency_graph.svg`.
- **tools (`vmxdeck.py`):** Remove STM32F411-only workbench wording, surface
  all multi-MCU prerequisites (including Ninja, RISC-V GCC, picotool, and
  ESP-IDF) with Renode labeled as a multi-MCU emulator, and bundle all built
  boards' `.embr` packages when building the macOS app.

## 0.6.0 - 2026-12-20

### Added

- **firmware:** Five more deck boards beside the Black Pill F411, each with
  its client and USB bootloader, `firmware-<board>-*` presets and a Renode
  twin: the WeAct STM32G474CE (`weact-g474`), the Raspberry Pi Pico 2 RP2350
  as two targets, Arm Cortex-M33 (`pico2-rp2350-arm`) and Hazard3 RISC-V
  (`pico2-rp2350-riscv`), the Waveshare ESP32-P4-Pico (`esp32p4-pico`) and
  the Adafruit ESP32-S3 Feather (`esp32s3-feather`), the ESP32 boards on
  ESP-IDF. Only the Black Pill has been checked on hardware so far
- **apps:** The macOS and Windows apps carry every board's firmware in a
  `firmware/` folder and offer each deck the package for its own board
  (refusing another board's, and the other RP2350 ISA's); `client.embr`
  stays as the Black Pill's
- **tools:** `vmxdeck.py --board <board>` builds, flashes (OpenOCD over SWD,
  picotool over BOOTSEL, or esptool), emulates and e2e-tests any board, and
  `--run gate-all-boards` runs the build and both Renode e2e suites on every
  board whose toolchain is installed
- **release:** Every release ships each board's signed `.embr`, its `-full`
  image (`.hex` for STM32, `.uf2` for RP2350, `.bin` for ESP32) and its
  `.elf`, named by the board's release tag and covered by `SHA256SUMS`;
  packaging refuses a release missing a board or carrying another board's
  package

### Changed

- **deps:** Update to Embr `v2.5.3` (the multi-MCU HAL, Embr Boot ports and
  Renode twins for STM32G4, RP2350 and ESP32-P4/S3, the ESP32-S3 twin's
  update-speed fixes, shared board-support layers, pico-sdk 2.2.0 and the CI
  fixes for GCC 15 and Windows ESP-IDF, and e2e waits that give a slow
  host the whole emulated budget)
- **firmware:** One board package per chip family (`stm32_common`,
  `rp2350_pico2_common`, `esp32_common`), each board keeping only its pins and
  IDs; one board table (`tools/board/boards.py`) drives the tools, the e2e
  runners, packaging and the CI matrices
- **docs:** The hardware page's Wiring section has a tab per board, with a
  schematic `tools/docs/generate_wiring.py` draws from the board packages'
  pins
- **ci:** The firmware build, vendor image checks (`picotool info`,
  `esptool image_info`) and both Renode e2e suites run on all six boards on
  every Ubuntu run; macOS and Windows run the Black Pill on pull requests
  and every board on main, nightly and by hand

## 0.5.3 - 2026-12-17

### Fixed

- **host:** Report the owning host app PID for macOS WebKit XPC helpers
  (`com.apple.WebKit.GPU` / `com.apple.WebKit.WebContent`) so Safari, Mail,
  and Safari Web Apps display their real app icon instead of the generic XPC
  helper icon, and classify staged Cryptex system paths as transient
  (VMX v0.5.2)

## 0.5.2 - 2026-12-16

### Changed

- **deps:** Update to Embr `v1.8.0`, delegating host firmware update
  orchestration (`DeckFirmwareUpdate` over `embr::boot::DeviceUpdater`),
  full-image / SWD bootloader install tooling (`embr.boot.full_image`,
  `embr.boot.install_bootloader`), and generic Embr Boot host tests to Embr

## 0.5.1 - 2026-12-16

### Fixed

- **host:** Hide built-in macOS transient system daemons and CoreServices agents
  (e.g. `PowerChime`, `NotificationCenter`, `ControlCenter`, `avconferenced`,
  `heard`, `QuickLookUIService`, Siri/speech daemons) from the session list while
  keeping their audio in the device peak meter (VMX v0.5.1)
- **host:** Resolve WebKit XPC helpers (`com.apple.WebKit.GPU`) to their host
  app on macOS so Safari and WKWebView apps appear under their own name, icon,
  and volume memory key (VMX v0.5.1)

## 0.5.0 - 2026-12-14

### Added

- **bootloader:** A USB bootloader for the deck (Embr Boot): firmware updates
  over the USB-C cable, signed packages (the release key, key ID 1, beside the
  test key), the deck's button to allow each update, and a trial run that rolls
  back an image that doesn't confirm itself
- **apps:** A Devices settings tab on macOS and Windows: each deck on USB with
  its board, serial number, port, firmware (and whether it is on trial) and
  bootloader; install the bundled firmware (update, reinstall or downgrade) or
  another release from GitHub, checked against its SHA256SUMS and the deck's
  board
- **apps:** Update Firmware for decks older than the firmware the app bundles
- **server:** `--update-firmware` installs a package on a deck
- **wire_protocol:** CLIENT_INFO: the deck reports its firmware and bootloader
  versions and its board
- **tools:** `install_bootloader.py`, the one-time install of the bootloader
  over SWD (CMSIS-DAP or ST-Link); releases ship the full image, the `.embr`
  package and the `.elf`
- **sim:** The emulator and the Renode suites run the deck through its
  bootloader, with a narrated bootloader tour
- **host:** Remember each app's volume

### Fixed

- **tools:** Drive an ST-Link over hla_swd in `install_bootloader.py`
- **cmake:** Treat an empty FETCHCONTENT_SOURCE_DIR_EMBR as unset
- **docs:** Generate the build graph again

## 0.4.0 - 2026-12-12

### Added

- **host:** System Sounds on macOS: alerts and sound effects are one "System
  Sounds" session with the Sound settings icon, always listed on the device
  macOS plays them on (VMX v0.3.0)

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
