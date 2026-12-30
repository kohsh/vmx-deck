# Emulation

Rather than a separate simulator build, each supported board's exact firmware
runs unmodified in [Renode](https://renode.io/), a multi-MCU emulator covering
all six deck targets (STM32F411CE, STM32G474CE, RP2350 ARM & RISC-V, ESP32-P4,
ESP32-S3) with no simulator-only code in it, and as a real deck runs it: the
[bootloader](../../src/bootloader/README.md) starts the app
(`build/<preset>/src/client/client.bin`, packed with the test key and
installed in its slot from the same full image a release ships;
`sim/renode/deck_firmware.py`). Any other ELF built for the board runs alone
with `--elf`, the bootloader with an empty slot and its test apps included.

![The firmware running in Renode](../emulator_demo.gif)

## Running It

```console
python3 sim/run_emulator.py --board <board> --mock-mixer   # server on the mock mixer, Renode, and the front panel
python3 sim/run_emulator.py --board <board>                # the same on this computer's real mixer
python3 sim/run_emulator.py --board <board> --no-server    # attach to a server already on 127.0.0.1:9000
python3 sim/run_emulator.py --board <board> --uart         # the deck on its debug UART instead of USB
python3 sim/run_emulator.py --board <board> --mock-mixer \
    --elf build/<release-preset>/src/bootloader/firmware/bootloader/vmxdeck_bootloader.elf
                                                           # the bootloader alone, to update and break by hand
python3 sim/renode/run_e2e.py --board <board>              # the 10 headless end-to-end checks (uses embr.e2e)
python3 sim/renode/run_e2e.py --board <board> --usb-only   # only the USB checks (8-10)
python3 sim/renode/run_bootloader_e2e.py --board <board>   # the 14 bootloader e2e checks (E1-E14, built on embr.renode.boot_e2e)
python3 sim/renode/run_install_rehearsal.py --board <board> # the one-time install over SWD, from v0.4.0 on the Black Pill (needs OpenOCD)
python3 sim/renode/run_old_bootloader.py                    # today's firmware on a Black Pill with v0.5.0's bootloader (load_full_hex.resc)
```

All of this works on macOS, Linux and Windows. On Linux, `--no-server` with a server
installed as `server --install --tcp 9000` lets the emulated deck control the desktop
through the installed service.

The deck runs on USB, as on the bench: an emulated computer enumerates it,
opens its serial port and relays the bytes to a real `server`, so the
emulated deck controls the mock mixer or the computer's own audio. The
panel's **Host Controls** sidebar (below) puts that computer to sleep (USB
suspend) and wakes it, to try what the deck does when a laptop lid closes
and opens, and drives firmware updates.

## Supported Board Twins

Every deck board has a first-class Renode twin, and every script above takes
`--board <board>` (choosing that board's `build/<preset>/`, platform and
scripts from the single board table in `tools/board/boards.py`).
`python3 vmxdeck.py --board <board> --run e2e` (or `boot-e2e`, `emu-mock`)
does the same from the workbench, and `--run gate-all-boards` runs the build
and both e2e suites on every board whose toolchain is installed.

| Board | Platform (`sim/renode/`) | Board and USB scripts | How the firmware loads |
| :-- | :-- | :-- | :-- |
| `stm32f411ce_blackpill` | `stm32f411ce_vmxdeck.repl` | `vmxdeck_board_f411.resc`, `vmxdeck_usb_f411.resc` | The bootloader ELF, then the full image (`load_bootloader_slot.resc`) |
| `stm32g474ce_weact` | `stm32g474ce_vmxdeck.repl` | `vmxdeck_board_g474.resc`, `vmxdeck_usb_g474.resc` | The same, on the G4's 2 KB pages and 64-bit ECC flash (`EmbrStm32G4Flash.cs`) |
| `rp2350_pico2_arm` | `rp2350_pico2_common.repl` | `vmxdeck_board_rp2350_arm.resc`, `vmxdeck_usb_rp2350_arm.resc` | The same (`load_bootloader_slot.resc`) |
| `rp2350_pico2_riscv` | `rp2350_pico2_common.repl` | `vmxdeck_board_rp2350_riscv.resc`, `vmxdeck_usb_rp2350_riscv.resc` | The same, on Hazard3 (`load_bootloader_slot_rp2350_riscv.resc`) |
| `esp32p4_pico` | `esp32p4_pico.repl` | `vmxdeck_board_esp32p4.resc`, `vmxdeck_usb_esp32p4.resc` | One whole-flash image, booted by the chip's real mask ROM through ESP-IDF's 2nd-stage bootloader (`load_flash_esp32.resc`) |
| `esp32s3_feather` | `esp32s3_feather.repl` | `vmxdeck_board_esp32s3.resc`, `vmxdeck_usb_esp32s3.resc` | The same, on two Xtensa LX7 cores (`load_flash_esp32.resc`) |

