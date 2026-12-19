# Hardware

The deck is a WeAct STM32F411CEU6 "Black Pill" with a 2-inch 320×240 IPS
screen and two push-button rotary encoders. The firmware that runs on it is
described in [Firmware](../../src/client/README.md).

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
python3 tools/firmware/install_bootloader.py --image ... --dry-run         # print the OpenOCD script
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
