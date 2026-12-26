# Hardware

A VMX Deck pairs a supported microcontroller board with a 2-inch 320×240 IPS
screen (`GMT020-02`, ST7789VW) and two push-button rotary encoders. The same
firmware and USB bootloader support six first-class board targets across
STM32, RP2350, and ESP32; see [Firmware](../../src/client/README.md) for the
firmware architecture.

## Boards

Every supported board drives the same screen (`GMT020-02`, ST7789VW) and the
same two encoders, enumerates over USB as a `VXD-<UID>` deck, and runs the
same USB bootloader, so the desktop apps and `server` treat them identically:
a deck reports its board ID, and the apps offer it only packages built for
that board (for example, a Pico 2 running the ARM build refuses the RISC-V
package, and vice versa). Each release ships every board's assets under its
release tag (`vmxdeck-firmware-<v>-<tag>.embr`, `-full.hex` / `.uf2` /
`.bin`, `.elf`; [Releasing](releasing.md)).

> **Bench verification status:** Only the Black Pill has been wired and
> checked on physical silicon so far. All six boards build cleanly, pass the
> full-ELF Renode e2e suite (10 checks) and bootloader e2e suite (E1-E14)
> ([Emulation](emulation.md)), and pass their vendor image validators
> (`picotool info`, `esptool image_info`). The other five boards' pin maps
> are verified against their official schematics and board packages; double
> check them against your board's silkscreen before powering on.

| Board (`VMXDECK_BOARD`) | MCU | ISA | Flash | Board ID | Release tag | One-time install | Presets |
| :-- | :-- | :-- | :-- | :-- | :-- | :-- | :-- |
| WeAct Black Pill (`stm32f411ce_blackpill`) | STM32F411CEU6, 96 MHz | Arm Cortex-M4F | 512 KB internal | `0x0F411B01` | `blackpill-f411` | OpenOCD over SWD (`-full.hex`) | `firmware-debug` / `firmware-release` |
| WeAct STM32G474CE (`stm32g474ce_weact`) | STM32G474CEU6, 170 MHz | Arm Cortex-M4F | 512 KB internal | `0x04740B01` | `weact-g474` | OpenOCD over SWD (`-full.hex`) | `firmware-g474-*` |
| Raspberry Pi Pico 2, ARM (`rp2350_pico2_arm`) | RP2350, 150 MHz | Arm Cortex-M33 | 4 MB QSPI | `0x23500A01` | `pico2-rp2350-arm` | BOOTSEL UF2 (`-full.uf2`) | `firmware-pico2-arm-*` |
| Raspberry Pi Pico 2, RISC-V (`rp2350_pico2_riscv`) | RP2350, 150 MHz | Hazard3 RISC-V | 4 MB QSPI | `0x23500501` | `pico2-rp2350-riscv` | BOOTSEL UF2 (`-full.uf2`) | `firmware-pico2-riscv-*` |
| Waveshare ESP32-P4-Pico (`esp32p4_pico`) | ESP32-P4 | RISC-V (2 cores) | 16 MB | `0xE5329401` | `esp32p4-pico` | esptool (`-full.bin`) | `firmware-esp32p4-*` |
| Adafruit ESP32-S3 Feather (`esp32s3_feather`) | ESP32-S3 | Xtensa LX7 (2 cores) | 4 MB | `0xE5325301` | `esp32s3-feather` | esptool (`-full.bin`) | `firmware-esp32s3-*` |

The board ID is `VMXDECK_FLASH_BOARD_ID` in the board's
`src/bootloader/boards/<board>/flash_map.cmake`, and the release tag is the
board's `releaseTag` in `src/host_service/BoardCatalog.cpp`. With
`python3 vmxdeck.py --board <board>` (or `m` in the menu), the workbench
builds, flashes, and emulates that board.

## Parts

| Part | Notes |
| :-- | :-- |
| One supported MCU board from the table above | Powered and connected over its USB deck link |
| GMT020-02 2.0" 320×240 IPS TFT (ST7789VW) | 8-pin 3.3 V SPI display with PWM backlight |
| Two 5-pin rotary encoders with push switches (HW-040) | Enc 1 (select / mode) and Enc 2 (volume / mute) |
| Two 30-row (400 tie-point) breadboards and jumper wires | Dual-breadboard bench layout (board on Left, screen on Right) |
| SWD debug probe (ST-Link V2-1 or CMSIS-DAP) | Required for initial flashing on STM32 boards (`stm32f411ce_blackpill`, `stm32g474ce_weact`); optional for SWD debugging on RP2350 |
| 3.3 V USB-TTL serial adapter | Optional debug console on STM32, Pico 2, and ESP32-S3 Feather (ESP32-P4-Pico includes an onboard CH343P USB-C UART0 bridge) |

