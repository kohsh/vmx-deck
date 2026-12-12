# Wire Protocol

**Component** (C11, host, firmware and web). The binary protocol every client and host speaks, in one place so firmware,
server and test client can't drift apart: the message definitions and USB
identity (`vmx_serial_if.h`, `usb_identity.h`), COBS framing, CRC-16, a
streaming frame decoder and a little-endian codec. Volumes and levels are
UQ1.15 fixed point (`vmxDeckUq115_t`). Nothing allocates.

Network clients prove who they are before `VMXDECK_MSG_CLIENT_HELLO`:
`VMXDECK_MSG_PAIR` sends a pairing code (and the client's name),
`VMXDECK_MSG_AUTH` a token from an earlier pairing, and the host answers each
with `VMXDECK_MSG_AUTH_RESULT`. `VMXDECK_MSG_PAIR_REQUEST` sends only the name,
asking to be approved on the host; an approval arrives as
`VMXDECK_MSG_AUTH_RESULT` with a token. Until then it refuses other messages with
`VMXDECK_STATUS_ERR_UNAUTHORIZED`. See [Security](../../docs/topics/security.md).

Used by everything that talks: the firmware, the web client, the host session library and the test client.

API: [`vmxdeck_wire_protocol`](https://kohsh.github.io/vmx-deck/group__vmxdeck__wire__protocol.html).
