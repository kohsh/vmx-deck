# Hardware

The deck is a microcontroller board with a 2-inch 320×240 IPS screen and two
push-button rotary encoders. The reference deck is a WeAct STM32F411CEU6
"Black Pill"; the same firmware builds for five more targets (below). The
firmware that runs on them is described in [Firmware](../../src/client/README.md).

## Boards

Every board drives the same screen (`GMT020-02`, ST7789VW) and the same two
encoders, enumerates over USB-C as a `VXD-<UID>` deck and runs the same USB
bootloader, so the apps and `server` treat them alike: a deck reports its
board ID, and the apps offer it only packages built for that board (a
Pico 2 running the ARM build refuses the RISC-V one, and the other way
round). Each release ships every board's assets under its release tag
(`vmxdeck-firmware-<v>-<tag>.embr`, `-full.hex` / `.uf2` / `.bin`, `.elf`;
[Releasing](releasing.md)).

> **Only the Black Pill has been checked on hardware.** The other five boards
> build, pass the full-ELF Renode e2e (10 checks) and the bootloader e2e
> (E1-E14) in Renode ([Emulation](emulation.md)), and their images pass the
> vendor tools' checks (`picotool info`, `esptool image_info`), but their pin
> maps below come from the board packages and have not been wired up on a
> bench yet. Check them against your board's pinout before wiring.

| Board (`VMXDECK_BOARD`) | MCU | ISA | Flash | Board ID | Release tag | One-time install | Presets |
| :-- | :-- | :-- | :-- | :-- | :-- | :-- | :-- |
| WeAct Black Pill (`stm32f411ce_blackpill`) | STM32F411CEU6, 96 MHz | Arm Cortex-M4F | 512 KB internal | `0x0F411B01` | `blackpill-f411` | OpenOCD over SWD (`-full.hex`) | `firmware-debug` / `firmware-release` |
| WeAct STM32G474CE (`stm32g474ce_weact`) | STM32G474CEU6 | Arm Cortex-M4F | 512 KB internal | `0x04740B01` | `weact-g474` | OpenOCD over SWD (`-full.hex`) | `firmware-g474-*` |
| Raspberry Pi Pico 2, ARM (`rp2350_pico2_arm`) | RP2350 | Arm Cortex-M33 | 4 MB QSPI | `0x23500A01` | `pico2-rp2350-arm` | BOOTSEL UF2 (`-full.uf2`) | `firmware-pico2-arm-*` |
| Raspberry Pi Pico 2, RISC-V (`rp2350_pico2_riscv`) | RP2350 | Hazard3 RISC-V | 4 MB QSPI | `0x23500501` | `pico2-rp2350-riscv` | BOOTSEL UF2 (`-full.uf2`) | `firmware-pico2-riscv-*` |
| Waveshare ESP32-P4-Pico (`esp32p4_pico`) | ESP32-P4 | RISC-V (2 cores) | 16 MB | `0xE5329401` | `esp32p4-pico` | esptool (`-full.bin`) | `firmware-esp32p4-*` |
| Adafruit ESP32-S3 Feather (`esp32s3_feather`) | ESP32-S3 | Xtensa LX7 (2 cores) | 4 MB | `0xE5325301` | `esp32s3-feather` | esptool (`-full.bin`) | `firmware-esp32s3-*` |

The board ID is `VMXDECK_FLASH_BOARD_ID` in the board's
`src/bootloader/boards/<board>/flash_map.cmake`, and the release tag is the
board's `releaseTag` in `src/host_service/BoardCatalog.cpp`. With
`python3 vmxdeck.py --board <board>` (or `m` in the menu) the workbench
builds, flashes and emulates that board.

## Parts

| Part | Notes |
| :-- | :-- |
| WeAct Studio STM32F411CEU6 Black Pill | The board; powered and connected over its USB-C port |
| GMT020-02 2.0" 320×240 IPS TFT (ST7789VW) | The screen, on SPI1 with a PWM backlight |
| Two 5-pin rotary encoders with push switches | K1 (select and mode) and K2 (volume and mute) |
| WeAct Studio Mini Debugger (ST-Link V2-1 or CMSIS-DAP) | For flashing and the debug console only |
| Two 30-row (400 tie-point) breadboards and jumper wires | For bench assembly |

## Wiring

The six screen signals sit in a row along the Black Pill's right header
(`PA7`, `PA5`, `PA4`, `PA3`, `PA2`, and `PA1` for the `TIM2_CH2` backlight),
lined up with the screen's own header, and the six encoder signals in a row
along the left header (`PB3` to `PB8`). SWD (`PA13`/`PA14`), `USART1`
(`PA9`/`PA10`), USB (`PA11`/`PA12`), `PC13` and `PA0` stay free.

![Wiring schematic](../wiring_diagram.svg)

On two side-by-side breadboards, with a hole-by-hole checklist:

![Breadboard wiring](../breadboard_wiring_diagram.svg)

### Other Boards' Pin Maps