## Wiring

Every board follows the same dual-breadboard layout, all at 3.3 V: the MCU
board sits on **Breadboard A** with the **six display signals grouped along
the right header** facing **Breadboard B** (`GMT020-02`) for short, direct
jumpers with minimal or zero wire crossings, and the **six encoder signals
grouped along the left header** (active-low on internal pull-ups) routed via
the left gutter to two HW-040 encoders at the bottom of the boards.

Each board's source-of-truth pin map lives in `src/client/boards/<board>/`
(`board_params.h` or `board_config.c`). `tools/docs/generate_wiring.py`
generates both the physical-header wiring schematic and the matching
dual-30-row breadboard layout directly from those files (`--check` fails if
any diagram drifts out of sync).

<div class="tabbed">
<ul>
<li><b class="tab-title">Black Pill</b>
<p>On the 2×20 WeAct STM32F411CE Black Pill (0.6 in pitch), the six screen signals sit in a row along the right header (<code>PA7</code>, <code>PA5</code>, <code>PA4</code>, <code>PA3</code>, <code>PA2</code>, and <code>PA1</code> for the <code>TIM2_CH2</code> backlight) facing the screen, and the six encoder signals sit in a row along the left header (<code>PB3</code>–<code>PB8</code>). SWD (<code>PA13</code>/<code>PA14</code>), <code>USART1</code> (<code>PA9</code>/<code>PA10</code>), USB (<code>PA11</code>/<code>PA12</code>), <code>PC13</code>, and <code>PA0</code> stay free.</p>
<p><img src="../wiring_diagram.svg" alt="Black Pill wiring schematic"></p>
<table>
<tr><th>Signal</th><th>Pin</th><th>Peripheral</th></tr>
<tr><td>LCD MOSI / SCK</td><td><code>PA7</code> / <code>PA5</code></td><td>SPI1, DMA2</td></tr>
<tr><td>LCD RST / DC / CS</td><td><code>PA4</code> / <code>PA3</code> / <code>PA2</code></td><td>GPIO</td></tr>
<tr><td>LCD backlight</td><td><code>PA1</code></td><td><code>TIM2_CH2</code> PWM</td></tr>
<tr><td>Encoder 1 (select / mode) A / B, switch</td><td><code>PB6</code> / <code>PB7</code>, <code>PB8</code></td><td><code>TIM4</code></td></tr>
<tr><td>Encoder 2 (volume / mute) A / B, switch</td><td><code>PB4</code> / <code>PB5</code>, <code>PB3</code></td><td><code>TIM3</code></td></tr>
<tr><td>Status LED</td><td><code>PC13</code> (active-low)</td><td>GPIO</td></tr>
<tr><td>Debug UART TX / RX</td><td><code>PA9</code> / <code>PA10</code></td><td><code>USART1</code></td></tr>
<tr><td>USB-C</td><td><code>PA11</code> / <code>PA12</code></td><td>OTG FS</td></tr>
</table>
<p>On two side-by-side 30-row breadboards, with a hole-by-hole bench table:</p>
<p><img src="../breadboard_wiring_diagram.svg" alt="Black Pill breadboard wiring"></p>
</li>
<li><b class="tab-title">WeAct G474</b>
<p>On the 2×24 WeAct STM32G474CE Long board (0.6 in pitch), the right header matches the Black Pill's screen cluster (<code>PA7</code>, <code>PA5</code>, <code>PA4</code>, <code>PA3</code>, <code>PA2</code>, <code>PA1</code>) and the left header groups the encoders on <code>PB3</code>–<code>PB7</code> plus <code>PB9</code>. Because <code>PB8</code> is <code>BOOT0</code> (pulled down on the PCB and not routed to the Long header), Encoder 1's push switch moves to the adjacent <code>PB9</code> pin; the status LED is on <code>PC6</code> (active-high). SWD (<code>PA13</code>/<code>PA14</code>) and <code>USART1</code> (<code>PA9</code>/<code>PA10</code>) stay free.</p>
<p><img src="../wiring_stm32g474ce_weact.svg" alt="WeAct G474 wiring schematic"></p>
<table>
<tr><th>Signal</th><th>Pin</th><th>Peripheral</th></tr>
<tr><td>LCD MOSI / SCK</td><td><code>PA7</code> / <code>PA5</code></td><td>SPI1, DMA1</td></tr>
<tr><td>LCD RST / DC / CS</td><td><code>PA4</code> / <code>PA3</code> / <code>PA2</code></td><td>GPIO</td></tr>
<tr><td>LCD backlight</td><td><code>PA1</code></td><td><code>TIM2_CH2</code> PWM</td></tr>
<tr><td>Encoder 1 (select / mode) A / B, switch</td><td><code>PB6</code> / <code>PB7</code>, <code>PB9</code></td><td><code>TIM4</code></td></tr>
<tr><td>Encoder 2 (volume / mute) A / B, switch</td><td><code>PB4</code> / <code>PB5</code>, <code>PB3</code></td><td><code>TIM3</code></td></tr>
<tr><td>Status LED</td><td><code>PC6</code> (active-high)</td><td>GPIO</td></tr>
<tr><td>Debug UART TX / RX</td><td><code>PA9</code> / <code>PA10</code></td><td><code>USART1</code></td></tr>
<tr><td>USB-C</td><td><code>PA11</code> / <code>PA12</code></td><td>USB FS</td></tr>
</table>
<p>On two side-by-side 30-row breadboards, with a hole-by-hole bench table:</p>
<p><img src="../breadboard_stm32g474ce_weact.svg" alt="WeAct G474 breadboard wiring"></p>
</li>
<li><b class="tab-title">Pico 2</b>
<p>Both the ARM (<code>rp2350_pico2_arm</code>) and RISC-V (<code>rp2350_pico2_riscv</code>) builds share this pinout on the 2×20 DIP header (0.7 in pitch). The six screen signals sit on the right header facing Breadboard B (<code>SPI1</code> on <code>GP27</code>/<code>GP26</code>, plus <code>GP21</code>–<code>GP18</code> for RST/DC/CS/<code>PWM1_A</code> BL), while the six encoder signals sit in a contiguous block along the left header (<code>GP10</code>–<code>GP15</code>) in the same top-to-bottom order as the STM32 boards. <code>UART0</code> (<code>GP0</code>/<code>GP1</code>), the BOOTSEL button, <code>GP22</code>, and the bottom 3-pin SWD header stay free.</p>
<p><img src="../wiring_rp2350_pico2.svg" alt="Pico 2 wiring schematic"></p>
<table>
<tr><th>Signal</th><th>Pin</th><th>Peripheral</th></tr>
<tr><td>LCD MOSI / SCK</td><td><code>GP27</code> / <code>GP26</code></td><td>SPI1, DMA</td></tr>
<tr><td>LCD RST / DC / CS</td><td><code>GP21</code> / <code>GP20</code> / <code>GP19</code></td><td>GPIO</td></tr>
<tr><td>LCD backlight</td><td><code>GP18</code></td><td>PWM1 A</td></tr>
<tr><td>Encoder 1 (select / mode) A / B, switch</td><td><code>GP13</code> / <code>GP14</code>, <code>GP15</code></td><td>PIO0 SM0</td></tr>
<tr><td>Encoder 2 (volume / mute) A / B, switch</td><td><code>GP11</code> / <code>GP12</code>, <code>GP10</code></td><td>PIO0 SM1</td></tr>
<tr><td>Status LED</td><td><code>GP25</code> (active-high)</td><td>GPIO</td></tr>
<tr><td>Debug UART TX / RX</td><td><code>GP0</code> / <code>GP1</code></td><td><code>UART0</code></td></tr>
<tr><td>USB</td><td>micro-USB</td><td>dedicated USB PHY</td></tr>
</table>
<p>On two side-by-side 30-row breadboards, with a hole-by-hole bench table:</p>
<p><img src="../breadboard_rp2350_pico2.svg" alt="Pico 2 breadboard wiring"></p>
</li>
<li><b class="tab-title">ESP32-P4-Pico</b>
<p>On the 2×20 Waveshare ESP32-P4-Pico (0.7 in pitch), every signal lives on the physical 2×20 header with zero wire crossings on the display side. The right header maps 1:1 to the <code>GMT020-02</code> pins (<code>GPIO20</code> SCK, <code>GPIO21</code> MOSI, <code>GPIO22</code> RST, <code>GPIO23</code> DC, <code>GPIO26</code> CS, <code>GPIO27</code> BL via the GPIO matrix), and the left header groups the encoders on <code>GPIO18</code>–<code>GPIO14</code> plus <code>GPIO6</code>. The top USB-C port connects directly to the onboard CH343P USB-to-<code>UART0</code> bridge (<code>GPIO37</code>/<code>GPIO38</code>), while the deck's USB OTG HS link uses the bottom 4-pin MX1.25 USB connector. Strapping pins (<code>GPIO34</code>–<code>GPIO38</code>), JTAG (<code>GPIO2</code>–<code>GPIO5</code>), flash, and PSRAM stay clear.</p>
<p><img src="../wiring_esp32p4_pico.svg" alt="ESP32-P4-Pico wiring schematic"></p>
<table>
<tr><th>Signal</th><th>Pin</th><th>Peripheral</th></tr>
<tr><td>LCD MOSI / SCK</td><td><code>GPIO21</code> / <code>GPIO20</code></td><td>SPI2, GDMA</td></tr>
<tr><td>LCD RST / DC / CS</td><td><code>GPIO22</code> / <code>GPIO23</code> / <code>GPIO26</code></td><td>GPIO</td></tr>
<tr><td>LCD backlight</td><td><code>GPIO27</code></td><td>LEDC channel 0</td></tr>
<tr><td>Encoder 1 (select / mode) A / B, switch</td><td><code>GPIO15</code> / <code>GPIO14</code>, <code>GPIO6</code></td><td>PCNT</td></tr>
<tr><td>Encoder 2 (volume / mute) A / B, switch</td><td><code>GPIO17</code> / <code>GPIO16</code>, <code>GPIO18</code></td><td>PCNT</td></tr>
<tr><td>Status LED</td><td><code>GPIO54</code> (active-high)</td><td>GPIO</td></tr>
<tr><td>Debug UART TX / RX</td><td><code>GPIO37</code> / <code>GPIO38</code> (onboard CH343P USB-C)</td><td><code>UART0</code></td></tr>
<tr><td>USB</td><td>bottom MX1.25 USB-OTG connector</td><td>OTG HS at full speed</td></tr>
</table>
<p>On two side-by-side 30-row breadboards, with a hole-by-hole bench table:</p>
<p><img src="../breadboard_esp32p4_pico.svg" alt="ESP32-P4-Pico breadboard wiring"></p>
</li>
<li><b class="tab-title">ESP32-S3 Feather</b>
<p>On the Adafruit ESP32-S3 Feather (16-pin left + 12-pin right, 0.8 in pitch, bottom-aligned), all six display signals sit in six consecutive pins on the right header in exact 1:1 <code>GMT020-02</code> order with zero wire crossings: native <code>FSPICLK</code> (<code>D12</code>/<code>GPIO12</code>) and <code>FSPID</code> (<code>D11</code>/<code>GPIO11</code>), followed by <code>D10</code> (RST), <code>D9</code> (DC), <code>D6</code> (CS), and <code>D5</code> (BL). The six encoder signals sit in a contiguous block on the left header (<code>A0</code>–<code>A5</code>: <code>GPIO18</code>, <code>17</code>, <code>16</code>, <code>15</code>, <code>14</code>, <code>8</code>), with <code>UART0</code> on <code>TX</code>/<code>RX</code> (<code>GPIO39</code>/<code>GPIO38</code>) and the red LED on <code>D13</code> (<code>GPIO13</code>). Strapping pins (<code>GPIO0</code>, <code>GPIO3</code>, <code>GPIO45</code>, <code>GPIO46</code>), flash, PSRAM, USB pads, and the NeoPixel (<code>GPIO33</code>) stay clear.</p>
<p><img src="../wiring_esp32s3_feather.svg" alt="ESP32-S3 Feather wiring schematic"></p>
<table>
<tr><th>Signal</th><th>Pin</th><th>Peripheral</th></tr>
<tr><td>LCD MOSI / SCK</td><td><code>D11</code> (<code>GPIO11</code>) / <code>D12</code> (<code>GPIO12</code>)</td><td>SPI2 (native FSPI), GDMA</td></tr>
<tr><td>LCD RST / DC / CS</td><td><code>D10</code> (<code>GPIO10</code>) / <code>D9</code> (<code>GPIO9</code>) / <code>D6</code> (<code>GPIO6</code>)</td><td>GPIO</td></tr>
<tr><td>LCD backlight</td><td><code>D5</code> (<code>GPIO5</code>)</td><td>LEDC channel 0</td></tr>
<tr><td>Encoder 1 (select / mode) A / B, switch</td><td><code>A3</code> (<code>GPIO15</code>) / <code>A4</code> (<code>GPIO14</code>), <code>A5</code> (<code>GPIO8</code>)</td><td>PCNT</td></tr>
<tr><td>Encoder 2 (volume / mute) A / B, switch</td><td><code>A0</code> (<code>GPIO18</code>) / <code>A1</code> (<code>GPIO17</code>), <code>A2</code> (<code>GPIO16</code>)</td><td>PCNT</td></tr>
<tr><td>Status LED</td><td><code>D13</code> (<code>GPIO13</code>, red, active-high)</td><td>GPIO</td></tr>
<tr><td>Debug UART TX / RX</td><td><code>TX</code> (<code>GPIO39</code>) / <code>RX</code> (<code>GPIO38</code>)</td><td><code>UART0</code></td></tr>
<tr><td>USB-C</td><td><code>GPIO19</code> / <code>GPIO20</code></td><td>OTG FS</td></tr>
</table>
<p>On two side-by-side 30-row breadboards, with a hole-by-hole bench table:</p>
<p><img src="../breadboard_esp32s3_feather.svg" alt="ESP32-S3 Feather breadboard wiring"></p>
</li>
</ul>
</div>

