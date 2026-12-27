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

/* ==== Static Variables ==================================================== */

EMBR_OS_STACK(s_protocolStack, VMXDECK_PROTO_TASK_STACK_BYTES);
EMBR_OS_STACK(s_inputStack, VMXDECK_INPUT_TASK_STACK_BYTES);
EMBR_OS_STACK(s_displayStack, EMBR_DRV_DISPLAY_TASK_STACK_BYTES);
EMBR_OS_STACK(s_healthStack, VMXDECK_HEALTH_TASK_STACK_BYTES);

/* ==== Forward Declarations ================================================ */

static bool s_startTasks(void);
static bool s_startTask(
    embrOsTaskObj_t  *pTask,
    const char       *pName,
    embrOsTaskEntry_t entry,
    uint8_t           priority,
    uint8_t          *pStack,
    size_t            stackBytes
);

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

    if (!s_startTasks())
    {
        vmxDeckSystemFatalHalt(
            &gVmxDeckSystem, "\r\n[VMX Deck][FATAL] A task didn't start"
        );
    }

    if (embrOsKernelRun() == EMBR_OS_OK)
    {
        return 0; // It ran already: ESP-IDF's, one of whose tasks this is
    }

    vmxDeckSystemFatalHalt(
        &gVmxDeckSystem, "\r\n[VMX Deck][FATAL] Scheduler returned"
    );
    return 0;
}

/* ==== Static Function Implementations ===================================== */

static bool
s_startTasks
(
    void
)
{
    vmxDeckSystemOs_t *pOs = &gVmxDeckSystem.os;
    return s_startTask(
               &pOs->protocolTask, "proto", vmxDeckTaskProtocol,
               VMXDECK_PROTO_TASK_PRIORITY, s_protocolStack,
               sizeof s_protocolStack
           ) &&
           s_startTask(
               &pOs->inputTask, "input", vmxDeckTaskInput,
               VMXDECK_INPUT_TASK_PRIORITY, s_inputStack, sizeof s_inputStack
           ) &&
           s_startTask(
               &pOs->displayTask, "display", vmxDeckTaskDisplay,
               EMBR_DRV_DISPLAY_TASK_PRIORITY, s_displayStack,
               sizeof s_displayStack
           ) &&
           s_startTask(
               &pOs->healthTask, "health", vmxDeckTaskHealth,
               VMXDECK_HEALTH_TASK_PRIORITY, s_healthStack, sizeof s_healthStack
           );
}

static bool
s_startTask
(
    embrOsTaskObj_t  *pTask,
    const char       *pName,
    embrOsTaskEntry_t entry,
    uint8_t           priority,
    uint8_t          *pStack,
    size_t            stackBytes
)
{
    const embrOsTaskConfig_t config = {
        .pName    = pName,
        .entry    = entry,
        .pArg     = &gVmxDeckSystem,
        .priority = priority,
    };
    return embrOsTaskStart(pTask, &config, pStack, stackBytes) == EMBR_OS_OK;
}
