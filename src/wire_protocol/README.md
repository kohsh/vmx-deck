# Wire Protocol

**Component** (C11, host, firmware and web). The binary protocol every client and host speaks, in one place so firmware,
server and test client can't drift apart: the message definitions and USB
identity (`vmx_serial_if.h`, `usb_identity.h`), COBS framing, CRC-16, a
streaming frame decoder and a little-endian codec. Volumes and levels are
UQ1.15 fixed point (`vmxDeckUq115_t`). Nothing allocates.

Used by everything that talks: the firmware, the web client, the host session library and the test client.

API: [`vmxdeck_wire_protocol`](https://kohsh.github.io/vmx-deck/group__vmxdeck__wire__protocol.html).
