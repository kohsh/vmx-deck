# Embr Framework Plan

**Status:** in progress. Embr Boot is done (`src/embr/boot/`); every other
part below is proposed and waits for a go-ahead.

## Goal

Embr is a reusable embedded framework whose namespace is shared by every
layer a firmware product needs: OS interface, HAL interface, drivers, the
bootloader, and the flashing tools. A product (the VMX Deck today) picks its
board and identity and builds on Embr; nothing in `src/embr/` names a
product or a board.

## Naming

| Kind | Rule | Example |
| :-- | :-- | :-- |
| Folder | `src/embr/<part>/<lib>` | `src/embr/boot/core` |
| CMake target | `embr_<part>_<lib>`, alias `embr::<part>_<lib>` | `embr_boot_core`, `embr::boot_core` |
| Include | `<embr/<part>/<lib>/<file>.h>` | `<embr/boot/core/bl_session.h>` |
| C symbol | `embr<Part><Name>` / `EMBR_<PART>_<NAME>` | `embrBootSessionFeed`, `EMBR_BOOT_CMD_BEGIN` |
| C++ namespace | `embr::<part>` | `embr::boot::Updater` |
| Doxygen group | `embr_<part>_<lib>` | `embr_boot_core` |

On-the-wire values carry no product either: `"EMFW"` images, `"EMBL"` info
block, `"EMMB"` mailbox, `EB` frame sync, `.embr` packages.

## Done

1. **Embr Boot** (from `src/bootloader/`): image, protocol, contract, core,
   update (host) and tool (host) moved and renamed, magic values and the
   package extension changed.
2. **Product split**: the VMX Deck's identity (screen text, USB strings and
   IDs, board ID, keys, policies) lives in `src/bootloader/`, and the tool
   takes no defaults from the deck's board.
3. **A lite HAL**, `embr::boot_port_stm32f4`: register-level chip services,
   flash, clocks, the update button and a fixed USB CDC device, with no ST
   HAL, no USB stack and no registered callbacks. Every pin, clock and
   peripheral comes from the board's `embrBootBsp_t`; the Black Pill's is
   `vmxdeck::bootloader_bsp`. Another STM32F4 board is a new BSP.
4. **The display as an opt-in**: `embr::boot_port_stm32f4_display` is linked
   only by a product that wants a screen; the deck opts in with
   `VMXDECK_BL_DISPLAY` (ON).

Flash used by the bootloader (release build):

| Build | Flash |
| :-- | :-- |
| Before (platform layer on `client_hal`, `serial_usb`, ST HAL) | about 45 KB |
| Lite HAL with the screen (the deck) | 26.1 KB |
| Lite HAL, no screen | 22.9 KB |

Of the 26.1 KB, Monocypher's Ed25519 and SHA-512 take about 10.5 KB, the
core about 4.1 KB, the whole port (chip, flash, clocks, button and USB)
about 3.9 KB, and the display about 2.2 KB plus the deck's screen text.

## Later (renames not yet started)

| Today | Embr | Notes |
| :-- | :-- | :-- |
| COBS and CRC-16 in `wire_protocol` | `embr::codec` | Embr Boot's protocol uses the deck's `vmxdeck::wire_protocol` for these until then; afterwards `wire_protocol` uses `embr::codec`, so the deck depends on Embr and never the reverse |
| `client_os` (`vmxDeckOs*`) | `embr::os` | The OS interface and its FreeRTOS and host backends |
| `client_hal` (`vmxDeckHal*`) | `embr::hal` | The HAL interface and its STM32F4 and host backends; decide whether `embr::boot_port_stm32f4`'s register code (pins, flash, clocks) also backs it |
| `client_drivers` (`vmxDeck<Driver>*`) | `embr::drv` | ST7789, rotary encoder, serial USB, LED, and the rest |
| `board_spec` and `src/client/boards` | `embr::board` | The board description shared by apps and bootloaders |
| Flashing scripts and the updater apps' firmware row | `embr::flash` | Host-side flashing beyond Embr Boot's tool |

Each row is one milestone: move, rename by the table above, keep every
test (host, both Renode suites) passing, then commit.
