# Web Service

**Component** (C++20, host). `WebListener`: serves the web mixer page over HTTP and hands over each
WebSocket on `/ws` as an `ITransport`, on [Crow](https://github.com/CrowCpp/Crow)
(header-only, on standalone Asio).

Used by [Host Service](../host_service/README.md); serves the [Web Client](../web_client/README.md).

API: [`vmxdeck_web_service`](https://kohsh.github.io/vmx-deck/group__vmxdeck__web__service.html).
