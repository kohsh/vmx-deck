# Host Service

**Component** (C++20, host). `ClientHost`: serves hardware decks over serial, clients over TCP and
browsers over a WebSocket, several at once, each with its own session on the
shared mixer, and reports each source's and client's status.

Built on [Server Transport](../server_transport/README.md), [Web Service](../web_service/README.md), [Mixer Host](../mixer_host/README.md) and the [Server](../server/README.md)'s session library; used by `server` and [App Core](../app_core/README.md).

API: [`vmxdeck_host_service`](https://kohsh.github.io/vmx-deck/group__vmxdeck__host__service.html).
