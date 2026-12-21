# Firmware

**Container.** `client.elf`, the hardware deck's firmware: FreeRTOS on the
STM32F411CE, drawing the screen and reading the knobs, and speaking the wire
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
| Diagnostics | Link state, round-trip time, frame and error counts |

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
A deck gets the bootloader once, over SWD, then takes updates over USB
([Hardware](../../docs/topics/hardware.md)).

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
  [HAL](https://github.com/kohsh/embr/blob/main/src/hal/README.md) (`embr::hal_backend`),
  [OS](https://github.com/kohsh/embr/blob/main/src/os/README.md) (`embr::os_freertos`),
  [bare Black Pill board](https://github.com/kohsh/embr/blob/main/src/board/stm32f411ce_blackpill/README.md) (`embr::board_stm32f411ce_blackpill`),
  and [Boot App](https://github.com/kohsh/embr/blob/main/src/boot/README.md) (`embr::boot_app`, `embr::boot_app_stm32f4`).

The UI renders into 320×24 strips sent to the screen by DMA.

## Building and Running

```console
cmake --preset firmware-debug && cmake --build --preset firmware-debug --parallel
```

[Hardware](../../docs/topics/hardware.md) covers wiring and flashing, and
[Emulation](../../docs/topics/emulation.md) runs it without hardware. API:
[`vmxdeck_client_firmware`](https://kohsh.github.io/vmx-deck/group__vmxdeck__client__firmware.html).