The other boards' pins, from their board packages
(`src/client/boards/<board>/board_config.c`, the source of truth). They
have not been wired on hardware yet (see above). The wiring schematics and
breadboard diagrams above are the Black Pill's; diagrams for the other
boards are future work.

| Signal | WeAct G474 | Pico 2 (ARM and RISC-V) | ESP32-P4-Pico | ESP32-S3 Feather |
| :-- | :-- | :-- | :-- | :-- |
| LCD MOSI / SCK | `PA7` / `PA5` (SPI1, DMA1) | `GP3` / `GP2` (SPI0, DMA) | `GPIO29` / `GPIO28` (SPI2, GDMA) | `GPIO35` (MO) / `GPIO36` (SCK) (SPI2, GDMA) |
| LCD RST / DC / CS | `PA4` / `PA3` / `PA2` | `GP4` / `GP5` / `GP6` | `GPIO30` / `GPIO31` / `GPIO32` | `GPIO5` / `GPIO6` / `GPIO9` |
| LCD backlight (PWM) | `PA1` (`TIM2_CH2`) | `GP7` (PWM3 B) | `GPIO33` (LEDC 0) | `GPIO10` (LEDC 0) |
| Encoder 1 (nav / mode) A / B | `PB6` / `PB7` (`TIM4`) | `GP10` / `GP11` (PIO0 SM0) | `GPIO45` / `GPIO46` (PCNT) | `GPIO18` (A0) / `GPIO17` (A1) (PCNT) |
| Encoder 1 switch | `PB8` | `GP12` | `GPIO47` | `GPIO16` (A2) |
| Encoder 2 (volume / mute) A / B | `PB4` / `PB5` (`TIM3`) | `GP13` / `GP14` (PIO0 SM1) | `GPIO48` / `GPIO49` (PCNT) | `GPIO15` (A3) / `GPIO14` (A4) (PCNT) |
| Encoder 2 switch | `PB3` | `GP15` | `GPIO50` | `GPIO8` (A5) |
| Status LED | `PC6` (active-high) | `GP25` (active-high) | `GPIO51` (active-high) | `GPIO13` (red LED, active-high) |
| Debug UART TX / RX (115200 8N1) | `PA9` / `PA10` (`USART1`) | `GP0` / `GP1` (`UART0`) | `GPIO37` / `GPIO38` (`UART0`) | `GPIO39` / `GPIO38` (`UART0`) |
| USB-C | `PA11` / `PA12` (USB FS) | the board's USB-C | dedicated pins (OTG HS at full speed) | `GPIO19` / `GPIO20` (OTG FS) |

The encoder switches are active-low with the internal pull-ups, as on the
Black Pill. The pins keep clear of each board's debug, boot and strapping
pins: SWD (`PA13`/`PA14`) on the G474; the BOOTSEL button and `GP22` on the
Pico 2; JTAG (`GPIO2`-`GPIO5`), the strapping pins and the USB PHY pads on the
ESP32-P4; the strapping pins (`GPIO0`, `GPIO3`, `GPIO45`, `GPIO46`), the
flash and PSRAM pins and the NeoPixel (`GPIO33`) on the Feather.

## The Two Links

On real hardware the deck's traffic and debugging use separate cables:

- **USB-C (`PA11`/`PA12`)** powers the board and carries the wire protocol.
  The board enumerates without drivers as **VMX Deck Audio Controller**
  (`0483:5740`, serial number `VXD-<UID>`), and the host finds it by that.
  The firmware never sends protocol traffic over `USART1` on real silicon.
- **The Mini Debugger** is for SWD flashing (`PA13`/`PA14`) and the debug
  console on `USART1` (`PA9`/`PA10`, 115200 8N1). Leave its `3V3` wire
  unplugged so the board is powered only from its own USB-C port; always
  connect `GND`.

In the emulator, the default script (`vmxdeck_client_usb.resc`) emulates the
`OTG_FS` controller via Embr's `EmbrUsbOtgFs.cs` so the firmware runs over
USB-C just as on real silicon. When launched with `--uart` (`vmxdeck_client.resc`,
without the USB peripheral), the same firmware notices and falls back to
speaking the protocol over emulated `USART1`.

| Mini Debugger | Black Pill | Notes |
| :-- | :-- | :-- |
| `SWDIO` | `PA13` | SWD data |
| `SWCLK` | `PA14` | SWD clock |
| `GND` | `GND` | Always connected |
| `3V3` | Unplugged | The board is powered from its USB-C port |
| `NRST` (optional) | `NRST` | Hardware reset; software reset works without it |
| `TX` | `PA10` (`USART1_RX`) | Debug console |
| `RX` | `PA9` (`USART1_TX`) | Timestamped `[VMX Deck]` boot, USB and link logs |

## Flashing

The deck runs the [USB bootloader](../../src/bootloader/README.md) in flash
sectors 0-2, which starts the app from its slot and takes new firmware over
USB, with no probe. The bootloader goes on once, over SWD, with an ST-Link or
CMSIS-DAP Mini Debugger (install OpenOCD from `vmxdeck.py`'s prerequisites
with `p` first):

