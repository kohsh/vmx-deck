# Server Transport

**Component** (C++20, host). Byte streams for the host, on Asio, behind one interface (`ITransport`):
`SerialTransport` (Windows `COM*`, macOS `/dev/cu.*` and pseudo-terminals),
`SerialPortWatcher` (reports decks as they come and go), `TcpListener` (many
clients), `TcpServerTransport`, `TcpClientTransport`, and
`InMemoryTransport` for tests.

Used by [Host Service](../host_service/README.md) and the [Server Test Client](../server_test_client/README.md).

API: [`vmxdeck_server_transport`](https://kohsh.github.io/vmx-deck/group__vmxdeck__server__transport.html).
