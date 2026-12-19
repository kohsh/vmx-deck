# Web Client

**Container and component.** The web mixer: a touch page that turns a phone
or tablet on the same network into a volume remote, with every device and
app, its volume, mute and a live level meter.

![The web mixer](../../docs/web_mixer.png)

The page runs this repository's C client code compiled to WebAssembly
([Wire Protocol](../wire_protocol/README.md) and
[Client Core](../client_core/README.md), the same source as the firmware), so
the browser speaks the real wire protocol over a WebSocket and the host
serves it like any other client.

## Turning It On

In the app's settings, or with `server --web`:

```console
./build/host-debug/src/server/server --web                               # port 8080, on the local network
./build/host-debug/src/server/server --web 8181 --web-bind 127.0.0.1     # another port, this computer only
python3 vmxdeck.py --run web-mixer                                       # build and serve the mock mixer
```

The desktop apps serve it **by default** (`server` needs `--web`). A phone or tablet must pair before it can connect:
scan the QR code from the app's **Add Device** (or `server --pair`), or open
the page and enter the code. Or approve it on the host: while the page asks
for a code it is listed in the app's panel or flyout, with **Approve**. The browser keeps its token, so pairing happens
once per browser. Everything it sends goes through
Embr's [secure channel](https://github.com/kohsh/embr/blob/main/src/link/channel/README.md) (as VMX Deck's [Secure Identity](../secure_identity/README.md)), and the browser pins the host
key the pairing link names: it sends nothing to a host with another key.
See [Security](../../docs/topics/security.md).

## Building

`vmxdeck_web_client` (`vmxdeck::web_client`) is a small C API over Client
Core, [Wire Protocol](../wire_protocol/README.md) (on `embr::codec`), and
[Secure Identity](../secure_identity/README.md) (on `embr::link_channel`): feed
it bytes, tick it, take the bytes to send, read the devices and sessions, set
volume and mute. The `web` preset compiles it into a ~60 KB standalone
`vmxdeck_web_client.wasm` with no imports, and `page/` holds the page that
drives it. Host builds build and embed the `.wasm` themselves when Emscripten
is installed; a host built without it serves a page saying how to add it.

```console
cmake --preset web && cmake --build --preset web && ctest --preset web   # the C tests in WebAssembly, under Node
```

Served by [Web Service](../web_service/README.md) from
[Web Assets](../web_assets/README.md). API: [`vmxdeck_web_client`](https://kohsh.github.io/vmx-deck/group__vmxdeck__web__client.html).
