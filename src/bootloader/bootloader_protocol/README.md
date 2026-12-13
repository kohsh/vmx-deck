# Bootloader Protocol

**Component** (C11, host and firmware). The wire protocol between a host and
the bootloader, frozen at major version 1: COBS frames with a CRC-16
(`vmxDeckBlFrameEncode()`, `vmxDeckBlDecoder_t`), the commands (INFO,
BEGIN, WRITE, FINISH, STATUS, ABORT, REBOOT), status codes, the INFO record
and the bootloader's USB identity (`bl_usb_identity.h`).

Used by the [Bootloader Core](../bootloader_core/README.md) and
[Firmware Update](../firmware_update/README.md).

API: [`vmxdeck_bootloader_protocol`](https://kohsh.github.io/vmx-deck/group__vmxdeck__bootloader__protocol.html).
