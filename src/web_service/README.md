# Web Service

**Component** (C++20, host). `WebListener`: serves the web mixer page over HTTP and hands over each
WebSocket on `/ws` as an Embr Link `embr::link::ITransport` (`embr::link_transport`),
on [Crow](https://github.com/CrowCpp/Crow)
(header-only, on standalone Asio). `WebOriginPolicy` refuses WebSockets from
other web sites (by `Origin`) and through other names (by `Host`, against
DNS rebinding); every page is sent with a strict Content Security Policy and
no framing, and WebSocket messages are capped at 64 KiB. See
[Security](../../docs/topics/security.md).

Used by [Host Service](../host_service/README.md); serves the [Web Client](../web_client/README.md).

API: [`vmxdeck_web_service`](https://kohsh.github.io/vmx-deck/group__vmxdeck__web__service.html).
