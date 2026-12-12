# Secure Channel

**Component** (C11, host and web). The encryption between the host and its
network clients: TCP programs and the web mixer. The client and the host
each make a one-time X25519 key, and the host also proves it holds its
long-term **host key**. Both ends derive one key per direction from the two
key agreements and the whole handshake (keyed BLAKE2b), then send
everything in XChaCha20-Poly1305 records. The wire protocol's frames run
unchanged inside the records.

- **Handshake:** the client sends `vmxDeckSecureMagic` (two zero bytes, never
  the start of a plain frame, then `VXSC01`) and its one-time key; the host
  answers with its one-time key and its host key. No more round trips.
- **Records:** a 2-byte length, a 16-byte tag, then up to 1024 bytes of
  ciphertext. Each direction counts its records, so one altered, replayed,
  dropped or reordered record fails the channel for good.
- **Pinning:** a client compares the host key's fingerprint (16 bytes of
  BLAKE2b, 32 hex digits) with the one it expects, and sends nothing to
  another host.
- **Forward secrecy:** the one-time keys are erased after the handshake,
  so recorded traffic stays secret even if the host key leaks later.

The code does no allocation and reads no clock or random generator: callers
pass 32 random bytes in. The primitives come from
[Monocypher](https://monocypher.org) 4.0.2 (one C file, BSD-2-Clause or
CC0), fetched at configure time.

Used by [Server Transport](../server_transport/README.md) (the secure host
and client transports), [Client Auth](../client_auth/README.md) (the host
key) and [Web Client](../web_client/README.md) (the browser's end).
[Security](../../docs/topics/security.md) explains the whole scheme.

API: [`vmxdeck_secure_channel`](https://kohsh.github.io/vmx-deck/group__vmxdeck__secure__channel.html).
