# Bootloader Platform

**Component** (C11, firmware). STM32F411 services for the bootloader and its
test apps: register-level flash programming and sector erase limited to the
app slot, the CRC unit, the watchdog, the knob button, option bytes, reset
causes and the jump to the app (`bl_chip.h`, `bl_flash.h`); clocks, a
1 ms tick and a USB CDC port with the 1200-baud touch on the deck's own HAL
and USB driver, with a bare-metal stand-in for the OS interface
(`bl_usb.h`). It links `-Os` copies of the HAL and USB driver, so the
client firmware's build is unchanged.

API: [`vmxdeck_bl_platform`](https://kohsh.github.io/vmx-deck/group__vmxdeck__bl__platform.html).
