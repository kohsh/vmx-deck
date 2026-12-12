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

1. On the host, choose **Add Device** in the app's settings (or run
   `server --pair`). It shows a six-digit code, valid for five minutes, and,
   while the web mixer serves, a QR code of the link
   `http://<this computer>:<port>/#pair=<code>`.
2. The client sends the code with a name for itself
   (`VMXDECK_MSG_PAIR`). The web mixer takes it from the link, or asks for it.
3. The host answers with a random 256-bit token (`VMXDECK_MSG_AUTH_RESULT`)
   and lists the device under **Paired Devices**. The web mixer keeps the
   token in the browser's storage; `server_test_client --pair` prints it for
   `--token`.
4. From then on the client presents its token (`VMXDECK_MSG_AUTH`) before
   `VMXDECK_MSG_CLIENT_HELLO`. **Revoke** forgets the device and disconnects
   it.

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

## What Is Not Covered Yet

Traffic is not encrypted. Someone who can watch the network can see volume
changes and copy a token as it is sent, so pair only on networks you trust,
such as your home Wi-Fi. Encrypting TCP and web traffic is planned.

Implemented by [Client Auth](../../src/client_auth/README.md) (codes and
tokens), [Server](../../src/server/README.md) (the session's check),
[Host Service](../../src/host_service/README.md) (who must pair, links and
QR codes) and [Web Service](../../src/web_service/README.md) (the web
checks). The messages are in [Wire Protocol](../../src/wire_protocol/README.md).
