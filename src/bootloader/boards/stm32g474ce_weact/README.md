# Bootloader Board (WeAct STM32G474CE Core)

**Component** (C11, host and firmware). The board's flash map for the
bootloader: 2 KB pages 0–23 (48 KB) for the bootloader, the app slot in pages
24–255 at `0x0800C000` (464 KB, body at `0x0800C200`, 8-byte ECC double-word
granule and strided state words), the mailbox at `0x2001FFC0` and the info
block at `0x08000200` (`vmxDeckBlBoardLayout()`), for
[Embr Boot](https://github.com/kohsh/embr#readme); and the VMX Deck
bootloader's identity on this board (`bl_usb_identity.h`).

The code is the STM32 family's (`../stm32_common/`: `bl_board.c`, `bl_bsp.c`,
`bl_board.h`, `bl_usb_identity.h` and `bootloader.ld`, shared with the
[STM32F411CE Black Pill](../stm32f411ce_blackpill/README.md)); this directory
holds the board's own values (`bl_board_params.h`: board ID, pages, slot,
clocks, LCD DMA) and its chip's port headers.

On firmware builds, `vmxdeck::bootloader_bsp` (`bl_bsp.c`) adds the board
support package for Embr Boot's STM32G4 port (`embr::boot_port_stm32g4`):
the 8 MHz crystal's 170 MHz PLL + HSI48/CRS USB clock settings, the update
button (`PB3`), USB on `PA11`/`PA12`, and the ST7789 on `SPI1` with `DMA1`
channel 1 (`DMAMUX1`), matching the deck's app wiring.

API: [`vmxdeck_bootloader_board`](https://kohsh.github.io/vmx-deck/group__vmxdeck__bootloader__board.html).
