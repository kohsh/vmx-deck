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

In the emulator, where there is no USB peripheral, the same `client.elf`
notices and speaks the protocol over the emulated `USART1` instead.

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

With `vmxdeck.py` (it finds an ST-Link or CMSIS-DAP Mini Debugger; install
OpenOCD from its prerequisites with `p` first):

```console
python3 vmxdeck.py --build firmware
python3 vmxdeck.py --run flash                                       # firmware-debug
python3 vmxdeck.py --firmware-preset firmware-release --run flash    # the smaller release build
python3 vmxdeck.py --run debug-uart                                  # the debug console
```

Or by hand:

```console
# OpenOCD, ST-Link Mini Debugger (use interface/cmsis-dap.cfg and "transport select swd" for CMSIS-DAP)
openocd -f interface/stlink.cfg -c "transport select hla_swd" -c "adapter speed 1000" \
        -f target/stm32f4x.cfg \
        -c "program build/firmware-debug/src/client/client.elf verify reset exit"

# probe-rs
probe-rs download --chip STM32F411CEUx build/firmware-debug/src/client/client.elf
probe-rs reset --chip STM32F411CEUx

# pyocd
pyocd flash -t stm32f411ceux -f 1000k build/firmware-debug/src/client/client.elf

# USB DFU, with no debugger: hold BOOT0, tap NRST, release BOOT0
arm-none-eabi-objcopy -O binary build/firmware-debug/src/client/client.elf build/firmware-debug/src/client/client.bin
dfu-util -a 0 -s 0x08000000:leave -D build/firmware-debug/src/client/client.bin
```

### With the USB Bootloader

A deck with the bootloader (sectors 0-2) runs its app from the slot, and
takes new firmware over USB with no probe. It goes on once, over SWD:

```console
python3 vmxdeck.py --run flash-full   # bootloader + client, then the option bytes (OpenOCD)
python3 vmxdeck.py --run flash-usb    # later: update the client over USB (quit the app first)
```

Or, with a release's assets:

```console
python3 tools/firmware/install_bootloader.py --image vmxdeck-firmware-<v>-blackpill-f411-full.hex
python3 tools/firmware/install_bootloader.py --image ... --probe stlink    # an ST-Link instead of CMSIS-DAP
./server --update-firmware vmxdeck-firmware-<v>-blackpill-f411.embr        # later updates, or the apps' Update Firmware
```

`install_bootloader.py` removes any write protection, erases the chip, writes
the full image, then sets the option bytes the bootloader needs: write
protection on sectors 0-2, brown-out reset at level 3, no read protection,
and the software watchdog. It refuses a chip with read protection, and checks
the option bytes it wrote. A deck that ends up stuck can always be installed
again the same way. Once a deck has the bootloader, the plain `flash` recipe
(`client.elf` from the start of flash) fails on the write protection: use
`flash-full` or `flash-usb`.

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
