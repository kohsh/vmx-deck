/**
 * @file client/main.c
 * @ingroup vmxdeck_client_firmware
 * @brief Embedded audio-mixer controller entry point (zero MCU or RTOS
 *        headers).
 *
 * Instantiates the single global object tree (`gVmxDeckSystem`), initializes
 * hardware and OS primitives through `embr::hal_backend` and `embr::os_freertos`
 * factories, spawns the three decoupled tasks (`task_protocol`, `task_input`,
 * `task_display`) and the health task that feeds the bootloader's watchdog
 * (`task_health`), and starts the OS scheduler.
 */

/* ==== Application Includes ================================================ */
#include "board.h"
#include "system_context.h"
#include "tasks/task_display.h"
#include "tasks/task_health.h"
#include "tasks/task_input.h"
#include "tasks/task_protocol.h"

/* ==== Global Variables ==================================================== */

vmxDeckSystem_t gVmxDeckSystem = {0};

/* ==== Public Function Implementations ===================================== */

int
main
(
    void
)
{
    const vmxDeckBoardConfig_t    *pBoard     = vmxDeckBoardGetConfig();
    const vmxDeckBoardIrqTargets_t irqTargets = {
        .pTimebase   = &gVmxDeckSystem.timebase,
        .pSerialUart = &gVmxDeckSystem.devices.serialUart,
        .pDisplay    = &gVmxDeckSystem.devices.display,
        .pSerialUsb  = &gVmxDeckSystem.devices.serialUsb,
    };
    vmxDeckBoardBindIrqTargets(&irqTargets);
    embrHalTimebaseBind(&gVmxDeckSystem.timebase, &pBoard->timebase);

    if (!embrHalSystemInit())
    {
        embrHalSystemHalt();
    }
    (void)vmxDeckBoardBootInit(&gVmxDeckSystem.boot, VMXDECK_BOOT_TASK_COUNT);

    if (!vmxDeckSystemInitPreScheduler(&gVmxDeckSystem))
    {
        vmxDeckSystemFatalHalt(
            &gVmxDeckSystem,
            "\r\n[VMX Deck][FATAL] System pre-scheduler init failed"
        );
    }

    gVmxDeckSystem.os.pProtocolTask = embrOsTaskCreate(
        &gVmxDeckSystem.os.api, vmxDeckTaskProtocol, "proto",
        VMXDECK_PROTO_TASK_STACK_WORDS, &gVmxDeckSystem,
        VMXDECK_PROTO_TASK_PRIORITY
    );
    gVmxDeckSystem.os.pInputTask = embrOsTaskCreate(
        &gVmxDeckSystem.os.api, vmxDeckTaskInput, "input",
        VMXDECK_INPUT_TASK_STACK_WORDS, &gVmxDeckSystem,
        VMXDECK_INPUT_TASK_PRIORITY
    );
    gVmxDeckSystem.os.pDisplayTask = embrOsTaskCreate(
        &gVmxDeckSystem.os.api, vmxDeckTaskDisplay, "display",
        EMBR_DRV_DISPLAY_TASK_STACK_WORDS, &gVmxDeckSystem,
        EMBR_DRV_DISPLAY_TASK_PRIORITY
    );
    gVmxDeckSystem.os.pHealthTask = embrOsTaskCreate(
        &gVmxDeckSystem.os.api, vmxDeckTaskHealth, "health",
        VMXDECK_HEALTH_TASK_STACK_WORDS, &gVmxDeckSystem,
        VMXDECK_HEALTH_TASK_PRIORITY
    );

    if (gVmxDeckSystem.os.pProtocolTask == NULL ||
        gVmxDeckSystem.os.pInputTask == NULL ||
        gVmxDeckSystem.os.pDisplayTask == NULL ||
        gVmxDeckSystem.os.pHealthTask == NULL)
    {
        vmxDeckSystemFatalHalt(
            &gVmxDeckSystem, "\r\n[VMX Deck][FATAL] OS task creation failed"
        );
    }

    embrOsStartScheduler(&gVmxDeckSystem.os.api);

    vmxDeckSystemFatalHalt(
        &gVmxDeckSystem, "\r\n[VMX Deck][FATAL] Scheduler returned"
    );
    return 0;
}
