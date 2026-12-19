# Wire Protocol

**Component** (C11, host, firmware and web). The binary protocol every client and host speaks, in one place so firmware,
server and test client can't drift apart: the message definitions and USB
identity (`vmx_serial_if.h`, `usb_identity.h`), COBS framing, CRC-16, and a
streaming frame decoder built on [Embr](https://kohsh.github.io/embr/)'s
`embr::codec` (`<embr/codec/frame.h>`), plus a little-endian codec. Volumes and
levels are UQ1.15 fixed point (`vmxDeckUq115_t`). Nothing allocates.

Network clients prove who they are before `VMXDECK_MSG_CLIENT_HELLO`:
`VMXDECK_MSG_PAIR` sends a pairing code (and the client's name),
`VMXDECK_MSG_AUTH` a token from an earlier pairing, and the host answers each
with `VMXDECK_MSG_AUTH_RESULT`. `VMXDECK_MSG_PAIR_REQUEST` sends only the name,
asking to be approved on the host; an approval arrives as
`VMXDECK_MSG_AUTH_RESULT` with a token. Until then it refuses other messages with
`VMXDECK_STATUS_ERR_UNAUTHORIZED`. See [Security](../../docs/topics/security.md).

A host that sets `VMXDECK_SERVER_CAP_CLIENT_INFO` in `VMXDECK_MSG_SERVER_HELLO`
gets `VMXDECK_MSG_CLIENT_INFO` back: the client's firmware and bootloader
versions and its capability bits, which the host apps use to offer a firmware
update. A client never sends it to a host that didn't ask, so hosts and decks
of either age still talk. A host that also sets
`VMXDECK_SERVER_CAP_CLIENT_BOARD` gets the long form, which adds the board ID
from the bootloader's info block, and gets `CLIENT_INFO` again whenever the
client's capabilities change (its image confirming itself on trial).

Used by everything that talks: the firmware, the web client, the host session library and the test client.

API: [`vmxdeck_wire_protocol`](https://kohsh.github.io/vmx-deck/group__vmxdeck__wire__protocol.html).