```console
python3 vmxdeck.py --build firmware
python3 vmxdeck.py --run flash                                       # bootloader + client (firmware-debug), then the option bytes
python3 vmxdeck.py --firmware-preset firmware-release --run flash    # the smaller release build
python3 vmxdeck.py --run flash-usb                                   # later: update the client over USB (quit the app first)
python3 vmxdeck.py --run debug-uart                                  # the debug console
```

Or, with a release's assets:

```console
python3 tools/firmware/install_bootloader.py --image vmxdeck-firmware-<v>-blackpill-f411-full.hex
python3 tools/firmware/install_bootloader.py --image ... --probe stlink    # an ST-Link instead of CMSIS-DAP
python3 tools/firmware/install_bootloader.py --image ... --dry-run         # print the OpenOCD script (or the picotool / esptool command)
./server --update-firmware vmxdeck-firmware-<v>-blackpill-f411.embr        # later updates, or the apps' Settings > Devices
```

`install_bootloader.py` (a thin wrapper over Embr's
`embr.boot.install_bootloader`, alongside `tools/firmware/full_image.py` over
`embr.boot.full_image`) removes any write protection, erases the chip, writes
the full image (the bootloader, and the app installed in its slot), then sets
the option bytes the bootloader needs: write protection on sectors 0-2,
brown-out reset at level 3, no read protection, and the software watchdog. It
refuses a chip with read protection, and checks the option bytes it wrote. A
deck that ends up stuck can always be installed again the same way. Decks
from v0.4.0 and earlier, whose app ran from the start of flash, move over
with this once.

`client.elf` links into the slot, so it is for symbols (a debugger attached
to a running deck, crash addresses), not for flashing on its own.

### Other Boards

The other boards install the same way, through `vmxdeck.py` with the board
selected or with a release's `-full` image; after that, every board updates
over USB like the Black Pill (`python3 vmxdeck.py --board <board> --run
flash-usb`, `server --update-firmware vmxdeck-firmware-<v>-<tag>.embr`, or
the apps' **Settings > Devices**).

```console
python3 vmxdeck.py --board stm32g474ce_weact --run flash               # OpenOCD over SWD, as on the Black Pill
python3 vmxdeck.py --board rp2350_pico2_arm --run flash                # picotool over BOOTSEL USB
python3 vmxdeck.py --board esp32s3_feather --run flash                 # esptool over USB download mode
```

- **WeAct STM32G474CE (`weact-g474`):** over SWD with the Mini Debugger, as
  above (`PA13`/`PA14`, `GND`, the board powered from USB-C):
  `python3 tools/firmware/install_bootloader.py --mcu stm32g4 --image vmxdeck-firmware-<v>-weact-g474-full.hex`.
- **Pico 2, ARM or RISC-V (`pico2-rp2350-arm` / `pico2-rp2350-riscv`):**
  hold BOOTSEL while plugging the board in, then copy
  `vmxdeck-firmware-<v>-pico2-rp2350-<isa>-full.uf2` onto the `RP2350`
  drive, or run `python3 tools/firmware/install_bootloader.py --mcu rp2350
  --image ...-full.uf2` (`picotool load`; `brew install picotool` on macOS).
  A `-full.hex` image over SWD works too (`--mcu rp2350 --image ....hex`).
  Pick the image for the ISA you want: the bootloader of one refuses the
  other's packages.
- **ESP32-P4-Pico and ESP32-S3 Feather (`esp32p4-pico` / `esp32s3-feather`):**
  put the chip in its ROM download mode (hold BOOT, tap RESET), then write the
  whole-flash image from offset 0:
  `python3 tools/firmware/install_bootloader.py --mcu esp32s3 --image vmxdeck-firmware-<v>-esp32s3-feather-full.bin --port /dev/ttyACM0`
  (`esptool write_flash 0x0`; esptool comes with ESP-IDF, or
  `pip install esptool`). The image holds ESP-IDF's 2nd-stage bootloader, the
  partition table, the deck's bootloader and the app in its slot.

On Linux, give your user access to the boards' USB devices: the
`dialout` (or `uucp`) group for the ESP32 serial ports, and udev rules for
the Raspberry Pi RP2350 BOOTSEL device (`2e8a:000f`) if picotool reports a
permissions error.

On Linux, if OpenOCD reports `unable to open CMSIS-DAP device`, add a udev
rule in `/etc/udev/rules.d/60-cmsis-dap.rules`
(`SUBSYSTEM=="usb", ATTR{idVendor}=="0d28", ATTR{idProduct}=="0204", MODE="0666", TAG+="uaccess"`),
run `sudo udevadm control --reload-rules && sudo udevadm trigger`, and replug
the debugger.

## Connecting to a Host

Once flashed, plug the deck's USB-C port into the computer and turn on the
serial port in the app's settings (auto-detect is the default), or run
`server`. The host serves every deck plugged in, and decks can come and go
while it runs. See [Server](../../src/server/README.md) for how the deck
notices the host leaving.
