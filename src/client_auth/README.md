# Client Auth

**Component** (C++20, host). Who may connect from the network. A
`PairingStore` hands out short-lived six-digit pairing codes, turns a correct
code into a paired device with a random 256-bit access token, and checks that
token each time the device connects again. The host keeps only each token's
SHA-256 hash, so the file it saves cannot be used to connect.

- **Codes:** one at a time, valid for 5 minutes, used up by a pairing;
  five wrong guesses cancel the code.
- **Tokens:** 32 bytes from the operating system's random generator
  (`getentropy`, `BCryptGenRandom`), compared in constant time.
- **Devices:** up to 64; pairing another drops the one seen least recently.
  Revoking one makes its token stop working at once.
- **File:** plain text, written atomically with owner-only permissions:
  a `vmxdeck-pairing 1` header, then one device per line
  (`id`, token hash, paired and last-seen times, name).

`HostKey` is the host's long-term key for the
[Secure Channel](../secure_channel/README.md): made from the random generator
the first time and kept in its own owner-only file
(`vmxdeck-host-key 1 <secret, hex>`), so paired clients recognise the host
after a restart. A damaged key file is reported and never overwritten.
`Hex` writes and reads the hex text both files use.

Used by the session library in [Server](../server/README.md), which checks
`VMXDECK_MSG_AUTH` and `VMXDECK_MSG_PAIR` (and pairs approved clients with
`approve()`), and by
[Host Service](../host_service/README.md) and [App Core](../app_core/README.md),
which own the store and show codes. [Security](../../docs/topics/security.md)
explains the whole scheme.

API: [`vmxdeck_client_auth`](https://kohsh.github.io/vmx-deck/group__vmxdeck__client__auth.html).
