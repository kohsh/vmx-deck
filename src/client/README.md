# Firmware

**Container.** `client.elf`, the hardware deck's firmware: FreeRTOS across
all six supported boards (WeAct STM32F411CE Black Pill, WeAct STM32G474CE,
Raspberry Pi Pico 2 ARM & RISC-V, Waveshare ESP32-P4-Pico, and Adafruit
ESP32-S3 Feather; see [Hardware](../../docs/topics/hardware.md)), drawing the
320×240 screen, reading the two rotary encoders, and speaking the wire
protocol to the host over USB.

![The firmware's screens](../../docs/firmware_modes.png)

## Screens and Knobs

K1 pushes to the next screen; K2 turns the volume and pushes to mute.

| Screen | Shows |
| :-- | :-- |
| Mixer | Every device and app, with volume and level; K1 selects |
| Focus | The selected device or app, large, with a level meter |
| Faders | A bank of vertical faders |
| Settings | Peak meter rate, volume step, backlight, resync |
| Diagnostics | Five pages, by turning knob 1; the bar at the right shows which one is open: the link (state, round-trip time, frame and error counts), the system, the bootloader, each task's share of the CPU over 4 seconds and over a minute, and performance: the delay from a knob to the screen, the mixer's frames over its last 10 seconds, and what the chip does when idle. A stack's figure is the least that the task has had left, in bytes; the heap reads "not used" on the boards whose firmware takes nothing from it. Time in an interrupt counts for the task that it interrupted |

Holding K1 puts the deck to sleep and wakes it. With no host it shows
**Waiting for Host**.

## The Image

`client.elf` runs from the bootloader's app slot ([Bootloader](../bootloader/README.md)),
linked by Embr's `embr_boot_app_link()` from the board's flash map
(`src/bootloader/boards/<board>/flash_map.cmake`); the bootloader starts it,
and it confirms itself once healthy. With `EMBR_BOOT_TOOL` set to a host
build's `embr_boot_tool`, the build also packs `client.bin` into
`client.embr`, the update package, signed with the test key
(`VMXDECK_FIRMWARE_SIGNING_KEY` and `_KEY_ID` name another, as the release
workflow does with the release key; see
[Releasing](../../docs/topics/releasing.md#deck-firmware-the-release-key)).
A deck gets its bootloader once (SWD on STM32, BOOTSEL UF2 on Pico 2, or
`esptool` on ESP32), then takes updates over USB
([Hardware](../../docs/topics/hardware.md#flashing)).

## Inside

- `main.c` and `system_context.c`: the one global object tree
  (`gVmxDeckSystem`) and start-up.
- `tasks/`: the FreeRTOS tasks: protocol, input and display, and the health
  task that feeds the bootloader's watchdog while the other three check in,
  then confirms the image (`task_health.c`).
- `board.h` and `boards/`: the board package (`vmxdeck::board`), the only
  place pins and peripherals are named. Each board's directory holds its
  `board.cmake` and its own values (`board_params.h`); the code is its
  family's, shared by the family's boards: `boards/stm32_common/`,
  `boards/rp2350_pico2_common/` or `boards/esp32_common/` (`board_config.c`,
  the descriptor; `board_irqs.c`, the vectors; `board_boot.c`, the app's
  side of the bootloader contract, through Embr's `embr::boot_app`: the
  flash map, and the fault hook that records a crash), with the family's
  `family.cmake` and, on STM32 and RP2350, its FreeRTOS and vendor HAL
  configs (`config/`).
- Built from [Client Core](../client_core/README.md),
  [Board Spec](../board_spec/README.md),
  [Wire Protocol](../wire_protocol/README.md) (over Embr's `embr::codec`), and
  Embr's firmware modules:
  [drivers](https://github.com/kohsh/embr/blob/main/src/drv/README.md) (`embr::drv`),
  [HAL](https://github.com/kohsh/embr/blob/main/src/hal/README.md) (`embr::hal_backend`: `stm32f4`, `stm32g4`, `rp2350`, or `espidf`),
  [OS](https://github.com/kohsh/embr/blob/main/src/os/README.md) (`embr::os_freertos` or `embr::os_espidf`),
  the selected bare board (`embr::board_*`, or ESP-IDF start-up),
  and [Boot App](https://github.com/kohsh/embr/blob/main/src/boot/README.md) (`embr::boot_app`, `embr::boot_app_*`).

The UI renders into 320×24 strips sent to the screen by DMA. Of each strip only the part that has
changed is sent (`vmxDeckUiShown_t`), which takes a full screen 51 ms and a volume step 3.

## Building and Running

```console
python3 vmxdeck.py --board <board> --build firmware
# or directly with any board's preset (see docs/topics/development.md):
cmake --preset <board-preset> && cmake --build --preset <board-preset> --parallel
```

[Hardware](../../docs/topics/hardware.md) covers wiring and flashing, and
[Emulation](../../docs/topics/emulation.md) runs it without hardware. API:
[`vmxdeck_client_firmware`](https://kohsh.github.io/vmx-deck/group__vmxdeck__client__firmware.html).
