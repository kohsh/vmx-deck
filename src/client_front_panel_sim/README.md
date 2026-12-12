# Front-Panel Simulator

**Container and component.** `client_front_panel_sim`, the emulated deck's
screen and knobs: an SDL2 window that shows the screen Renode's emulated
chip draws, its backlight and LED, and turns mouse and keyboard input into
knob turns and presses. [Emulation](../../docs/topics/emulation.md) shows it
running and lists its controls.

SDL2 is fetched by CMake when it isn't installed.

## Inside

`vmxdeck_client_front_panel_sim_core` (`vmxdeck::client_front_panel_sim`) is
the testable part, without SDL2: `FrameStreamParser` reads the frame stream
from Renode's front-panel model, `FrontPanelInputController` turns input into
knob events, and `RenodeBridgeClient` is the threaded connection to Renode.
The window sizes itself from the [Board Spec](../board_spec/README.md). API:
[`vmxdeck_client_front_panel_sim`](https://kohsh.github.io/vmx-deck/group__vmxdeck__client__front__panel__sim.html).
