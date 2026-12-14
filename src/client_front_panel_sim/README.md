# Front-Panel Simulator

**Container and component.** `client_front_panel_sim`, the emulated deck's
screen and knobs: an SDL2 window that shows the screen Renode's emulated
chip draws, its backlight and LED, and turns mouse and keyboard input into
knob turns and presses. With the deck on USB-C (`--usb-port`), a sidebar of
host controls puts the emulated computer to sleep and wakes it, resets and
power-cycles the board, and updates its firmware through the
[bootloader](../../src/bootloader/README.md), with faults part way through.
[Emulation](../../docs/topics/emulation.md) shows it running and lists its
controls.

SDL2 is fetched by CMake when it isn't installed.

## Inside

`vmxdeck_client_front_panel_sim_core` (`vmxdeck::client_front_panel_sim`) is
the testable part, without SDL2: `FrameStreamParser` reads the frame stream
from Renode's front-panel model, `FrontPanelInputController` turns input into
knob events, `RenodeBridgeClient` is the threaded connection to Renode, and
`UsbHostLink` drives the emulated computer's command port (sleep, wake,
the serial port, touch, reset and power), `FirmwareBench` runs the
[firmware updater](https://github.com/kohsh/embr/blob/main/src/boot/update/README.md) and its faults
on a worker thread, `FaultyTransport` injects the faults on the wire, and
`HostSidebar` lays out the sidebar and turns clicks into actions.
The window sizes itself from the [Board Spec](../board_spec/README.md). API:
[`vmxdeck_client_front_panel_sim`](https://kohsh.github.io/vmx-deck/group__vmxdeck__client__front__panel__sim.html).
