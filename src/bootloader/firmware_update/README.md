# Firmware Update

**Component** (C++20, host). What a host app needs to update a deck:
`Package` and `PackageBuilder` (`.vxfw` files, signing),
`BootloaderClient` (the protocol over any `ByteTransport`, with retries),
`Updater` (the whole flow: compatibility, consent, erase, resumable
upload, verify, reboot) and `StreamTransport` (a serial port or
`tcp:HOST:PORT`, and the 1200-baud touch). Meant to be reused by the host
apps once the bootloader is accepted.

Used by [fwtool](../fwtool/README.md).

API: [`vmxdeck_firmware_update`](https://kohsh.github.io/vmx-deck/group__vmxdeck__firmware__update.html).
