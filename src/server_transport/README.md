# Server Transport

**Component** (C++20, host). Byte streams for the host, on Asio, behind one interface (`ITransport`):
`SerialTransport` (Windows `COM*`, macOS `/dev/cu.*` and pseudo-terminals),
`SerialPortWatcher` (reports decks as they come and go), `TcpListener` (many
clients), `TcpServerTransport`, `TcpClientTransport`, and
`InMemoryTransport` for tests.

`SerialTransport` claims its port for this process (an advisory lock, and
`TIOCEXCL` on real devices; Windows COM ports are already exclusive).
`touchSerialPort()` opens a deck's port at 1200 baud and closes it, which
restarts the deck into its bootloader; it leaves a port another program holds
alone and says so (`SerialTouchResult::Busy`).

`SecureHostTransport` and `SecureClientTransport` wrap a network transport in
the [Secure Channel](../secure_channel/README.md), so the session above still
sees plain wire frames. The host's end reads the client's first bytes: the
secure channel's magic starts encryption with the host key, anything else is
a plain client, which it drops when encryption is required. The client's end
reports itself connected only once the host has proved its (pinned) key.

Used by [Host Service](../host_service/README.md) and the [Server Test Client](../server_test_client/README.md).

API: [`vmxdeck_server_transport`](https://kohsh.github.io/vmx-deck/group__vmxdeck__server__transport.html).
