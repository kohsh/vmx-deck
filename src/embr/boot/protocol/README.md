# Embr Boot Protocol

**Component** (C11, host and firmware). The wire protocol between a host and
the bootloader, frozen at major version 1: COBS frames with a CRC-16
(`embrBootFrameEncode()`, `embrBootDecoder_t`), the commands (INFO,
BEGIN, WRITE, FINISH, STATUS, ABORT, REBOOT), status codes, the INFO record
and the bootloader's USB identity (`bl_usb_identity.h`).

Used by the [Embr Boot Core](../core/README.md) and
[Embr Boot Update](../update/README.md).

API: [`embr_boot_protocol`](https://kohsh.github.io/vmx-deck/group__embr__boot__protocol.html).