## The Two Links

On real hardware, deck protocol traffic and debug logging stay separate:

- **USB deck link:** powers the board (except ESP32-P4-Pico's split top/bottom
  ports) and carries the binary wire protocol. Every board enumerates without
  custom drivers as **VMX Deck Audio Controller** (`0483:5740`, serial number
  `VXD-<UID>`), and the host discovers every attached deck automatically. On
  real silicon the firmware never sends protocol frames over the debug UART.
- **Debug UART (115200 8N1):** emits timestamped `[VMX Deck]` boot, USB, and
  link diagnostics.
  - **STM32 Black Pill & WeAct G474:** `USART1` (`PA9` TX / `PA10` RX) plus
    SWD (`PA13` SWDIO / `PA14` SWCLK) on a Mini Debugger (ST-Link V2-1 or
    CMSIS-DAP). Leave the probe's `3V3` wire unplugged so the board is
    powered solely from USB-C; always connect `GND`.
  - **Pico 2 (ARM & RISC-V):** `UART0` (`GP0` TX / `GP1` RX) via a 3.3 V
    USB-TTL adapter (plus optional 3-pin SWD header).
  - **ESP32-P4-Pico:** `UART0` (`GPIO37` TX / `GPIO38` RX) is already wired
    to the top USB-C port via an onboard CH343P bridge; no external adapter
    is needed.
  - **ESP32-S3 Feather:** `UART0` (`TX`/`GPIO39`, `RX`/`GPIO38`) via a 3.3 V
    USB-TTL adapter.

