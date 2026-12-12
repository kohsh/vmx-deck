# Client Core

**Component** (C11, firmware and web). Everything a client does apart from its hardware: a mirror of the host's
devices and apps (`vmxDeckClientState_t`), the protocol engine
(`vmxDeckClientProto_t`: handshake, snapshots and updates, volume coalescing
and the echo hold), the five-screen input controller (`vmxDeckClientApp_t`)
and the 320×240 renderer (`vmxDeckUiRender()`), which draws in 24-row strips
so no full framebuffer is needed.

Used by the [Firmware](../client/README.md) and the [Web Client](../web_client/README.md); built on the [Wire Protocol](../wire_protocol/README.md).

API: [`vmxdeck_client_core`](https://kohsh.github.io/vmx-deck/group__vmxdeck__client__core.html).
