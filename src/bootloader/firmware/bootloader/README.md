# Bootloader Firmware

**Container** (C11, firmware executable `vmxdeck_bootloader`, producing
`.bin`/`.hex` on STM32, `.bin`/`.hex`/`.uf2` on RP2350, or the merged
`vmxdeck_bootloader-full.bin` on ESP32). The
[Embr Boot Core](https://github.com/kohsh/embr/blob/main/src/boot/core/README.md)
wired to the selected board's Embr Boot port (`stm32f4`, `stm32g4`, `rp2350`,
or `espidf`) through its `vmxdeck::bootloader_bsp`:

- On bare-metal targets (STM32F411CE, STM32G474CE, RP2350 Pico 2 ARM &
  RISC-V), the bootloader decides at reset and jumps straight to the app slot;
  update mode runs from RAM (`bootloader.ld`) so flash erases never stall it.
  `VMXDECK_BL_DISPLAY` (ON by default) draws update progress on the ST7789
  screen via `embr::boot_port_<family>_display`, while OFF links
  `bl_screen_none.c` with no display code.
- On ESP-IDF targets (ESP32-P4-Pico, ESP32-S3 Feather), ESP-IDF's custom
  2nd-stage bootloader makes the boot decision and launches either `ota_0`
  (the app) or the `factory` update-mode app (`main_espidf.c`).

Every board trusts the test signing key (`tests/bootloader/keys`) in key slot
0 and the release signing key
(`src/bootloader/include/vmxdeck/bootloader/bl_keys.h`) in key slot 1.

API: [`vmxdeck_bl_firmware`](https://kohsh.github.io/vmx-deck/group__vmxdeck__bl__firmware.html).
