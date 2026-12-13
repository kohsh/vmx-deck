# Embr Framework Plan

**Status:** in progress. Embr Boot exists (`src/embr/boot/`); every other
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
   package extension changed. Board, platform and product code stays in
   `src/bootloader/` under the deck's own names.

## In progress (Embr Boot)

2. Product split: the VMX Deck's identity (screen text, USB strings and IDs,
   board ID, keys, policies) leaves Embr Boot for `src/bootloader/`; the
   tool stops taking defaults from the deck's board.
3. A lite HAL, `embr::boot_port_stm32f4`: register-level clocks, pins, flash,
   CRC, watchdog, SysTick and a fixed USB CDC device, configured by a board
   BSP (`embrBootBsp_t`) that the product links in.
4. The display as a build option (`EMBR_BOOT_DISPLAY`), on for the deck.

## Later (renames not yet started)

| Today | Embr | Notes |
| :-- | :-- | :-- |
| COBS and CRC-16 in `wire_protocol` | `embr::codec` | Embr Boot's protocol uses the deck's `vmxdeck::wire_protocol` for these until then; afterwards `wire_protocol` uses `embr::codec`, so the deck depends on Embr and never the reverse |
| `client_os` (`vmxDeckOs*`) | `embr::os` | The OS interface and its FreeRTOS and host backends |
| `client_hal` (`vmxDeckHal*`) | `embr::hal` | The HAL interface and its STM32F4 and host backends; decide whether the boot port's register code also backs it |
| `client_drivers` (`vmxDeck<Driver>*`) | `embr::drv` | ST7789, rotary encoder, serial USB, LED, and the rest |
| `board_spec` and `src/client/boards` | `embr::board` | The board description shared by apps and bootloaders |
| Flashing scripts and the updater apps' firmware row | `embr::flash` | Host-side flashing beyond Embr Boot's tool |

Each row is one milestone: move, rename by the table above, keep every
test (host, both Renode suites) passing, then commit.
