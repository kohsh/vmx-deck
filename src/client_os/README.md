# Client OS

**Component** (C11, firmware). The RTOS abstraction, kept apart from the HAL: tasks, mutexes, semaphores
and queues behind opaque handles (`vmxDeckOsCreate()`). `VMXDECK_OS_BACKEND`
picks the implementation: `freertos/` (FreeRTOS-Kernel, kept private). Only
the interface (`vmxdeck::client_os_if`) is built for the host.

Used by [Client Drivers](../client_drivers/README.md) and the [Firmware](../client/README.md).

API: [`vmxdeck_client_os`](https://kohsh.github.io/vmx-deck/group__vmxdeck__client__os.html).
