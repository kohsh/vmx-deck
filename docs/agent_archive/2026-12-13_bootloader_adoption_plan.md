# Bootloader Adoption Plan: Moving the Deck onto Embr Boot

**Status:** done (archived 2026-12-14; phase 2 of the [Embr plan](2026-12-13_embr_framework_plan.md), released in 0.5.0). The
deck runs from the bootloader's slot: the firmware build makes only the slot
image, `client.elf` (and `client.embr` from it), every flashing path and the
deck's e2e suite go through the bootloader, and the host apps update a deck
over USB. The steps below record how it got there.

Background: [USB Bootloader Plan](2026-12-12_usb_bootloader_plan.md), mainly §4.10
(the app's contract), §4.14 (the host side) and §4.16 (moving existing decks).

## Where things stand

| Part | Today | After |
| :-- | :-- | :-- |
| `client.elf` | Linked at `0x08000000` with stm32-cmake's default script; no watchdog | Linked at `0x08010200` behind a 512-byte image header, signed, feeding the IWDG |
| The app's USB | `serial_usb` on ST's PCD driver; ignores the line coding | Answers the 1200-baud touch |
| Confirm, mailbox, faults | None | Confirms after a healthy start, clears the crash count, records faults |
| `CLIENT_HELLO` | App version only | Capability bits: under the bootloader, image confirmed |
| Host apps (`server`, `VMX Deck.app`, the Windows tray app) | No update path | Update through `embr::boot_update`, sharing the port with the session |
| Flashing (`vmxdeck.py --run flash`) | Writes `client.elf` with OpenOCD, probe-rs, pyOCD or dfu-util | Writes the bootloader once, then packages; the full `.hex` for first installs |
| Releases | `client.elf` and `.bin` | `.embr` packages, plus a `-full.hex` (bootloader + app) for first installs |
| Signing | Only the test key (`tests/bootloader/keys`) | A release key held outside the repo |

## Steps

Each step lands on its own branch with the whole gate passing, including
both Renode suites; the deck keeps working at every step.

### 1. The app links for the slot (done)

- Embr 1.1.0's `embr_boot_app_link()` generates the slot linker script (flash
  from `0x08010200`, RAM below the mailbox at `0x2001FFC0`) from the board's
  `flash_map.cmake` (`src/bootloader/boards/<board>/`), which `bl_board.c`
  checks against the bootloader's own map. The test apps link the same way.
  `embrHalSystemInit()` points `VTOR` at the app's own vector table.
- `client.embr` is packed beside `client_slot.elf` by
  `embr_boot_app_package()`: board ID, load address and version from CMake,
  signed with the test key. As `embr_boot_tool` is a host program, a firmware
  build makes the package only when `EMBR_BOOT_TOOL` names one.
- Instead of a `VMXDECK_APP_STANDALONE` option, the build makes both images
  from the same sources: the standalone `client.elf` (linked at `0x08000000`)
  and `client_slot.elf`. They differ only in their link, and CI tests both.
  The standalone image goes in step 6 (decided: it doesn't stay for good).
- Renode: E10 in the bootloader e2e suite installs `client_slot` through the
  bootloader after the touch, and checks the deck says `CLIENT_HELLO` over
  USB. The suite now runs Embr's scenarios (`embr.renode.boot_e2e`) on the
  deck's board, and runs in CI. Running the deck's ten e2e checks through the
  bootloader moves to step 2: the bootloader starts an 8 s watchdog, which
  the app doesn't feed until then.

### 2. The app's side of the contract (done)

Embr 1.2.0's `embr::boot_app` provides the mechanisms (and
`embr::boot_app_stm32f4` the platform); the deck's firmware calls them and
makes the choices:

- **Watchdog:** `task_health` (every 250 ms, lowest priority) feeds the IWDG
  the bootloader started (8 s) only when the protocol, input and display
  tasks have all checked in since the last feed. A stuck or starved task lets
  the watchdog reset the chip.
- **Confirm:** after 10 s healthy (fed within the last second) the health
  task programs the slot's `CONFIRMED` word, the app's one flash write, and
  clears the mailbox's first-boot request. It clears the crash count after
  60 s (decided: 10 s and 60 s).
