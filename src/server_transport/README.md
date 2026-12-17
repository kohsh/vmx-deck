# Server Transport

**Component** (C++20, host). The secure channel's transports, around any
byte stream from [Embr Link](https://github.com/kohsh/embr/blob/main/src/link/README.md)
(`embr::link::ITransport`; the deck's TCP and serial transports, the port
watcher and the 1200-baud touch live there now).

`SecureHostTransport` and `SecureClientTransport` wrap a network transport in
the [Secure Channel](../secure_channel/README.md), so the session above still
sees plain wire frames. The host's end reads the client's first bytes: the
secure channel's magic starts encryption with the host key, anything else is
a plain client, which it drops when encryption is required. The client's end
reports itself connected only once the host has proved its (pinned) key.

They move to Embr with the secure channel and `client_auth` in the next
milestone of the [reuse extraction plan](../../docs/future_work/reuse_extraction_plan.md).

Used by [Host Service](../host_service/README.md) and the [Server Test Client](../server_test_client/README.md).

API: [`vmxdeck_server_transport`](https://kohsh.github.io/vmx-deck/group__vmxdeck__server__transport.html).
