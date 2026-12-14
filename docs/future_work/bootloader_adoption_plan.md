# Bootloader Adoption Plan: Moving the Deck onto Embr Boot

**Status:** in progress (phase 2 of the [Embr plan](embr_framework_plan.md)).
Step 1 is done: the firmware build makes a slot image, `client_slot.elf`, and
`client.embr` from it, and the bootloader e2e suite installs and starts it.
The standalone `client.elf` is still what ships and what the deck's e2e
suite runs; no host app can update a deck yet. This plan covers what's left,
in the order to do it.

Background: [USB Bootloader Plan](usb_bootloader_plan.md), mainly §4.10
(the app's contract), §4.14 (the host side) and §4.16 (moving existing decks).

## Where things stand

| Part | Today | After |
| :-- | :-- | :-- |
| `client.elf` | Linked at `0x08000000` with stm32-cmake's default script; no watchdog | Linked at `0x08010200` behind a 512-byte image header, signed, feeding the IWDG |
| The app's USB | `serial_usb` on ST's PCD driver; ignores the line coding | Answers the 1200-baud touch |
| Confirm, mailbox, faults | None | Confirms after a healthy start, clears the crash count, records faults |
| `CLIENT_HELLO` | App version only | Also the bootloader's version and capabilities, from the info block |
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

### 2. The app's side of the contract

Embr Boot's `embr::boot_app` provides the mechanisms; the deck's firmware
calls them and makes the choices (which tasks must check in, when it is
healthy):

- **Watchdog:** feed the IWDG the bootloader started (8 s), only while every task
  has checked in. This is a new behaviour for the deck and needs its own tests:
  a stuck task must end in a reset.
- **Confirm:** program the slot's `CONFIRMED` word once the deck has run
  healthily, through a function that can write that one address and nothing
  else. Clear the mailbox crash count after 60 s.
- **Faults:** the HardFault handler records the fault in the mailbox, then
  resets (the test app `CRSH` shows the pattern).
- **Touch:** `serial_usb` reports a DTR drop at 1200 baud; the app then sets
  the mailbox request and resets.
- **Reset reason:** read from the mailbox, since the bootloader clears
  `RCC_CSR`.
- **`CLIENT_HELLO`:** add the bootloader's version and capabilities, read
  from the info block at `0x08000200`, as a backward-compatible extension, so
  the host knows whether the deck can be updated.

Renode: a crash-loop and a stuck-task scenario on the real app, like E7 and E8
in the bootloader suite; and the deck's ten e2e checks run on `client_slot`
through the bootloader (moved here from step 1, as they need the watchdog
fed).

### 3. Host apps update the deck

- `ClientHost` gains an update job: it pauses the deck's session, gives up the
  port, runs `embr::boot::Updater` (the touch, the wait for the bootloader's
  port, the upload), then reconnects and checks the new version.
- `server --update-firmware <package>` for scripts and CI; it refuses if
  another process owns the port.
- `VMX Deck.app` and the Windows tray app: an "Update firmware…" item that
  takes a package, shows progress, and explains refusals in plain words (the
  bootloader's error codes map to messages).
- Port discovery learns the bootloader's USB identity (`VMXD Bootloader`,
  serial prefix `VXB-`) so the host follows the deck across the restart, and
  so the deck's normal discovery keeps ignoring it.
- Tests: the host simulator's device (`tests/bootloader/sim`) behind a pseudo
  terminal, so `ClientHost`'s job is tested without Renode; then a Renode e2e
  with the real server.

### 4. Release signing

- Generate the release key offline; only its public half enters the repo, in
  the bootloader's key slot 1 (slot 0 stays the test key for development
  builds only, or is dropped from release builds: decide here).
- The release workflow signs packages with the key from a GitHub secret, and
  never in pull-request builds.
- Document key rotation: the bootloader holds several key IDs, so a new key
  ships in a bootloader update before packages use it.

### 5. Flashing and packaging

- `vmxdeck.py --run flash` gains a "bootloader + app" mode that writes
  `-full.hex` (bootloader, option bytes, signed app) through the existing
  probes, and an "app only" mode that updates over USB with the tool.
- The release workflow attaches `client.embr` and `vmx-deck-full.hex`.
- `tools/firmware/install_bootloader.py` (§4.16) for decks already in the field.

### 6. Make it the default

- The firmware build produces the slot image by default; `VMXDECK_APP_STANDALONE`
  is removed once every flashing path and CI job uses the bootloader.
- The deck e2e suite runs through the bootloader only.
- Release notes explain the one-time install for v0.4.0 decks.

## Open decisions

Ask one at a time, as each step reaches it:

1. ~~Step 1: keep the standalone build for good (for boards fitted without the
   bootloader), or only until step 6?~~ Decided: only until step 6.
2. Step 2: how long the deck must run healthily before it confirms
   (the plan says 60 s for clearing crashes; confirming can be sooner).
3. Step 3: does the menu bar / tray app check for new firmware itself, or only
   take a package the user picks?
4. Step 4: does a release bootloader still trust the test key?
5. Step 5: which probe paths the one-time install supports (SWD, USB DFU,
   USART).

## Relation to the Embr split

This plan is phase 2 of the [Embr plan](embr_framework_plan.md): the deck
first moves onto Embr with the bootloader off (`EMBR_WITH_BOOT=OFF`), and
adopts it afterwards by turning that option on. So the steps above use
Embr's pieces: the slot linker script and packaging from Embr Boot's CMake
helpers, the app's side of the contract from `embr::boot_app`, and the
flashing and update recipes from Embr's workbench. Only the deck's
choices (its keys, its USB identity, its screen, when it confirms) are
written in this repository.
