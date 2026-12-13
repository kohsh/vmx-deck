# Embr Boot Port: STM32F4

**Component** (C11, firmware). Embr Boot's lite HAL for the STM32F4, on the
registers through CMSIS: no ST HAL, no USB stack, no registered callbacks.
It has no pin, clock or peripheral of its own: the product links in its
board's support package, an `embrBootBsp_t` (`bsp.h`), and passes each
module its part.

| Module | What it does | From the BSP |
| :-- | :-- | :-- |
| `chip.h` | reset causes, unique ID, CRC unit, watchdog, option bytes, vector table, reset, jump to the app | nothing |
| `flash.h` | word programming and sector erase, refused outside the slot | the flash map |
| `clock.h` | SysTick polled at the reset clock; HSE and PLL for update mode, with a 1 ms tick | the PLL settings |
| `button.h` | the update button | its pin and level |
| `usb_cdc.h` | a CDC-ACM serial port on OTG_FS, served from its interrupt, with the 1200-baud touch | D-/D+ pins, priority |
| `display.h` | the status screen, drawn in 16-row bands with a 5x7 font; ST7789 over SPI, pixels by DMA, completion polled | the panel's SPI, DMA stream, pins and size |

The display is its own target, `embr::boot_port_stm32f4_display`: a product
opts in by linking it, and one that doesn't links no display code and keeps
the 10 KB band buffer out of RAM (`pLcd` in its BSP can be NULL). For the
VMX Deck it costs about 3 KB of flash.

Interrupt handlers are defined by name (`OTG_FS_IRQHandler`,
`SysTick_Handler`), replacing the startup file's weak ones; the display
needs none, so a board can wire any SPI and DMA stream.

A board's BSP for the VMX Deck: `src/bootloader/boards/stm32f411ce_blackpill/bl_bsp.c`.

API: [`embr_boot_port_stm32f4`](https://kohsh.github.io/vmx-deck/group__embr__boot__port__stm32f4.html).
