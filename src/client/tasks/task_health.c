/**
 * @file task_health.c
 * @ingroup vmxdeck_client_firmware
 * @brief The app's side of the bootloader contract at run time.
 *
 * Every 250 ms the health task feeds the watchdog the bootloader started, but
 * only if the protocol, input and display tasks have all checked in since the
 * last feed: a stuck or starved task lets the watchdog reset the chip. Healthy
 * means a feed within the last second. After 10 s healthy the image is
 * confirmed (it stops being on trial); after 60 s the crash count is cleared.
 * If no bootloader info block is present every step is a no-op.
 */

/* ==== Application Includes ================================================ */
#include "tasks/task_health.h"
#include "system_context.h"

/* ==== Library Includes ==================================================== */
#include <embr/boot/app/boot_app.h>
#include <embr/os/os.h>

/* ==== Standard Library Includes =========================================== */
#include <stdbool.h>
#include <stdint.h>

/* ==== Private Macros ====================================================== */

#define HEALTH_PERIOD_MS        (250U)
#define HEALTH_STALE_AFTER_MS   (1000U)
#define HEALTH_CONFIRM_AFTER_MS (10000U)
#define HEALTH_CLEAR_CRASHES_MS (60000U)

/* ==== Public Function Implementations ===================================== */

void
vmxDeckTaskHealth
(
    void *pArg
)
{
    vmxDeckSystem_t *pSys       = (vmxDeckSystem_t *)pArg;
    embrBootApp_t   *pBoot      = &pSys->boot;
    uint32_t         lastWakeMs = embrOsNowMs(&pSys->os.api);
    uint32_t         lastFedMs  = lastWakeMs;
    uint32_t         healthyMs  = lastWakeMs;
    bool             bConfirmed = false;
    bool             bCleared   = false;

    for (;;)
    {
        embrOsDelayUntilMs(&pSys->os.api, &lastWakeMs, HEALTH_PERIOD_MS);
        const uint32_t nowMs = embrOsNowMs(&pSys->os.api);

        if (embrBootAppService(pBoot))
        {
            lastFedMs = nowMs;
        }
        if ((nowMs - lastFedMs) >= HEALTH_STALE_AFTER_MS)
        {
            healthyMs = nowMs; // A stall restarts the healthy clock.
            continue;
        }
        if (!embrBootAppIsManaged(pBoot))
        {
            continue;
        }

        const uint32_t upMs = nowMs - healthyMs;
        if (!bConfirmed && (upMs >= HEALTH_CONFIRM_AFTER_MS))
        {
            bConfirmed = true;
            if (!embrBootAppIsConfirmed(pBoot))
            {
                const bool bOk = embrBootAppConfirm(pBoot);
                vmxDeckSystemDebugLog(
                    pSys, "Bootloader: image %s",
                    bOk ? "confirmed" : "confirm FAILED"
                );
            }
        }
        if (!bCleared && (upMs >= HEALTH_CLEAR_CRASHES_MS))
        {
            bCleared = true;
            embrBootAppClearCrashes(pBoot);
        }
    }
}
