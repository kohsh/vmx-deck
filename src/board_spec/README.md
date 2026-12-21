# Board Spec

**Component** (header only, host and firmware). The deck's display geometry, `<vmxdeck/board/spec.h>` (`include/`): the
GMT020-02 panel every board drives, and nothing else: no HAL, OS or driver
headers. That lets host programs size themselves from the panel without
depending on firmware code.

Used by the [Firmware](../client/README.md) and the [Front-Panel Simulator](../client_front_panel_sim/README.md).

API: [`vmxdeck_board_spec`](https://kohsh.github.io/vmx-deck/group__vmxdeck__board__spec.html).
