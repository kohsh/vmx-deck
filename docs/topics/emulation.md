# Emulation

Rather than a separate simulator build, the deck's exact firmware,
`build/firmware-debug/src/client/client.elf`, runs in [Renode](https://renode.io/),
an emulator of the STM32 chip, with no simulator-only code in it.

![The firmware running in Renode](../emulator_demo.gif)

## Running It

```console
python3 sim/run_emulator.py --mock-mixer   # server on the mock mixer, Renode, and the front panel
python3 sim/run_emulator.py                # the same on this computer's real mixer
python3 sim/run_emulator.py --no-server    # attach to a server already on 127.0.0.1:9000
python3 sim/run_emulator.py --uart         # the deck on USART1 instead of USB-C
python3 sim/renode/run_e2e.py              # the 10 headless end-to-end checks
python3 sim/renode/run_e2e.py --usb-only   # only the USB-C checks (8-10)
```

The deck runs on USB-C, as on the bench: an emulated computer enumerates it,
opens its serial port and relays the bytes to a real `server`, so the
emulated deck controls the mock mixer or the computer's own audio. The
panel's **HOST** toggle puts that computer to sleep (USB suspend) and wakes
it, to try what the deck does when a laptop lid closes and opens.

## What Is Emulated

- **The chip** ([`sim/renode/stm32f411ce_vmxdeck.repl`](../../sim/renode/stm32f411ce_vmxdeck.repl)):
  a Cortex-M4F with FPU, 512 KB flash, 128 KB SRAM, the NVIC and SysTick at
  96 MHz, the `TIM11` HAL timebase, `USART1`, `SPI1` with `DMA2_Stream3`, the
  `TIM3`/`TIM4` encoder timers, `TIM2_CH2` PWM and `GPIOA`/`B`/`C`.
- **The front panel** ([`sim/renode/VmxDeckFrontPanel.cs`](../../sim/renode/VmxDeckFrontPanel.cs)):
  decodes the ST7789VW's SPI commands into a framebuffer (sized by the
  panel's `width:` and `height:` in the `.repl`), reads the backlight's PWM
  duty and the `PC13` LED, streams them to
  [`client_front_panel_sim`](../../src/client_front_panel_sim/README.md) over
  localhost TCP, and feeds knob turns and presses back into the chip.
- **USB-C and the computer** ([`sim/renode/VmxDeckUsbOtgFs.cs`](../../sim/renode/VmxDeckUsbOtgFs.cs),
  loaded by [`vmxdeck_client_usb.resc`](../../sim/renode/vmxdeck_client_usb.resc)):
  enough of the `OTG_FS` controller at `0x50000000` (IRQ 67) for the STM32
  HAL's PCD driver: core reset, the RX and TX FIFOs, EP0 control transfers,
  the CDC bulk endpoints, and the reset, enumeration, suspend and wakeup
  interrupts. The computer on the other end of the cable resets the bus and
  enumerates the deck when the firmware connects. On its command port
  (`state`, `open`, `close`, `suspend`, `resume`, one per line) it opens and
  closes the serial port (`SET_LINE_CODING`, then DTR, as macOS does) and
  suspends and resumes the bus; its data port carries the CDC bytes. Its
  `CID` reads as a real core's, so the firmware picks USB, as on the board;
  without it (`vmxdeck_client.resc`) the firmware falls back to `USART1`.

## Front-Panel Controls

| Control | Mouse | Keys | Firmware sees |
| :-- | :-- | :-- | :-- |
| K1 turn (select, page) | Wheel over K1, or drag | `W`/`S`, `↑`/`↓` | Quadrature on `TIM4` (`PB6`/`PB7`) |
| K1 press (next mode) | Click K1 | `Tab`, `Enter` | `PB8` low, 20 ms debounce |
| K1 long press (sleep, wake) | Hold K1 700 ms, or right-click | `L` | `PB8` held 700 ms or more |
| K2 turn (volume, adjust) | Wheel over K2, or drag | `A`/`D`, `←`/`→` | Quadrature on `TIM3` (`PB4`/`PB5`) |
| K2 press (mute, apply) | Click K2 | `M`, `Space` | `PB3` low, 20 ms debounce |
| Computer sleep, wake | Click **HOST** (between the knobs) | `H` | USB suspend; resume (wakeup interrupt) |
| Screenshot | — | `F12` | Saves `vmxdeck_lcd_capture.bmp` |

The end-to-end tests are Tier 5 of the [Testing Strategy](testing_strategy.md).
