# Bootloader Test Apps

**Containers** (C11, firmware executables `vmxdeck_test_app_<kind>`, with
`.bin`). Apps linked at `0x08010200` for the bootloader's slot, one per
behaviour the host simulator models: `good` (USB, confirms, answers `?`,
the 1200-baud touch), `nusb`, `hang` (stops feeding the watchdog),
`crsh` (a HardFault recorded in the mailbox) and `late` (confirms, then
crashes). Pack them with `embr_boot_tool pack` and the test key.

API: [`vmxdeck_bl_test_app`](https://kohsh.github.io/vmx-deck/group__vmxdeck__bl__test__app.html).
