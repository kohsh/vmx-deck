# Bootloader Board (STM32F411CE Black Pill)

**Component** (C11, host and firmware). The board's flash map for the
bootloader: sectors 0-2 for the bootloader, the app slot in sectors 4-7 at
`0x08010000` (448 KB, body at `0x08010200`), the mailbox at
`0x2001FFC0` and the info block at `0x08000200`
(`vmxDeckBlBoardLayout()`), for [Embr Boot](https://github.com/kohsh/embr#readme); and the
VMX Deck bootloader's identity on this board: its board ID and its USB
identity (`bl_usb_identity.h`, chosen so released deck hosts ignore its port).
Pure data, so the host simulator uses the same map as the firmware.

The code is the STM32 family's (`../stm32_common/`: `bl_board.c`, `bl_bsp.c`,
`bl_board.h`, `bl_usb_identity.h` and `bootloader.ld`, shared with the
[WeAct STM32G474CE](../stm32g474ce_weact/README.md)); this directory holds the
board's own values (`bl_board_params.h`: board ID, sectors, slot, clocks, LCD
DMA, USB pin function) and its chip's port headers.

On firmware builds, `vmxdeck::bootloader_bsp` (`bl_bsp.c`) adds the board
support package for [Embr Boot's STM32F4 port](https://github.com/kohsh/embr/blob/main/src/boot/port/stm32f4/README.md):
the 25 MHz crystal's PLL settings, the update button (PB3), USB on
PA11/PA12, and the ST7789 on SPI1 with DMA2 stream 3, the same wiring as
the deck's app. Another STM32F4 board is a new BSP, not a new port.

API: [`vmxdeck_bootloader_board`](https://kohsh.github.io/vmx-deck/group__vmxdeck__bootloader__board.html).
