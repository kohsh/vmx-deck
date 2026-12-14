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

## Two Images

The build links the same sources twice:

- `client.elf` runs from the start of flash, on a board without the
  bootloader. It is what releases ship and what the Renode e2e suite runs,
  until the deck moves onto the bootloader
  ([Bootloader Adoption Plan](../../docs/future_work/bootloader_adoption_plan.md)).
- `client_slot.elf` runs from the bootloader's app slot, linked by Embr's
  `embr_boot_app_link()` from the board's flash map
  (`src/bootloader/boards/<board>/flash_map.cmake`). With `EMBR_BOOT_TOOL`
  set to a host build's `embr_boot_tool`, the build also packs it into
  `client.embr`, signed with the test key (`VMXDECK_FIRMWARE_SIGNING_KEY` and
  `_KEY_ID` name another, as the release workflow does with the release key;
  see [Releasing](../../docs/topics/releasing.md#deck-firmware-the-release-key)).

## Inside

- `main.c` and `system_context.c`: the one global object tree
  (`gVmxDeckSystem`) and start-up.
- `tasks/`: the FreeRTOS tasks: protocol, input and display, and the health
  task that feeds the bootloader's watchdog while the other three check in,
  then confirms the image (`task_health.c`).
- `boards/stm32f411ce_blackpill/board_boot.c`: the app's side of the
  bootloader contract on this board (Embr's `embr::boot_app`): the flash map,
  and the fault hook that records a crash. Inert in the standalone image.
- `board.h` and `boards/stm32f411ce_blackpill/`: the board package
  (`vmxdeck::board`), the only place pins and peripherals are named.
- Built from [Client Core](../client_core/README.md),
  [Client Drivers](https://github.com/kohsh/embr/blob/main/src/drv/README.md),
  [Client HAL](https://github.com/kohsh/embr/blob/main/src/hal/README.md), [Client OS](https://github.com/kohsh/embr/blob/main/src/os/README.md)
  and the [Wire Protocol](../wire_protocol/README.md).

The UI renders into 320×24 strips sent to the screen by DMA.

## Building and Running

```console
cmake --preset firmware-debug && cmake --build --preset firmware-debug --parallel
```

[Hardware](../../docs/topics/hardware.md) covers wiring and flashing, and
[Emulation](../../docs/topics/emulation.md) runs it without hardware. API:
[`vmxdeck_client_firmware`](https://kohsh.github.io/vmx-deck/group__vmxdeck__client__firmware.html).
