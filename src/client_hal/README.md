# Client HAL

**Component** (C11, firmware (host stub for tests)). The hardware abstraction layer: GPIO, SPI, PWM, quadrature timers, UART,
USB, the system clock and timebase, behind opaque handles
(`vmxDeckHal*Create()`). `VMXDECK_HAL_BACKEND` picks the implementation:
`stm32f4/` (STM32CubeF4, kept private) or `host/` for tests. No vendor
header is visible above it.

Used by [Client Drivers](../client_drivers/README.md) and the [Firmware](../client/README.md).

API: [`vmxdeck_client_hal`](https://kohsh.github.io/vmx-deck/group__vmxdeck__client__hal.html).