In Renode emulation, every board runs its emulated USB device peripheral by
default (`EmbrUsbOtgFs`, `EmbrStm32UsbFs`, `EmbrRp2350Usb`, or
`EmbrEspUsbOtg`) so the firmware speaks the exact same USB CDC ACM protocol
as real silicon. On boards that support `--uart` fallback, launching without
the USB peripheral lets the firmware speak the protocol over its emulated
debug UART.

| SWD / Debug Probe (STM32) | Black Pill / WeAct G474 | Notes |
| :-- | :-- | :-- |
| `SWDIO` | `PA13` | SWD data |
| `SWCLK` | `PA14` | SWD clock |
| `GND` | `GND` | Always connected |
| `3V3` | Unplugged | Board is powered from its own USB-C port |
| `NRST` (optional) | `NRST` | Hardware reset; software reset works without it |
| `TX` | `PA10` (`USART1_RX`) | Debug console input |
| `RX` | `PA9` (`USART1_TX`) | Timestamped `[VMX Deck]` boot, USB, and link logs |

## Flashing

Every board runs the [USB bootloader](../../src/bootloader/README.md) from a
protected boot region, boots the client firmware from its slot, and takes
later updates over USB with no debug probe. You only need the board's
initial install method once; after that, every board updates identically over
USB (`python3 vmxdeck.py --board <board> --run flash-usb`,
`./server --update-firmware vmxdeck-firmware-<v>-<tag>.embr`, or the apps'
**Settings > Devices**).

