# Bootloader Firmware

**Container** (C11, firmware executable `vmxdeck_bootloader`, with
`.bin` and `.hex`). The [Embr Boot Core](../../../embr/boot/core/README.md)
wired to the [Bootloader Platform](../platform/README.md) for flash sectors
0-2. It decides at the reset clock and jumps to the app from there; update
mode starts the clocks and USB. All code but the reset handler runs from
RAM (`bootloader.ld`), so erases never stall it. The link fails above the
plan's 44 KB gate; the test signing key (`tests/bootloader/keys`) is
trusted in key slot 0.

API: [`vmxdeck_bl_firmware`](https://kohsh.github.io/vmx-deck/group__vmxdeck__bl__firmware.html).
