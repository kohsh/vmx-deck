# Embr Framework Plan

**Status:** done (archived 2026-12-14). Phase 1 split Embr out as
[`kohsh/embr`](https://github.com/kohsh/embr) (v1.0.0), and phase 2 moved the
deck onto Embr Boot (v1.1.0 to v1.2.1). The deck fetches Embr at a release
tag (`cmake/VmxDeckEmbr.cmake`). Paths below such as `src/embr/` describe
the tree before the split. The host-side libraries that come next are in
[`2026-12-14_reuse_extraction_plan.md`](2026-12-14_reuse_extraction_plan.md).

## Goal

**Embr** (embedded reuse) becomes its own repository, `kohsh/embr`: every
reusable piece of embedded development infrastructure, under one namespace
and with strict per-module versions. That covers the OS interface, the HAL
interfaces (lite and regular), the drivers, the bootloader, and the host-side
tooling that builds, emulates and tests firmware (CMake recipes, Renode
models, Python scripts).

`vmx-deck` then holds only what is the VMX Deck's: its firmware app, its
protocol and mixer, its host apps, its board's wiring, and its own tests.
It pulls Embr in with CMake's `FetchContent`, pinned to a release tag.

Nothing in Embr names a product. Board wiring lives with the product (as
the Black Pill's BSP does today), or, for common boards, in Embr's board
packages with no product values in them.

## Naming

| Kind | Rule | Example |
| :-- | :-- | :-- |
| Folder | `src/<part>/<lib>` in the Embr repository (`src/embr/<part>/<lib>` until the split); the folder path joined by `_` is the target's name | `src/boot/core`, `src/os/freertos` |
| CMake target | `embr_<part>_<lib>`, alias `embr::<part>_<lib>` | `embr_boot_core`, `embr::boot_core` |
| Include | `<embr/<part>/<lib>/<file>.h>` | `<embr/boot/core/bl_session.h>` |
| C symbol | `embr<Part><Name>` / `EMBR_<PART>_<NAME>` | `embrBootSessionFeed`, `EMBR_BOOT_CMD_BEGIN` |
| C++ namespace | `embr::<part>` | `embr::boot::Updater` |
| Doxygen group | `embr_<part>_<lib>` | `embr_boot_core` |
| Module version macro | `EMBR_<MODULE>_VERSION_{MAJOR,MINOR,PATCH}` | `EMBR_OS_VERSION_MINOR` |

On-the-wire values carry no product either: `"EMFW"` images, `"EMBL"` info
block, `"EMMB"` mailbox, `EB` frame sync, `.embr` packages.

## Done

1. **Embr Boot moved in** (from `src/bootloader/`): image, protocol,
   contract, core, update (host) and tool (host), with new magic values and
   package extension.
2. **The product is split out**: the VMX Deck's identity (screen text, USB
   strings and IDs, board ID, keys, policies) lives in `src/bootloader/`; the
   tool takes no defaults from the deck's board.
3. **A lite HAL**, `embr::boot_port_stm32f4`: register-level chip services,
   flash, clocks, the update button and a fixed USB CDC device, with no ST
   HAL, no USB stack and no registered callbacks. Every pin, clock and
   peripheral comes from the board's `embrBootBsp_t`; the Black Pill's is
   `vmxdeck::bootloader_bsp`.
4. **The display is an opt-in**: `embr::boot_port_stm32f4_display`, linked
   only by a product that wants a screen; the deck opts in with
   `VMXDECK_BL_DISPLAY` (ON).

Flash used by the bootloader (release build):

| Build | Flash |
| :-- | :-- |
| Before (platform layer on `client_hal`, `serial_usb`, ST HAL) | about 42 KB |
| Lite HAL with the screen (the deck) | 26.1 KB |
| Lite HAL, no screen | 22.9 KB |

Of the 26.1 KB, Monocypher's Ed25519 and SHA-512 take about 10.5 KB, the
core about 4.1 KB, the whole port (chip, flash, clocks, button and USB)
about 3.9 KB, and the display about 2.2 KB plus the deck's screen text.

Moving the deck's own firmware and host apps onto the bootloader is a
separate plan: [Bootloader Adoption](2026-12-13_bootloader_adoption_plan.md).

## What moves to Embr

### Firmware libraries

| Today | Embr module | Generic? | Notes |
| :-- | :-- | :-- | :-- |
| COBS, CRC-16 and the frame layer (`frame.c`) in `wire_protocol` | `embr::codec` | yes | Byte stuffing, checksums and frames (type, length, payload, CRC); the deck's messages (`codec.c`, `vmx_serial_if.h`) stay in `wire_protocol`, which then depends on `embr::codec` |
| `client_os` (`os.h`, 25 calls; FreeRTOS backend) | `embr::os`, `embr::os_freertos` | yes | The interface and each backend are separate modules with separate versions |
| `client_hal` interfaces (gpio, pwm, quad_timer, spi, system, timebase, uart, usb_pcd) | `embr::hal` | yes | The regular HAL: ops tables, for apps under an RTOS |
| `client_hal/stm32f4` (on ST's HAL) and `client_hal/host` | `embr::hal_stm32f4`, `embr::hal_host` | yes | Backends of `embr::hal` |
| `embr::boot_port_stm32f4` (pin, clock, flash, chip, usb_cdc) | `embr::lite_stm32f4` | yes | The lite HAL, no longer bootloader-only: any small image can use it; Embr Boot's port becomes a thin adapter over it, plus its display |
| `client_drivers` (backlight, encoder, led, serial_uart, serial_usb, st7789) | `embr::drv_<name>`, one module each | yes | One module per driver, so each declares exactly the OS and HAL versions it needs |
| `board_spec` and `src/client/boards/stm32f411ce_blackpill` | `embr::board_<name>` for the bare board; the deck keeps its wiring | split | The Black Pill's clocks, pins and memory map are generic; which pin drives the deck's LCD is the deck's |
| Embr Boot (`src/embr/boot/*`) | `embr::boot_*` | yes | Already done; moves as is |
| `client_core`, `client_auth`, `secure_channel`, mixer, server, apps | stay | no | The VMX Deck itself |

### Lite and regular HAL together

The two HALs serve different images and stay separate interfaces:

- **`embr::hal`** (regular): runtime-configured objects behind ops tables,
  ISRs forwarded through registered callbacks, built on the vendor HAL.
  For apps with an RTOS, many peripherals and room to spare.
- **`embr::lite_<chip>`** (lite): register-level, configured by a const BSP
  struct, handlers defined by name, no vendor HAL. For bootloaders, test
  apps and small images.

Where both need the same register code (pin set-up, flash programming,
clock start-up), the regular backend may call the lite module, never the
reverse. That shares the risky code without making the lite HAL heavier.

### Host-side infrastructure

What's in this repository today, and how much of each is generic:

| Today | Lines | Verdict | Embr home |
| :-- | --: | :-- | :-- |
| `cmake/VmxDeckArmToolchain.cmake` | 174 | generic: finds or fetches the Arm toolchain | `cmake/EmbrArmToolchain.cmake` |
| `cmake/VmxDeckFirmwareTarget.cmake` | 45 | generic: stm32-cmake and CPU flags by HAL backend | `cmake/EmbrFirmwareTarget.cmake` |
| `cmake/VmxDeckWarnings.cmake` | 149 | generic: the strict warning sets and fatal link warnings | `cmake/EmbrWarnings.cmake` |
| `cmake/VmxDeckFirmwareVsBridge.cmake` | 162 | generic: Windows firmware builds through Ninja | `cmake/EmbrFirmwareVsBridge.cmake` |
| `cmake/VmxDeckMonocypher.cmake` | 28 | generic (Embr Boot needs it) | `cmake/EmbrMonocypher.cmake` |
| `cmake/VmxDeckHostDeps.cmake` | 39 | split: CLI11 and fmt are generic; VMX is the deck's | CLI11 and fmt only |
| `cmake/VmxDeckWebTarget.cmake` | 58 | the deck's (the web mixer's Emscripten build) | stays |
| `tools/cmake/embed_files.cmake`, `copy_headers.cmake` | | generic | `cmake/` |
| `_vmxdeck_bl_size_copy` and the info-block CRC (bootloader CMake) | | generic | Embr Boot's CMake helpers: `embr_boot_add_image()`, `embr_boot_pack()` |
| `sim/renode/VmxDeckUsbOtgFs.cs` | 720 | generic: the DWC2 device controller and the computer on the far side of the cable (enumeration, CDC, the touch, sleep and wake) | `renode/EmbrUsbOtgFs.cs` |
| `sim/renode/VmxDeckFlashController.cs` | 227 | generic: the F411's sector map, slow erases, strict programming | `renode/EmbrStm32F4Flash.cs` |
| `sim/renode/VmxDeckFrontPanel.cs` | 635 | split: an ST7789 panel, quadrature encoders, a PWM and LED readout, and the TCP frame bridge, wired the deck's way | Generic `EmbrSt7789.cs`, `EmbrQuadEncoder.cs` and `EmbrPanelBridge.cs`; the deck's platform file composes them |
| `sim/renode/stm32f411ce_vmxdeck.repl` | | split: the Black Pill (memories, timer clocks, the DMA request) is generic; the panel on SPI1 is the deck's | `renode/boards/stm32f411ce_blackpill.repl`; the deck's `.repl` adds its panel |
| `sim/run_emulator.py` | 250 | mostly generic: launch Renode, wait for ports, open the USB port, bridge sockets | `python/embr/emulator.py`; the deck adds its server |
| `sim/renode/run_e2e.py` | 643 | split: the harness (Renode control, waits, frame capture, PPM snapshots, the USB command port) is generic; the ten checks are the deck's | `python/embr/e2e.py`; the checks stay |
| `sim/renode/run_bootloader_e2e.py` | 346 | generic once the board's test apps and BSP are parameters | Embr Boot's own e2e suite, run in Embr's CI on its reference board |
| `sim/bootloader_packages.py`, `sim/bootloader_tour.py` | 312 | packages: generic; the tour: the deck's (its captions and panel) | packages to Embr Boot; the tour engine (`say`, `press`, `snap`) to `python/embr/tour.py` |
| `client_front_panel_sim` (SDL2 app) | | split: the Renode bridge client, frame parser, USB host link, firmware bench and fault injection are generic; the layout, knobs and sidebar are the deck's | `embr::sim_panel` (C++ library); the deck keeps its window |
| `tests/support` (pseudo terminal, test sockets) | | generic | `embr::test_support` |
| `vmxdeck.py` | 3,462 | split: about half is generic (prerequisite checks and installers for the Arm toolchain, Renode, LLVM, Doxygen, OpenOCD and Emscripten; the TUI; running presets, ctest, format, lint and docs) | `python/embr/workbench/`, with recipes as plug-ins; `vmxdeck.py` keeps the deck's recipes (paired TCP, web mixer, desktop apps, flashing the deck) |
| `tools/format/format_code.py`, `tools/docs/md_filter.py` | | generic | `python/embr/` |
| `tools/docs/generate_build_graph.py` | | split: the drawing and checking engine is generic; the layout of boxes is per repository | engine to Embr; each repository keeps its layout file |
| `tools/board/board_spec.py`, `tools/release/*`, `tools/media/*`, `tools/macos/*` | | board spec reader generic; the rest the deck's | `python/embr/board_spec.py` |
| `.github/workflows/_reusable-{host,firmware,renode}.yml` | | mostly generic | Reusable workflows in Embr, called as `kohsh/embr/.github/workflows/firmware.yml@v1` |

In short, Embr can take nearly all of the CMake, two of the three Renode
models whole and the third once split, the e2e harness, the emulator
launcher, the panel simulator's engine, and about half of the workbench.
The deck keeps its scenarios, its window, its captions and its own recipes.

### How the deck consumes the host side

- **CMake:** `FetchContent_Declare(embr GIT_REPOSITORY https://github.com/kohsh/embr GIT_TAG v1.2.0)`,
  then `FetchContent_MakeAvailable(embr)`. Embr appends its `cmake/` folder to
  `CMAKE_MODULE_PATH`, so the deck's `include(EmbrWarnings)` and similar just
  work.
- **Renode models:** the deck's `.resc` files include models from
  `${embr_SOURCE_DIR}/renode/`; CMake writes that path into a generated
  `embr_paths.resc`.
- **Python:** scripts run from the fetched source (`${embr_SOURCE_DIR}/python`
  on `PYTHONPATH`, written by CMake into the build tree), so the Python tools
  are pinned by the same tag as the C code. There is no second version source,
  such as a pip package, to keep in step.
- **Working on both at once:** `-DFETCHCONTENT_SOURCE_DIR_EMBR=../embr` points
  the deck at a local Embr checkout, with no commits needed in between.

## Repository layout

The whole repository, for approval. Every module follows the template in
[Module layout](#module-layout); the tree below lists each module's folder
and, where it helps, its public headers.

```text
embr/
├── CMakeLists.txt              Top level: options (below), cmake/ on the module path, every module
├── CMakePresets.json           host-debug, host-release, firmware-debug/-release (reference board), docs
├── README.md                   What Embr is, how to fetch it, the module list with versions
├── CHANGELOG.md                Per release: every module's version and what changed
├── LICENSE
├── AGENTS.md                   Rules for agents: layering, versioning, naming, the gate
├── embr.py                     The workbench (python/embr/workbench) for working in this repository
│
├── cmake/                      Recipes a consumer includes
│   ├── EmbrModule.cmake          embr_module(), embr_require(), version headers, dependency checks
│   ├── EmbrOptions.cmake         The options and backend choices below
│   ├── EmbrArmToolchain.cmake    Find or fetch the Arm toolchain
│   ├── EmbrFirmwareTarget.cmake  stm32-cmake, CPU and FPU flags per HAL backend
│   ├── EmbrFirmwareVsBridge.cmake Firmware builds from Visual Studio through Ninja
│   ├── EmbrWarnings.cmake        Strict C and C++ warnings, fatal link warnings
│   ├── EmbrHostDeps.cmake        CLI11, fmt; SDL2 for the panel simulator
│   ├── EmbrMonocypher.cmake      Fetched only with EMBR_WITH_BOOT
│   ├── EmbrEmbedFiles.cmake      Files compiled into a binary as arrays
│   ├── EmbrCopyHeaders.cmake
│   └── templates/
│       ├── version.h.in          EMBR_<MODULE>_VERSION_* for each module
│       └── embr_paths.resc.in    Where a consumer's Renode scripts find Embr's models
│
├── src/                        Every module: firmware, shared and host
│   ├── codec/                    embr::codec          COBS, CRC-16, frames           <embr/codec/cobs.h>, crc16.h, frame.h
│   ├── os/                       embr::os             The OS interface (25 calls)    <embr/os/os.h>
│   │   ├── freertos/             embr::os_freertos    FreeRTOS backend; FreeRTOS fetched only when selected
│   │   └── host/                 embr::os_host        pthread backend for host tests (new; today's tests stub the OS)
│   ├── hal/                      embr::hal            The regular HAL interface      <embr/hal/gpio.h>, pwm.h, quad_timer.h,
│   │   │                                                                             spi.h, system.h, timebase.h, uart.h, usb_pcd.h
│   │   ├── stm32f4/              embr::hal_stm32f4    On ST's HAL (fetched through stm32-cmake)
│   │   └── host/                 embr::hal_host       Host stub
│   ├── lite/
│   │   └── stm32f4/              embr::lite_stm32f4   The lite HAL: BSP struct, pin, clock, flash, chip, button, usb_cdc
│   │                                                  <embr/lite/stm32f4/bsp.h>, usb_cdc.h, ...
│   ├── drv/                      One module per driver, each with its own OS and HAL minimums
│   │   ├── backlight/            embr::drv_backlight  <embr/drv/backlight/backlight.h>
│   │   ├── encoder/              embr::drv_encoder
│   │   ├── led/                  embr::drv_led
│   │   ├── serial_uart/          embr::drv_serial_uart
│   │   ├── serial_usb/           embr::drv_serial_usb
│   │   └── st7789/               embr::drv_st7789     (display_types.h goes here too)
│   ├── board/
│   │   └── stm32f411ce_blackpill/ embr::board_stm32f411ce_blackpill
│   │                                                  The bare board: memory map, crystal and PLL, the
│   │                                                  start-up file, IRQ table, syscalls and sysmem; no product pins
│   ├── boot/                     Embr Boot (EMBR_WITH_BOOT)
│   │   ├── image/                embr::boot_image     Header, CRC, hash, Ed25519
│   │   ├── protocol/             embr::boot_protocol  The wire protocol (on embr::codec)
│   │   ├── contract/             embr::boot_contract  Slot words, mailbox, info block
│   │   ├── core/                 embr::boot_core      Boot decision, update session
│   │   ├── app/                  embr::boot_app       The app's side of the contract: confirm, mailbox,
│   │   │                                              faults, the touch (new; see the adoption plan)
│   │   ├── port/stm32f4/         embr::boot_port_stm32f4          The core on embr::lite_stm32f4
│   │   ├── port/stm32f4_display/ embr::boot_port_stm32f4_display  The status screen (opt-in)
│   │   ├── update/               embr::boot_update    Host: packages, client, updater
│   │   ├── tool/                 embr_boot_tool       Host: pack, info, update, touch
│   │   └── cmake/                EmbrBoot.cmake       embr_boot_add_image(), embr_boot_pack(),
│   │                                                  slot linker script templates
│   └── sim/                      Host-side emulation and test support (EMBR_WITH_SIM)
│       ├── panel/                embr::sim_panel      Renode bridge client, frame parser, USB host
│       │                                              link, firmware bench, fault injection
│       └── test_support/         embr::test_support   Pseudo terminals, test sockets
│
├── renode/                     Renode models and platforms
│   ├── models/
│   │   ├── EmbrUsbOtgFs.cs         DWC2 OTG_FS device and the emulated computer
│   │   ├── EmbrStm32F4Flash.cs     F4 flash: real sector map, slow erases, strict programming
│   │   ├── EmbrSt7789.cs           ST7789 on SPI, framebuffer out through the bridge
│   │   ├── EmbrQuadEncoder.cs      Quadrature encoder on a timer, with its push switch
│   │   └── EmbrPanelBridge.cs      The TCP frame and input bridge to embr::sim_panel
│   └── boards/
│       └── stm32f411ce_blackpill.repl  The bare board; a product adds its peripherals in its own .repl
│
├── python/embr/                Python tooling, run from the fetched source
│   ├── workbench/                The CLI and TUI behind embr.py and a product's own script
│   │   ├── cli.py, tui.py
│   │   ├── prereqs.py              Find and install: Arm toolchain, Renode, LLVM, Doxygen, OpenOCD, Emscripten
│   │   └── recipes/                Plug-ins: build, test, format, lint, docs, renode, flash;
│   │                               boot (only with EMBR_WITH_BOOT)
│   ├── emulator.py               Launch Renode, wait for ports, open the USB port, bridge sockets
│   ├── e2e.py                    The Renode e2e harness: monitor control, waits, frame capture
│   ├── tour.py                   Narrated walk-throughs: say, press, snap
│   ├── board_spec.py
│   ├── format_code.py
│   ├── docs/                     md_filter.py, build_graph.py (engine; each repository keeps its layout)
│   ├── versioning/               check_requires.py, check_since.py, api_diff.py, min_builds.py
│   └── boot/                     packages.py, e2e.py (Embr Boot's suite)
│
├── reference/                  Embr's own test firmware on its reference board; never consumed
│   ├── blackpill_bsp/            A panel-less BSP for the reference board
│   ├── boot_test_apps/           good, nusb, hang, crsh, late
│   └── bootloader/               A reference bootloader image, for Embr Boot's Renode suite
│
├── tests/                      Suites that span modules (each module's unit tests live with it)
│   ├── renode/                   Embr Boot's e2e (E1-E9); driver checks on the reference board
│   └── versioning/               Fixtures for the versioning checks
│
├── docs/
│   ├── Doxyfile, navigation.dox
│   └── topics/                   getting_started.md, versioning.md, porting_a_board.md,
│                                 writing_a_driver.md, renode.md
│
└── .github/workflows/
    ├── ci.yml                    Host, firmware, Renode, docs, the versioning checks
    ├── release.yml               Tag, release notes from the manifests
    └── reusable/                 host.yml, firmware.yml, renode.yml: called by consumers
```

### Module layout

Every module, whatever its kind, looks the same:

```text
src/drv/st7789/
├── module.cmake            embr_module(drv_st7789 VERSION 1.0.0 REQUIRES os 1.0 hal 1.0)
├── CMakeLists.txt          The target embr_drv_st7789, alias embr::drv_st7789
├── README.md               What it is, what it needs, its version history
├── include/embr/drv/st7789/
│   └── st7789.h            Public headers only; every call has @since
├── st7789.c                Sources, and private headers, beside the CMakeLists
└── tests/                  Its unit tests, run on the host (ctest label: the module's name)
    ├── CMakeLists.txt
    └── St7789Test.cpp
```

A module's tests live with it, so a module, its version and the proof of
that version move together. Suites that need several modules (Renode, the
versioning fixtures) are in `tests/`.

### What stays in VMX Deck

```text
vmx-deck/
├── CMakeLists.txt          FetchContent(embr), the deck's options
├── vmxdeck.py              The deck's recipes on Embr's workbench (paired TCP, web mixer, desktop apps)
├── cmake/                  VmxDeckWebTarget.cmake, the VMX dependency
├── src/
│   ├── client/             The firmware app, and boards/stm32f411ce_blackpill/: the deck's pins
│   │                       and peripherals on embr::board_stm32f411ce_blackpill
│   ├── client_core/ client_auth/ secure_channel/ wire_protocol/ (messages, on embr::codec)
│   ├── server/ server_transport/ host_service/ app_core/ mixer_*/ local_mixer/ volume_memory/
│   ├── web_*/              The web mixer
│   ├── front_panel_sim/    The deck's window on embr::sim_panel
│   └── bootloader/         The deck's bootloader product (only with EMBR_WITH_BOOT)
├── sim/                    The deck's .repl (Embr's board plus its panel), its e2e checks, its tours
├── apps/ tests/ tools/ docs/   As today, less what moved
```

## Optional parts

Embr is used module by module: a consumer gets targets for everything, but
pays (in fetches, configure time and prerequisites) only for what it
switches on. Linking is the second filter: a target nobody links costs
nothing.

| Option | Default (consumer / Embr itself) | What it brings |
| :-- | :-- | :-- |
| `EMBR_OS_BACKEND` | `none` / `freertos` | Which OS backend is built; `freertos` fetches the kernel |
| `EMBR_HAL_BACKEND` | `host` / `stm32f4` | Which HAL backend; `stm32f4` fetches stm32-cmake and ST's code |
| `EMBR_WITH_BOOT` | `OFF` / `ON` | Embr Boot: its modules, Monocypher, the boot recipes in the workbench, its Renode suite |
| `EMBR_WITH_SIM` | `OFF` / `ON` | The panel simulator engine and SDL2 |
| `EMBR_BUILD_TESTS` | `OFF` / `ON` | Every module's unit tests |

**The bootloader is optional, and stays optional.** No module outside
`src/boot/` may require a `boot_*` module; the versioning checks enforce
it. An Embr application runs from the start of flash exactly as the deck
does today, with no image header, no signing, no watchdog contract and no
Monocypher. Turning on `EMBR_WITH_BOOT` later adds the bootloader, the
app's side of the contract (`embr::boot_app`), the packaging step and the
host's update and flashing tools, without changing any other module.

## Versioning

Embr is one repository but many modules, and each module is versioned on its
own, because a driver depends on the exact OS interface calls it uses, not
on "Embr".

### Module versions

- Every module has a semantic version in a manifest beside its sources,
  `module.cmake`. For example (the version history is made up):

  ```cmake
  embr_module(drv_serial_usb
    VERSION 1.1.0
    REQUIRES
      os  1.3   # needs embrOsTaskNotifyGiveFromIsr, added in os 1.3
      hal 2.0   # needs usb_pcd's callback table as of hal 2.0
  )
  ```

- **Major:** a removed or changed call, a changed struct layout, or a changed
  meaning. **Minor:** something added. **Patch:** a fix only.
- The version also goes into a generated header
  (`EMBR_DRV_SERIAL_USB_VERSION_*`), so code can check at compile time.
- Ops tables and config structs that cross module lines start with a
  `uint16_t size` (or a version) field, so adding a member at the end is a
  minor change that older code still handles.

### Repository releases

- A repository tag (`v1.4.0`) is a set of module versions known to work
  together. Its release notes list every module's version and what changed.
- The repository's own version takes the biggest bump of any module in it:
  a major change to any module makes a major release.
- Consumers pin the repository tag. They may also state minimums for the
  modules they use (`embr_require(drv_st7789 1.2)`), and the configure step
  fails if the pinned tag is older.

### Enforcement

Rules nobody checks get broken, so CI checks each one:

1. **Configure-time:** `embr_module()` checks every `REQUIRES` against the
   versions in the tree, and fails with the module, the requirement and what
   was found.
2. **Since-tags:** every public call carries `@since <module> <version>` in its
   Doxygen comment. A script finds each module's uses of other modules' calls
   and fails if a call's `@since` is newer than the module's declared
   minimum. That catches a driver that started using `os 1.4` while still
   claiming it needs only `os 1.3`.
3. **API diff:** on each pull request a script compares the public headers with
   the last release and fails if the change needs a bigger bump than the
   manifest declares (a removed function with a minor bump, say).
4. **Minimum builds:** Embr's CI builds each module against its oldest
   supported dependency versions, taken from the previous release tags, so a
   declared minimum is proven, not assumed.

## Milestones

Two phases. In the first, the deck moves onto Embr with the bootloader off;
in the second, it picks up the bootloader and the update tooling. Each
milestone is one branch with the full gate green, then a commit.

### Phase 1: Embr without the bootloader

1. **Rename in place** (still in `vmx-deck`): codec, OS, HAL (both kinds),
   drivers and the bare board move under `src/embr/` in the layout above,
   each with its `module.cmake` at 1.0.0. The renames are mechanical and
   follow the naming table. Embr Boot is gated behind `EMBR_WITH_BOOT`, and
   so is the deck's `src/bootloader/`; the deck builds with it OFF.
2. **Host infrastructure in place:** the CMake recipes, the Renode models
   (split as above), the Python, and `embr::sim_panel`. `vmxdeck.py` becomes
   the deck's recipes on the Embr workbench.
3. **Self-contained tree:** `src/embr/` builds and tests on its own, with
   its own top level, presets, reference board and CI jobs, and no path
   into the rest of `vmx-deck`. Embr's own builds turn everything on, so
   Embr Boot stays tested even while the deck leaves it off.
4. **Versioning checks:** manifests, generated version headers, `@since` on
   every public call, the four checks, and the rule that nothing outside
   `src/boot/` requires Embr Boot.
5. **The split:** `git subtree split` to `kohsh/embr` with history, Embr's
   CI, tag `v1.0.0`; `vmx-deck` switches to `FetchContent` at that tag with
   `EMBR_WITH_BOOT=OFF` and deletes `src/embr/`.

### Phase 2: the bootloader

6. **Adopt Embr Boot** in the deck by turning `EMBR_WITH_BOOT` on, then
   following the [Bootloader Adoption Plan](2026-12-13_bootloader_adoption_plan.md):
   the slot link, the app's side of the contract (now `embr::boot_app`),
   updates from the host apps, signing, and the flashing and packaging
   recipes.

## Decisions

1. **Licence:** MIT, as `vmx-deck`. Fetched code keeps its own licence
   (FreeRTOS MIT, Monocypher BSD-2 or CC0, ST's BSD-3 or Apache-2.0).
2. **Python:** run from the fetched source only; no pip package. One tag pins
   the C code and the tools. A package can come later if a consumer needs the
   Python without CMake.
3. **Protocol:** `embr::codec` takes COBS, CRC-16 and the frame layer; the
   deck keeps its message set.
4. **Reference board:** its BSP lives in Embr under `reference/`, used by
   Embr's CI and as the example to copy when porting a board; products never
   link it.

## Ideas to explore

- **`embr::rpc`.** What the deck uses today is a stream: a data pipe whose
  shape is negotiated once at the handshake, then carries messages for as
  long as the link is up. An RPC layer is a different thing: calls with a
  short life, synchronous or asynchronous, each ending in a completion
  receipt (a result, an error, or a time-out). Worth designing on top of
  `embr::codec`'s frames when a use for it appears, for example a device's
  settings and diagnostics, or a second product's commands. To settle first:
  call IDs and how many calls may be in flight, cancellation, time-outs and
  retries, whether calls and a stream share one link, and how a call's
  schema is versioned under the module rules above.