### From a Source Checkout (`vmxdeck.py`)

Select any board with `--board <board>` (or `m` in the interactive menu):

```console
python3 vmxdeck.py --board <board> --build firmware
python3 vmxdeck.py --board <board> --run flash         # one-time full install (bootloader + client)
python3 vmxdeck.py --board <board> --run flash-usb     # later: update client over USB (quit the app first)
python3 vmxdeck.py --board <board> --run debug-uart    # open the 115200 8N1 debug console
```

### From Release Assets (`install_bootloader.py`)

Each board family uses its native one-time flash transport through
`tools/firmware/install_bootloader.py` (a thin wrapper over Embr's
`embr.boot.install_bootloader`, alongside `tools/firmware/full_image.py`).
Pass `--dry-run` to inspect the exact OpenOCD, `picotool`, or `esptool`
command before running it:

#### STM32 (`stm32f411ce_blackpill`, `stm32g474ce_weact`) — OpenOCD over SWD

Install OpenOCD from `vmxdeck.py`'s prerequisites (`p`), connect a CMSIS-DAP
or ST-Link probe (`PA13`/`PA14`, `GND`, powered from USB-C), and flash the
`-full.hex` image:

```console
python3 tools/firmware/install_bootloader.py --mcu stm32f4 --image vmxdeck-firmware-<v>-blackpill-f411-full.hex
python3 tools/firmware/install_bootloader.py --mcu stm32g4 --image vmxdeck-firmware-<v>-weact-g474-full.hex
python3 tools/firmware/install_bootloader.py --mcu stm32f4 --image ... --probe stlink
```

