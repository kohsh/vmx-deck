# Bootloader Board (Waveshare ESP32-P4-Pico)

**Component** (C11, host and firmware). The board's flash map for the
bootloader on [Embr Boot](https://github.com/kohsh/embr#readme)'s ESP-IDF
port: the boot decision runs in ESP-IDF's 2nd-stage bootloader (at `0x2000`),
update mode is the `factory` app (`0x20000`), and the app slot's header sits at
`0x8FE00` in front of the `ota_0` app partition (`0x90000`, 2 MB) that holds
its body ([`partitions.csv`](../esp32_common/partitions.csv)). The info block is the `bl_info`
partition (`0x17000`), the state sector `bl_state` (`0x18000`, 4-byte program
granule and stride), and the mailbox RTC memory (Embr's
`embr/boot/port/espidf/handoff.h`), for `vmxDeckBlBoardLayout()`.

The code is the ESP32 family's (`../esp32_common/`: `bl_board.c`, `bl_bsp.c`,
the headers, `partitions.csv` and the partitions' half of the flash map,
shared with the [Adafruit ESP32-S3 Feather](../esp32s3_feather/README.md)); this directory holds the
board's own values:

- `include/vmxdeck/bootloader_board/bl_board_params.h`: board ID `0xE5329401`,
  the 16 MB flash, the USB product ID, the update button (the VOL knob's
  switch, GPIO18, active low) and the crash instruction. `bl_bsp.c`'s
  `vmxDeckBlBsp()` and `embrBootEspidfConfigure()` (the test key in slot 0
  and the release key in slot 1) are compiled into both the 2nd-stage
  bootloader and update mode (`src/client/boards/esp32_common/family.cmake`).
- [`flash_map.cmake`](flash_map.cmake): RAM, the 2nd-stage bootloader's
  offset, the flash size and the board ID.
- [`sdkconfig.defaults`](sdkconfig.defaults): the 16 MB flash, chip rev v3.x,
  and no ESP-IDF console (UART0 carries the deck's serial link).

The bootloader has no screen on this board (no ESP display port in Embr Boot
yet).

API: [`vmxdeck_bootloader_board`](https://kohsh.github.io/vmx-deck/group__vmxdeck__bootloader__board.html).