- **Faults:** the board's fault handlers call a hook
  (`embrBoardBlackPillSetFaultHook()`, Embr board 1.2.0), which the deck's
  `board_boot.c` points at `embrBootAppFaultReset()`: the fault is recorded
  in the mailbox, then the chip resets and the bootloader counts the crash.
- **Touch:** on a DTR drop at 1200 baud (`embrDrvSerialUsbLineCodingBaud()`,
  `drv_serial_usb` 1.1.0) the protocol task asks for update mode and resets.
- **Reset reason:** read from the mailbox (the bootloader clears `RCC_CSR`)
  and shown, with the bootloader's version and the image's state, on a third
  Diagnostics page, BOOT.
- **`CLIENT_HELLO`:** two bits in its reserved capabilities word,
  `VMXDECK_CLIENT_CAP_BOOTLOADER` and `VMXDECK_CLIENT_CAP_CONFIRMED`. Not new
  fields: the codec rejects a payload longer than it expects, so new fields
  would break every host already shipped, while servers ignore capability
  bits. The host reads the bootloader's version from the bootloader itself
  (step 3).
- Every call is a no-op when the standalone `client.elf` runs (its vector
  table isn't the slot's), so one set of sources builds both images.

Tests: Embr's host tests A01-A14 (`boot_app` on a fake port, including the
watchdog rounds and fault records). In Renode, `run_e2e.py --via-bootloader`
runs the deck's ten e2e checks on `client_slot` started from the bootloader's
slot, so the watchdog must stay fed throughout. The bootloader suite adds E11
(the deck confirms itself, seen in `CLIENT_HELLO`) and E12 (the deck's own
touch handler). A fault or a stuck task can't be injected into the real app
in Renode; A06/A11 and Embr's E7/E8 test apps cover those paths.

### 3. Host apps update the deck (done)

- **Knowing what a deck runs.** A host sets `VMXDECK_SERVER_CAP_CLIENT_INFO`
  in `SERVER_HELLO`; a deck that sees it answers with `VMXDECK_MSG_CLIENT_INFO`
  (its firmware version, from `PROJECT_VERSION`, its bootloader's version and
  its capability bits). Neither side sends anything the other's release
  doesn't know. `ClientStatus` carries the versions and `bHasBootloader`.
- **One owner per port.** `SerialTransport` claims its port (`flock`, and
  `TIOCEXCL` on real devices; COM ports are already exclusive), so nothing
  else can touch a deck mid-session. `touchSerialPort()` claims it the same
  way before the 1200-baud touch, and reports `Busy` instead.
- **`DeckFirmwareUpdate`** (`host_service`): touches the deck's port, waits
  for its bootloader by the same chip ID (`VXD-<UID>` becomes `VXB-<UID>`,
  the identity copied into `usb_identity.h`), runs `embr::boot::Updater`,
  then waits for the app to come back. A port already in update mode skips
  the touch; a `tcp:` port (an emulated deck) skips the search.
- **`ClientHost::updateFirmware()`** pauses the serial source (every deck on
  it disconnects), runs the job on its own thread, reports progress as
  `FirmwareUpdateStatus` (snapshot and `FirmwareUpdateChanged` events), and
  resumes the source.
- **`server --update-firmware <package> [--serial PORT]`** for scripts and CI;
  another program holding the port (a running app) is refused.
- **The apps** (decision 3): `AppCore::setFirmwarePackage()` takes the
  `client.embr` the app bundles; `canUpdateFirmware()` offers it to decks on
  serial, under a bootloader, running older firmware. `VMX Deck.app` and the
  Windows tray app show an **Update Firmware** button on such a deck and the
  update's progress below the connections. The app bundles the package from
  `$VMXDECK_FIRMWARE_PACKAGE` (`tools/macos/bundle_app.sh`) or finds it beside
  the executable (Windows); the release workflow supplies it in step 5.
- **Tests:** D01-D07 run `DeckFirmwareUpdate` against the simulated device
  (`tests/bootloader/sim`), D08 `ClientHost`'s whole update; E13 runs the real
  `server --update-firmware` on the emulated deck in Renode.

### 4. Release signing (done)

- Decision 4: release bootloaders **keep** the test key (key ID 0) and add
  the release key (key ID 1); a package signed with the release key came from
  the release workflow, and anyone can still build firmware for their own
  deck (installing it needs the button).