On STM32, `install_bootloader.py` clears write protection, erases the chip,
writes the bootloader and client slot, and programs the required option bytes
(bootloader write protection, brown-out reset level 3, no read protection,
software watchdog), refusing chips with read protection enabled.

#### Raspberry Pi Pico 2 (`rp2350_pico2_arm`, `rp2350_pico2_riscv`) — BOOTSEL UF2 or `picotool`

Hold **BOOTSEL** while plugging the board in and copy
`vmxdeck-firmware-<v>-pico2-rp2350-<isa>-full.uf2` onto the mounted `RP2350`
drive, or flash with `picotool`:

```console
python3 tools/firmware/install_bootloader.py --mcu rp2350 --image vmxdeck-firmware-<v>-pico2-rp2350-arm-full.uf2
python3 tools/firmware/install_bootloader.py --mcu rp2350 --image vmxdeck-firmware-<v>-pico2-rp2350-riscv-full.uf2
```

A `-full.hex` image over SWD works as well (`--mcu rp2350 --image ....hex`).
Pick the image matching the ISA you want: the ARM and RISC-V bootloaders use
distinct board IDs and reject each other's `.embr` packages.

#### ESP32 (`esp32p4_pico`, `esp32s3_feather`) — `esptool` over ROM download mode

Enter ROM download mode (hold **BOOT**, tap **RESET**) and flash the
whole-flash `-full.bin` image at offset `0x0` (which bundles ESP-IDF's
2nd-stage bootloader, partition table, the VMX Deck bootloader, and the
client slot):

```console
python3 tools/firmware/install_bootloader.py --mcu esp32p4 --image vmxdeck-firmware-<v>-esp32p4-pico-full.bin --port /dev/ttyACM0
python3 tools/firmware/install_bootloader.py --mcu esp32s3 --image vmxdeck-firmware-<v>-esp32s3-feather-full.bin --port /dev/ttyACM0
```

`client.elf` links into the application slot and is for debugger symbols and
crash backtraces, not standalone flashing. Any deck that ends up stuck can
always be recovered by repeating its one-time install above.

### Linux USB Permissions

For using a deck, `server --install` sets up access to it (see
[Server](../../src/server/README.md#on-linux)). For building and flashing, grant your
user access to the boards' USB devices:

- **ESP32 serial ports:** add your user to the `dialout` (or `uucp`) group.
- **Pico 2 BOOTSEL (`2e8a:000f`):** add a udev rule if `picotool` reports a
  permissions error.
- **STM32 CMSIS-DAP probe:** if OpenOCD reports
  `unable to open CMSIS-DAP device`, add `/etc/udev/rules.d/60-cmsis-dap.rules`
  with `SUBSYSTEM=="usb", ATTR{idVendor}=="0d28", ATTR{idProduct}=="0204", MODE="0666", TAG+="uaccess"`,
  run `sudo udevadm control --reload-rules && sudo udevadm trigger`, and replug
  the probe.

## Connecting to a Host

Once flashed, plug the deck's USB port into the computer and enable the
serial port in the desktop app's settings (auto-detect is the default), or
run `server`. The host serves every attached deck across any mix of boards,
and decks can come and go while it runs. See
[Server](../../src/server/README.md) for how the deck notices the host
leaving.
