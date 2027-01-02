# Server Test Client

**Container and component.** `server_test_client`, a terminal client that
stands in for a hardware deck: it mirrors the host's devices and apps, sends
the same commands, and shows the protocol as it happens.

![The server and the test client](../../docs/demo.gif)

## Running It

```console
./build/host-debug/src/server/server --tcp 9000 --mock-mixer        # terminal 1
./build/host-debug/src/server_test_client/server_test_client       # terminal 2
python3 vmxdeck.py --run paired-tcp-mock                            # or both at once
```

`--log-peaks` also logs the level batches. A host that requires pairing (a
client from another computer) needs `--pair <code>` the first time, which
logs the token to pass as `--token <hex>` afterwards. TCP is encrypted (Embr's
[secure channel](https://github.com/kohsh/embr/blob/main/src/link/channel/README.md), as VMX Deck's [Secure Identity](../secure_identity/README.md)) unless `--plain`;
`--host-key <fingerprint>` (the server's `HOST KEY` line) refuses any other
host, and the link-up line shows the host's key either way. Over a serial link instead, with a
pair of pseudo-terminals from `socat -d -d pty,raw,echo=0 pty,raw,echo=0`:

```console
./build/host-debug/src/server/server --serial /dev/ttysAAA --baud 115200
./build/host-debug/src/server_test_client/server_test_client --serial /dev/ttysBBB --baud 115200
```

`--headless` prints events as lines and reads commands from stdin, for
scripts and the integration tests: `list`, `stats`, `snapshot`,
`rehandshake`, `ping`, `set-dev-vol <h> <0..1>`, `set-dev-mute <h> <0|1>`,
`set-sess-vol <h> <0..1>`, `set-sess-mute <h> <0|1>`, `set-peak <ms>`,
`disconnect`, `reconnect`, `quit`.

| Key | Action |
| :-- | :-- |
| `↑`/`↓` (`k`/`j`) | Select a device or app |
| `←`/`→` (`-`/`+`) | Volume ±5% (`[`/`]` for ±1%) |
| `m`, `Space` | Mute |
| `r` | Ask for a full snapshot |
| `h` | Act as if the deck rebooted (a new hello) |
| `p` | Ping, and update the round-trip time |
| `t` | Cycle the level rate: 50, 125, 250, 500 ms, off |
| `c` | Drop and reconnect (TCP) |
| `l` | Pause the log |
| `q`, `Esc` | Quit |

## Inside

`vmxdeck_server_test_client_core` (`vmxdeck::server_test_client`) is the
client's protocol state machine and mirror, without the terminal UI:
`ClientModel` and its `ClientSnapshot` over Embr Link's `embr::link_transport`.
The unit tests use it too. The program (`vmxdeck_server_test_client_app`) adds
Embr Link's `embr::link_secure` and `embr::link_serial` transports, the FTXUI
interface (`runInteractive()`), offscreen frame rendering and scripted driver
entry points (`renderInteractiveText()`, `dispatchInteractiveInput()`,
`runInteractiveOffscreen()`) used by `InteractiveViewTest` (snapshots in
`tests/unit/snapshots/`, regenerated with `VMXDECK_UPDATE_SNAPSHOTS=1`), and
the headless mode (`runHeadless()`). API: [`vmxdeck_server_test_client`](https://kohsh.github.io/vmx-deck/group__vmxdeck__server__test__client.html).
