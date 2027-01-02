# Server

**Container and component.** `server`, the host as a command-line program:
it holds the mixer (this computer's, or a mock) and serves hardware decks
over serial, clients over TCP and the web mixer over a WebSocket, several at
once, each in its own session. The desktop apps do the same with a UI; this
is for Linux, where it runs in the background, and for scripting and
development.

## Running It

```console
./build/host-debug/src/server/server                          # find decks on USB and serve this computer's mixer
./build/host-debug/src/server/server --list-ports             # the serial ports it sees, and how each scores
./build/host-debug/src/server/server --serial COM5            # one port (COM* on Windows, /dev/cu.* on macOS)
./build/host-debug/src/server/server --serial auto --tcp 9000 # decks and TCP clients together
./build/host-debug/src/server/server --tcp 9000 --mock-mixer  # animated mock devices and apps, on any platform
./build/host-debug/src/server/server --web                    # also serve the web mixer on port 8080
./build/host-debug/src/server/server --web --pair             # and show a pairing code and QR code for phones
./build/host-debug/src/server/server --update-firmware client.embr  # install firmware on the deck (or --serial PORT)
```

`-v` adds VMX's debug logs and `-q` silences diagnostics. TCP serves up to
`--max-clients` clients (8 by default). All clients share one mixer, so a
change made by one is seen by the others.

Auto-detection serves every deck plugged in and ignores debugger UARTs, and
decks can come and go. When the server stops, even by crashing, each deck
returns to **Waiting for Host** at once: the server says goodbye
(`VMXDECK_MSG_SERVER_GOODBYE`) when it can, the USB serial DTR line drops
when the port closes (the OS does this even after a crash), and a 500 ms
ping with an 1800 ms timeout catches anything else. A deck that never gets
the end of a snapshot, because bytes were lost, says hello again after a
second.

Clients on the network must pair before they connect (see
[Security](../../docs/topics/security.md)); clients on this computer and decks
on USB never need to. `--pair` keeps a pairing code, its link and a QR code
on the terminal, making a new one when it is used or expires.
`--pairing-file <path>` keeps paired clients across runs (in memory
otherwise), and `--no-pairing` lets any client in, for trusted networks only.
Network clients must also encrypt (Embr's
[secure channel](https://github.com/kohsh/embr/blob/main/src/link/channel/README.md)); `--host-key-file <path>` keeps
the host key, printed as `HOST KEY <fingerprint>`, across runs (a new one
every run otherwise, which makes clients pair again).

`--app-volumes-file <path>` makes the mixer remember each app's volume in that
file and set it again when the app next plays (VMX's volume memory, which only
macOS needs: Windows and Linux remember app volumes themselves); off without it.

## On Linux

```console
./server --install                                     # with the defaults below
./server --install --max-volume 150 --web --pair       # with options of your own
vmxdeck-server --uninstall
```

`--install` copies the program to `~/.local/share/vmxdeck`, links it as
`~/.local/bin/vmxdeck-server`, and starts it as a systemd user service, now and
at every login. The other options given become the service's. Without `--web`,
`--tcp` or `--serial` it finds decks on USB and serves the web mixer to this
computer only, at <http://127.0.0.1:8080>. Run it again to change options or to
update.

It then offers to add a udev rule, which needs the administrator password. On
many systems only administrators may open serial ports; the rule lets the
logged-in user open decks, recognised by name. Without it, the server says
which deck it may not open. `--uninstall` removes everything, pairings included.

The mixer is [VMX's Linux backend](https://github.com/kohsh/vmx/blob/main/docs/linux-architecture.md),
for PipeWire and PulseAudio. It uses the system's libpulse (`libpulse0`,
`pulseaudio-libs`), and says so if that is missing. If the sound server isn't
running yet, the server starts with an empty mixer and waits.

**Above 100 %.** Linux can amplify. `--max-volume 150` lets decks go there, for
all of them. The knob stops at 100 % until it has rested for 0.3 seconds. A
volume that another program raised shows as it is, also without the option; then
it can only be turned down, to 100 % at once. The web mixer shows such volumes,
but its slider ends at 100 %.

## Inside

`server/main.cpp` parses options and runs
[Host Service](../host_service/README.md) (which handles serial, TCP, web
mixer via [Web Assets](../web_assets/README.md), and `--update-firmware` via
Embr Boot's `embr::boot_update`). This folder's library, `vmxdeck_server_core`
(`vmxdeck::server_core`), is the session side shared with the apps:
`vmxdeck::server::VmxBridge` adapts a VMX mixer (`vmx::core`) to the
protocol, and `vmxdeck::server::ServerSession` is one client's protocol state
machine over Embr Link's `embr::link_transport`, checking a network client's
token or pairing code with Embr's [pairing store](https://github.com/kohsh/embr/blob/main/src/link/pairing/README.md)
(`embr::link_pairing`) before letting the client in. `vmxdeck_server_app` also
links Embr Link's `embr::link_serial` for `--list-ports` (`PortListing.h`) and
`--update-firmware` (`FirmwareUpdateCommand.h`), both of which accept optional
discovery, transport, and output-stream hooks (defaulting to the real serial
ports, transport, and standard streams) so host tests can drive them against
Embr's simulated board. API: [`vmxdeck_server`](https://kohsh.github.io/vmx-deck/group__vmxdeck__server.html).
