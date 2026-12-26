# Security

VMX Deck serves the computer's mixer to clients: decks on USB, programs over
TCP, and browsers through the web mixer. A client can change any app's
volume, so the host decides who may connect.

## What Is Trusted

| Client | Reaches the host through | Must pair? |
| :-- | :-- | :-- |
| A deck on USB | A serial port | No: plugging it in is the consent |
| A program or browser on this computer | Loopback (`127.0.0.1`, `::1`) | No: it already runs as you |
| A phone, tablet or computer on the network | TCP or the web mixer | **Yes** |

Pairing is on by default. **Require pairing** in the apps' settings (or
`server --no-pairing`) turns it off, for trusted networks only.

## Pairing

1. On the host, choose **Add Device** in the menu bar panel, the tray
   flyout or the app's settings (or run
   `server --pair`). It shows a six-digit code, valid for five minutes, and,
   while the web mixer serves, a QR code of the link
   `http://<this computer>:<port>/#pair=<code>&key=<host key fingerprint>`.
2. The client sends the code with a name for itself
   (`VMXDECK_MSG_PAIR`). The web mixer takes it from the link, or asks for it.
3. The host answers with a random 256-bit token (`VMXDECK_MSG_AUTH_RESULT`)
   and lists the device under **Paired Devices**. The web mixer keeps the
   token in the browser's storage; `server_test_client --pair` prints it for
   `--token`.
4. From then on the client presents its token (`VMXDECK_MSG_AUTH`) before
   `VMXDECK_MSG_CLIENT_HELLO`. **Revoke** forgets the device and disconnects
   it.

### Approving Without a Code

A client that is not paired can instead ask to be approved
(`VMXDECK_MSG_PAIR_REQUEST`, with its name); the web mixer does this whenever
it shows its pairing prompt. The menu bar panel and the tray flyout list it as
"*name* wants to pair", with its address, and **Approve** pairs it under that
name: the host sends it a token (`VMXDECK_MSG_AUTH_RESULT`) and lets it in,
as a code would. Nothing is approved without someone at the host choosing
**Approve**, within the two minutes the client may wait. The name is the
client's own claim, so check the address too before approving. The channel
is still encrypted to the host's key, but a client that asked this way has
not checked the key against a QR code, so it trusts the first host it
reached.

Until a network client authenticates, the host answers every other message
with `VMXDECK_STATUS_ERR_UNAUTHORIZED`, and the client shows its pairing
prompt. Each code is used once and cancelled after five wrong guesses, so
guessing one is a one-in-200,000 chance. A client that sends five wrong
tokens or codes, or has not authenticated two minutes after connecting, is
disconnected.

The host stores only each token's SHA-256 hash, in a file only you can read:

| App | Paired devices file |
| :-- | :-- |
| macOS | `~/Library/Application Support/VMX Deck/paired-clients.txt` |
| Windows | `%LOCALAPPDATA%\VMX Deck\paired-clients.txt` |
| `server` | `--pairing-file`, else memory only |

## The Web Mixer

The web mixer is a page on the local network, so it also guards against
other web pages in the same browser:

- **Origin and Host checks.** A WebSocket is accepted only if its `Host` is
  an IP address, `localhost`, a `.local` name or a one-word name, and its
  `Origin` (when sent) matches the `Host`. A web site cannot reach the host
  through a browser, even with DNS rebinding.
- **Headers.** The page is sent with a strict `Content-Security-Policy`,
  `X-Frame-Options: DENY` (no framing), `nosniff` and `no-referrer`.
- **Limits.** WebSocket messages are capped at 64 KiB, and the number of
  clients at once at **Clients at once** (8).

On Linux, `server --install` serves the web mixer to this computer only, unless it is
given `--web` or other options. Its udev rule lets the logged-in user open serial ports
of devices named as decks, and nobody else.

## Encryption

Network clients talk to the host through
Embr's [secure channel](https://github.com/kohsh/embr/blob/main/src/link/channel/README.md): an X25519 key agreement
with the host's long-term **host key**, then XChaCha20-Poly1305 records. The
pairing code, the token and every volume change travel encrypted, and an
altered or replayed record ends the connection.

- **Who must encrypt.** While pairing is required, the host drops a network
  client that does not start the secure channel. Clients on this computer
  may still speak plain frames; USB decks always do. With pairing off, plain
  network clients are let in too.
- **Pinning the host.** The pairing link carries the host key's fingerprint
  (`#pair=<code>&key=<fingerprint>`), and the web mixer keeps it with its
  token. From then on it sends nothing, not even its token, to a host with
  another key, and says so. `server_test_client --host-key` pins the same
  way; `server` prints the fingerprint as `HOST KEY`.
- **The host key** lives beside the paired devices file, readable only by
  you. Deleting it makes a new one, and every client must pair again.

| App | Host key file |
| :-- | :-- |
| macOS | `~/Library/Application Support/VMX Deck/host-key.txt` |
| Windows | `%LOCALAPPDATA%\VMX Deck\host-key.txt` |
| `server` | `--host-key-file`, else a new key every run |

## What Is Not Covered

- **The page itself.** The web mixer's page and script come over plain
  HTTP, because browsers trust no certificate a host on your network could
  have. Someone who controls your network as you first open the page could
  serve a changed page. A page pinned to the host key detects a changed host
  later, and passive listeners see nothing useful, but pair on a network you
  trust.
- **This computer.** Anything running as you can read the token and key
  files, and clients on loopback are trusted.

Implemented by Embr Link's [channel](https://github.com/kohsh/embr/blob/main/src/link/channel/README.md)
(encryption), [pairing](https://github.com/kohsh/embr/blob/main/src/link/pairing/README.md) (codes, tokens
and the host key) and [secure transports](https://github.com/kohsh/embr/blob/main/src/link/secure/README.md)
(the encrypting transports), with VMX Deck's
[Secure Identity](../../src/secure_identity/README.md) (its channel magic,
key label and file names), [Server](../../src/server/README.md) (the
session's check),
[Host Service](../../src/host_service/README.md) (who must pair, links and
QR codes) and [Web Service](../../src/web_service/README.md) (the web
checks). The messages are in [Wire Protocol](../../src/wire_protocol/README.md).