The ESP32 twins run Espressif's mask ROM, which is not in either repository:
fetch it once into Embr's `.espidf/rom/` (`python3 -m embr.renode.esp_rom
--chip esp32p4` or `--chip esp32s3`, from Embr's `python/`; pinned releases,
SHA-256 checked). They also run two cores in serial, several times slower
than the Cortex-M twins, so their suites take minutes rather than seconds;
the bootloader e2e allows each step longer there.

## What Is Emulated

Every board twin composes the same four layers from Embr's `renode/` models
(resolved via `sim/embr_paths.py`):

- **The MCU and board** (`sim/renode/<board>.repl`, extending Embr's bare-board
  `renode/boards/<board>.repl`): CPU core(s) and interrupt controller
  (STM32F4/G4 Cortex-M4F + NVIC; RP2350 Cortex-M33 or Hazard3 RISC-V; ESP32-P4
  dual RISC-V + CLIC; ESP32-S3 dual Xtensa LX7 + interrupt matrix), memory map,
  clocks/timebase, debug UART (`USART1` on STM32, `UART0` on RP2350 and ESP32),
  SPI + DMA/GDMA, quadrature hardware (STM32 `TIM3`/`TIM4`, RP2350 `PIO0`,
  ESP32 `PCNT`), PWM/LEDC backlight, and GPIO.
- **The front panel** (Embr's [`EmbrSt7789.cs`](https://github.com/kohsh/embr/blob/main/renode/models/EmbrSt7789.cs),
  [`EmbrQuadEncoder.cs`](https://github.com/kohsh/embr/blob/main/renode/models/EmbrQuadEncoder.cs) /
  [`EmbrRp2350PioEncoder.cs`](https://github.com/kohsh/embr/blob/main/renode/models/EmbrRp2350PioEncoder.cs) /
  [`EmbrEspPcnt.cs`](https://github.com/kohsh/embr/blob/main/renode/models/EmbrEspPcnt.cs),
  and [`EmbrPanelBridge.cs`](https://github.com/kohsh/embr/blob/main/renode/models/EmbrPanelBridge.cs)):
  decodes the ST7789VW's SPI commands into a framebuffer (sized by the panel's
  `width:` and `height:` in the `.repl`), reads the backlight's PWM/LEDC duty
  and the board's status LED, streams them to
  [`client_front_panel_sim`](../../src/client_front_panel_sim/README.md) over
  localhost TCP, and feeds knob turns and presses back into the chip.
- **USB and the emulated computer** (`vmxdeck_client_usb.resc` + each board's
  `vmxdeck_usb_*.resc`, layered on Embr's [`EmbrUsbHostServer.cs`](https://github.com/kohsh/embr/blob/main/renode/models/EmbrUsbHostServer.cs)
  with `EmbrUsbOtgFs.cs` for STM32F4 / ESP32-P4 / ESP32-S3, `EmbrStm32UsbFs.cs`
  for STM32G4, or `EmbrRp2350Usb.cs` for RP2350):
  models the device controller's control/bulk transfers and suspend/resume
  interrupts. The computer on the other end of the cable resets the bus and
  enumerates the deck when the firmware connects. On its command port
  (`state`, `open`, `close`, `suspend`, `resume`, `touch`, `reset`,
  `powercycle`, one per line) it opens and closes the serial port
  (`SET_LINE_CODING`, then DTR, as macOS does), suspends and resumes the bus,
  sends the 1200-baud touch, and resets the board (`reset`, as the reset pin
  does) or cuts its power (`powercycle`, which also clears SRAM); its data port
  carries the CDC bytes. The newest connection to the data port owns it, as an
  updater takes a serial port over from the app that had it, and the one before
  gets it back when it closes. Without the USB script (`vmxdeck_client.resc`),
  the firmware detects that USB is absent and falls back to the board's debug
  UART.
- **Flash, reset causes, and bootloader startup** (`vmxdeck_board_*.resc`,
  loading Embr's `embr_*.resc` and flash twins: `EmbrStm32F4Flash.cs`,
  `EmbrStm32G4Flash.cs` with 2 KB pages & strict 64-bit ECC,
  `EmbrRp2350Flash.cs` with 4 KB QSPI sectors & BootROM, or
  `EmbrEspSpiFlash.cs` with the real mask ROM and flash MMU):
  models real erase/program semantics, persistent reset causes across resets,
  and starting from the bootloader before jumping into the app slot.

## Front-Panel Controls

| Control | Mouse | Keys | Firmware sees (board pins in [Hardware](hardware.md#wiring)) |
| :-- | :-- | :-- | :-- |
| K1 turn (select, page) | Wheel over K1, or drag | `W`/`S`, `↑`/`↓` | Encoder 1 quadrature (`TIM4`, `PIO0 SM0`, or `PCNT`) |
| K1 press (next mode) | Click K1 | `Tab`, `Enter` | Encoder 1 switch low, 20 ms debounce |
| K1 long press (sleep, wake) | Hold K1 700 ms, or right-click | `L` | Encoder 1 switch held 700 ms or more |
| K2 turn (volume, adjust) | Wheel over K2, or drag | `A`/`D`, `←`/`→` | Encoder 2 quadrature (`TIM3`, `PIO0 SM1`, or `PCNT`) |
| K2 press (mute, apply) | Click K2 | `M`, `Space` | Encoder 2 switch low, 20 ms debounce |
| Computer sleep, wake | **SLEEP** in the sidebar | `H` | USB suspend; resume (wakeup interrupt) |
| Screenshot | — | `F12` | Saves `vmxdeck_lcd_capture.bmp` |

## Host Controls

With the deck on USB-C, a sidebar beside the deck stands in for the
computer and the bench, and shows what the bootloader reports:

| Section | Buttons | What they do |
| :-- | :-- | :-- |
| COMPUTER | SLEEP (WAKE), OPEN PORT, CLOSE PORT | Suspend and resume the bus; open and close the serial port |
| BOARD | RESET, RESET+VOL, POWER CYCLE | Press the reset pin, alone or with the VOL knob held (the bootloader's update button); cut the power |
| BOOTLOADER | 1200 TOUCH, READ INFO, START APP, STAY IN BOOTLOADER | Ask the app to restart into the bootloader; read the bootloader's `INFO` and `STATUS`; restart it into the app, or into itself |
| UPDATE | IMAGE, FAULT, AT, CHECKS, START UPDATE | Send a package, with a fault part way through |

The faults are what goes wrong on a bench: **RESET** and **POWER CYCLE**
of the board, the computer's **DROP LINK** (the updater's connection
closes) and **HOST SLEEP**, **CORRUPT FRAME** (one bit of one frame
flipped on the way, which the frame's CRC catches) and **CORRUPT DATA** (one
byte of one write changed inside a well-formed frame, which only the deck's
check of the whole image catches). **AT** sets how much of the image is
written when it strikes. A second START UPDATE with no fault resumes an
interrupted one. Unsigned images ask for the knob on the deck's screen.
**CHECKS** set to DECK ONLY skips the computer's own checks of the image
(board, address, size, bootloader version), so the deck's refuse it and its
screen says why; every reason the deck refuses an image shows there in red.

`run_emulator.py` (built on Embr's `embr.emulator` and `embr.e2e`) builds the
packages to pick from (`sim/bootloader_packages.py`, wrapping Embr's
`embr.boot.packages`, into `build/bootloader-packages`): good
images of three versions; apps that drop USB, hang, crash, or crash later;
and images that are unsigned, signed by an unknown key, for another board,
for another address, too large, or for a newer bootloader. The panel (built on
Embr's `embr::sim_panel` and `embr::boot_bench`) can
also be scripted: `--press ACTION@MS` (`touch`, `reset`, `update`,
`vol-knob`, ...), `--caption TEXT@MS`, `--snapshot FILE@MS` (a BMP of the
window) and `--quit-after MS`; `run_emulator.py --panel-arg` passes them on.

`sim/bootloader_tour.py` (wrapping Embr's `embr.tour`) uses that for a narrated
tour of every flow above,
captioned in the window, with a snapshot of each step in
`build/bootloader-tour/` (`--list` prints the steps; `--headless` runs it
without a window). Add a scenario there when a new one needs showing.

The end-to-end tests are Tier 5 of the [Testing Strategy](testing_strategy.md).
