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

SDL2 is fetched by CMake when it isn't installed. On Linux that needs X11's
headers (`libx11-dev` and `libxext-dev` on Debian and Ubuntu).

## Inside

`vmxdeck_client_front_panel_sim_core` (`vmxdeck::client_front_panel_sim`) is
the thin, SDL2-free VMX Deck panel specification (`DeckPanelSpec.h`): the
board's display size (`vmxdeck::board_spec`), the K1 (NAV) and K2 (VOL) knob
definitions, sidebar labels and scripted action validation. The Renode bridge,
layout (`computePanelLayout`), multi-knob input (`KnobController`), CLI
scripting (`PanelCli`), USB host link (`UsbHostLink`), firmware bench
(`FirmwareBench`), bench sidebar (`BenchSidebar`) and drop-in bench controller
(`BenchHost`) all come from Embr's 1:1
[digital twin](https://github.com/kohsh/embr/blob/main/docs/topics/digital_twins.md)
drop-ins ([`embr::sim_panel`](https://github.com/kohsh/embr/blob/main/src/sim/panel/README.md)
and [`embr::boot_bench`](https://github.com/kohsh/embr/blob/main/src/boot/bench/README.md)).
`vmxdeck_client_front_panel_sim_app` adds the SDL2 drawing and window loop
(`SdlDraw`, `DeckPanelRenderer`, `DeckPanelApp`), and the
`client_front_panel_sim` executable is a thin `main.cpp` on it, so that
`vmxdeck_front_panel_tests` can draw the panel and run the loop without a
display. API:
[`vmxdeck_client_front_panel_sim`](https://kohsh.github.io/vmx-deck/group__vmxdeck__client__front__panel__sim.html).