- The release key was made offline; only its public half is in the repo
  (`src/bootloader/firmware/bootloader/main.c`).
- `VMXDECK_FIRMWARE_SIGNING_KEY` / `_KEY_ID` choose the key `client.embr` is
  signed with (default: the test key). The release workflow, which only runs
  by hand, builds `embr_boot_tool`, signs with the
  `VMXDECK_FIRMWARE_SIGNING_KEY` secret as key ID 1, and attaches
  `vmxdeck-firmware-<v>-blackpill-f411.embr`.
- Key rotation is documented in
  [Releasing](../topics/releasing.md#deck-firmware-the-release-key).
- E14: a package claiming key ID 1 but signed with the test key is refused;
  locally, with `--release-key`, a release-signed package installs and runs.

### 5. Flashing and packaging (done)

- Decision 5: the one-time install is over **SWD only** (OpenOCD, with a
  CMSIS-DAP probe such as the WeAct Mini Debugger, or an ST-Link); no USB DFU
  or USART path.
- `tools/firmware/full_image.py` makes the full image: the bootloader, and the
  package installed in its slot as an update leaves it (header, erased state
  words, body), as Intel HEX. `run_e2e.py --via-bootloader` loads exactly that
  image, so the e2e suite runs on what a release ships.
- `tools/firmware/install_bootloader.py` (§4.16): removes write protection,
  mass-erases, writes the full image, then sets and checks the option bytes
  (WRP 0-2, BOR 3, RDP 0, software watchdog); it refuses a read-protected
  chip. Tools.FirmwareTools tests the image layout and the install's script;
  the install itself is HW-02.
- `vmxdeck.py --run flash-full` (the one-time install from a build; `flash` since step 6) and
  `--run flash-usb` (an update over USB through `server --update-firmware`).
- The release attaches `vmxdeck-firmware-<v>-blackpill-f411-full.hex`, and
  both apps carry the release's `client.embr` (decision 3).

### 6. Make it the default (done)

- The firmware build makes one image, `client`, linked for the slot (the
  standalone image and `client_slot` are gone); `client.elf` is kept for its
  symbols, `client.bin` is the slot body packed into `client.embr`.
- `vmxdeck.py --run flash` installs the bootloader and the client over SWD
  (`flash-dfu` and the plain SWD flash are removed); `flash-usb` updates it.
- The deck e2e suite, the emulator and the demo recording run through the
  bootloader only, from the full image (`sim/renode/deck_firmware.py`).
- Release assets: the `.embr`, the `-full.hex` and the `.elf` (no plain
  `.bin`/`.hex`); release notes explain the one-time install for v0.4.0 decks.

## Open decisions

Ask one at a time, as each step reaches it:

1. ~~Step 1: keep the standalone build for good (for boards fitted without the
   bootloader), or only until step 6?~~ Decided: only until step 6.
2. ~~Step 2: how long the deck must run healthily before it confirms
   (the plan says 60 s for clearing crashes; confirming can be sooner).~~
   Decided: 10 s healthy; crashes cleared at 60 s.
3. ~~Step 3: does the menu bar / tray app check for new firmware itself, or only
   take a package the user picks?~~ Decided: neither. Each app release bundles
   the matching firmware and offers to update a deck running an older one.
4. ~~Step 4: does a release bootloader still trust the test key?~~ Decided:
   yes; it trusts the test key (key ID 0) and the release key (key ID 1).
5. ~~Step 5: which probe paths the one-time install supports (SWD, USB DFU,
   USART).~~ Decided: SWD only (`tools/firmware/install_bootloader.py`).

## Relation to the Embr split

This plan is phase 2 of the [Embr plan](2026-12-13_embr_framework_plan.md): the deck
first moves onto Embr with the bootloader off (`EMBR_WITH_BOOT=OFF`), and
adopts it afterwards by turning that option on. So the steps above use
Embr's pieces: the slot linker script and packaging from Embr Boot's CMake
helpers, the app's side of the contract from `embr::boot_app`, and the
flashing and update recipes from Embr's workbench. Only the deck's
choices (its keys, its USB identity, its screen, when it confirms) are
written in this repository.
