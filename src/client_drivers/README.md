# Client Drivers

**Component** (C11, firmware (tested on the host)). One small library per peripheral: `vmxdeck::driver_led`, `driver_backlight`,
`driver_encoder`, `driver_st7789` (the screen), `driver_serial_uart` and
`driver_serial_usb` (the USB serial device). Each owns its HAL resources and
interrupt callbacks, and holds no global state: every call takes a device
pointer, and board values come from the board package.

Built on [Client HAL](../client_hal/README.md) and [Client OS](../client_os/README.md); used by the [Firmware](../client/README.md).

API: [`vmxdeck_client_drivers`](https://kohsh.github.io/vmx-deck/group__vmxdeck__client__drivers.html).
