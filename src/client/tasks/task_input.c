/**
 * @file task_input.c
 * @ingroup vmxdeck_client_firmware
 * @brief `InputTask` implementation (zero globals, zero MCU/RTOS vendor
 *        headers).
 */

/* ==== Application Includes ================================================ */
#include "task_input.h"
#include "system_context.h"

/* ==== Standard Library Includes =========================================== */
#include <stddef.h>
#include <stdint.h>

/* ==== Forward Declarations ================================================ */

static void
s_sendInputEvent(vmxDeckSystem_t *pSys, const vmxDeckInputEvent_t *pEv);
static void s_dispatchEncoderEvents(
    vmxDeckSystem_t             *pSys,
    const embrDrvEncoderEvent_t *pEvents,
    size_t                       count,
    vmxDeckInputEventKind_t      rotateKind,
    vmxDeckInputEventKind_t      shortPressKind,
    vmxDeckInputEventKind_t      longPressKind
);

/* ==== Public Function Implementations ===================================== */

void
vmxDeckTaskInput
(
    void *pArg
)
{
    vmxDeckSystem_t      *pSys   = (vmxDeckSystem_t *)pArg;
    uint64_t              nextMs = embrOsNowMs64();
    embrDrvEncoderEvent_t events[4];

    for (;;)
    {
        (void)embrOsSleepUntilNext(&nextMs, VMXDECK_INPUT_POLL_PERIOD_MS);
        embrBootAppCheckIn(&pSys->boot, VMXDECK_BOOT_TASK_INPUT);

        size_t navCount = embrDrvEncoderPoll(
            &pSys->devices.encNav, VMXDECK_INPUT_POLL_PERIOD_MS, events, 4U
        );
        s_dispatchEncoderEvents(
            pSys, events, navCount, VMXDECK_INPUT_NAV_DELTA,
            VMXDECK_INPUT_MODE_PRESS, VMXDECK_INPUT_MODE_LONG_PRESS
        );

        size_t volCount = embrDrvEncoderPoll(
            &pSys->devices.encVol, VMXDECK_INPUT_POLL_PERIOD_MS, events, 4U
        );
        s_dispatchEncoderEvents(
            pSys, events, volCount, VMXDECK_INPUT_VOL_DELTA,
            VMXDECK_INPUT_MUTE_PRESS, VMXDECK_INPUT_NONE
        );
    }
}

/* ==== Static Function Implementations ===================================== */

static void
s_sendInputEvent
(
    vmxDeckSystem_t           *pSys,
    const vmxDeckInputEvent_t *pEv
)
{
    if (pEv->kind == VMXDECK_INPUT_NONE)
    {
        return;
    }
    const vmxDeckTimedInput_t timed = {.event = *pEv, .atMs = embrOsNowMs()};
    if (vmxDeckInputQueueSend(&pSys->os.inputQueue, &timed, EMBR_OS_NO_WAIT) ==
        EMBR_OS_OK)
    {
        (void)embrOsTaskSignal(
            embrOsTaskRef(&pSys->os.displayTask), VMXDECK_SIGNAL_WAKE
        );
    }
}

static void
s_dispatchEncoderEvents
(
    vmxDeckSystem_t             *pSys,
    const embrDrvEncoderEvent_t *pEvents,
    size_t                       count,
    vmxDeckInputEventKind_t      rotateKind,
    vmxDeckInputEventKind_t      shortPressKind,
    vmxDeckInputEventKind_t      longPressKind
)
{
    for (size_t i = 0U; i < count; ++i)
    {
        vmxDeckInputEvent_t appEv = {.kind = VMXDECK_INPUT_NONE, .delta = 0};
        switch (pEvents[i].kind)
        {
            case EMBR_DRV_ENCODER_EVENT_ROTATE:
                appEv.kind  = rotateKind;
                appEv.delta = pEvents[i].delta;
                break;
            case EMBR_DRV_ENCODER_EVENT_SHORT_PRESS:
                appEv.kind = shortPressKind;
                break;
            case EMBR_DRV_ENCODER_EVENT_LONG_PRESS:
                appEv.kind = longPressKind;
                break;
            default: break;
        }
        s_sendInputEvent(pSys, &appEv);
    }
}
