# Bootloader Firmware

**Container** (C11, firmware executable `vmxdeck_bootloader`, with
`.bin` and `.hex`). The [Embr Boot Core](https://github.com/kohsh/embr/blob/main/src/boot/core/README.md)
wired to [Embr Boot's STM32F4 port](https://github.com/kohsh/embr/blob/main/src/boot/port/stm32f4/README.md)
through the Black Pill's BSP, for flash sectors 0-2. It decides at the reset clock and jumps to the app from there; update
mode starts the clocks and USB. All code but the reset handler runs from
RAM (`bootloader.ld`), so erases never stall it. The link fails above the
plan's 44 KB gate; the test signing key (`tests/bootloader/keys`) is trusted in
key slot 0 and the release signing key (`src/bootloader/include/vmxdeck/bootloader/bl_keys.h`,
shared with ESP-IDF's 2nd-stage bootloader on the ESP32 boards) is
trusted in key slot 1.

`VMXDECK_BL_DISPLAY` (ON) chooses the screen: `bl_screen.c` draws the
deck's status on its LCD through `embr::boot_port_stm32f4_display`, and
`bl_screen_none.c` (OFF) does nothing and links no display code: 26.1 KB
of flash with the screen, 22.9 KB without, in a release build.

API: [`vmxdeck_bl_firmware`](https://kohsh.github.io/vmx-deck/group__vmxdeck__bl__firmware.html).
