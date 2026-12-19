# Host Service

**Component** (C++20, host). `ClientHost`: serves hardware decks over serial, clients over TCP and
browsers over a WebSocket, several at once, each with its own session on the
shared mixer, and reports each source's and client's status. It decides who
must pair (network clients; not decks on USB or clients on this computer),
names each client by the device it paired as, and disconnects a device when
it is revoked. With a host key, every TCP and web client goes through a
`SecureHostTransport`, which requires encryption from network clients while
pairing is on. `PairingLink` makes the pairing link (which names the host
key's fingerprint) and its QR code (with
[QR Code generator](https://github.com/nayuki/QR-Code-generator)).

Decks report their firmware and bootloader versions and their board ID
(`CLIENT_INFO`), shown in each `ClientStatus` with the port and the USB
product and serial number; `boardName()` (`BoardCatalog.h`) names the board. `ClientHost::updateFirmware()` installs a package on a
deck: it pauses the serial source and runs `DeckFirmwareUpdate` (a thin VMX
Deck USB-identity wrapper over [Embr Boot](https://kohsh.github.io/embr/)'s
`DeviceUpdater`) on its own thread, reporting progress as
`FirmwareUpdateStatus`, then resumes the source.

Built on Embr Link (`embr::link_transport`, `embr::link_serial`, [pairing](https://github.com/kohsh/embr/blob/main/src/link/pairing/README.md) `embr::link_pairing`, and the [secure transports](https://github.com/kohsh/embr/blob/main/src/link/secure/README.md) `embr::link_secure`, with VMX Deck's [Secure Identity](../secure_identity/README.md)), Embr Boot's [Firmware Update](https://github.com/kohsh/embr/blob/main/src/boot/update/README.md) (`embr::boot_update`), [Web Service](../web_service/README.md), VMX's shared mixer and the [Server](../server/README.md)'s session library; used by `server` and [App Core](../app_core/README.md).

API: [`vmxdeck_host_service`](https://kohsh.github.io/vmx-deck/group__vmxdeck__host__service.html).
