/**
 * @file task_display.c
 * @ingroup vmxdeck_client_firmware
 * @brief `DisplayTask` implementation (zero globals, zero MCU/RTOS vendor
 *        headers).
 */

/* ==== Application Includes ================================================ */
#include "task_display.h"
#include "system_context.h"

/* ==== Library Includes ==================================================== */
#include <embr/boot/app/boot_app.h>
#include <embr/boot/contract/mailbox.h>

/* ==== Standard Library Includes =========================================== */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* ==== Forward Declarations ================================================ */

static const char *s_resetCauseName(uint32_t cause);
static uint16_t    s_stackLeftWords(embrOsTaskRef_t task);
static void        s_sampleTasks(vmxDeckSystem_t *pSys);

static void s_lcdFlushAdapter(
    uint16_t        x0,
    uint16_t        y0,
    uint16_t        x1,
    uint16_t        y1,
    const uint16_t *pPixels,
    void           *pUserData
);
static bool s_drainInputEvents(
    vmxDeckSystem_t *pSys,
    uint32_t         nowMs,
    uint32_t        *pDirty,
    uint32_t        *pSeenMs
);
static void s_sampleIdle(vmxDeckSystem_t *pSys, uint32_t nowMs);
static void s_renderDirtyStrips(
    vmxDeckSystem_t         *pSys,
    const vmxDeckUiTarget_t *pTarget,
    uint32_t                 dirty
);

/* ==== Public Function Implementations ===================================== */

void
vmxDeckTaskDisplay
(
    void *pArg
)
{
    vmxDeckSystem_t *pSys = (vmxDeckSystem_t *)pArg;

    /*
     * Initialize PWM backlight and ST7789VW once OS scheduler & timers are
     * live.
     */
    (void)vmxDeckSystemInitDisplay(pSys);

    const vmxDeckUiTarget_t uiTarget = {
        .display    = pSys->core.display,
        .pStripBufA = pSys->core.stripBufA,
        .pStripBufB = pSys->core.stripBufB,
        .pFlushFn   = s_lcdFlushAdapter,
        .pUserData  = &pSys->devices.display,
        .pShown     = &pSys->core.shown,
    };
    pSys->core.shown.pChecksums = pSys->core.shownChecksums;

    uint32_t lastTickMs   = embrOsNowMs();
    uint32_t lastDiagMs   = lastTickMs;
    uint32_t lastRenderMs = lastTickMs;
    uint32_t lastCpuMs    = lastTickMs;

    const uint32_t allStrips = vmxDeckSystemAllStrips(pSys);
    vmxDeckSystemMarkDirtyStrips(pSys, allStrips);

    for (;;)
    {
        const embrOsStatus_t woken = embrOsTaskWaitSignal(
            VMXDECK_SIGNAL_WAKE, NULL, EMBR_DRV_DISPLAY_FRAME_PERIOD_MS
        );
        (void)woken; // There may be something to do either way
        embrBootAppCheckIn(&pSys->boot, VMXDECK_BOOT_TASK_DISPLAY);

        uint32_t nowMs = embrOsNowMs();
        uint32_t dtMs  = nowMs - lastTickMs;
        lastTickMs     = nowMs;

        /* Whatever is shown, so that the Diagnostics page knows what ran before it. */
        if ((nowMs - lastCpuMs) >= VMXDECK_CPU_SAMPLE_PERIOD_MS)
        {
            lastCpuMs = nowMs;
            s_sampleTasks(pSys);
            s_sampleIdle(pSys, nowMs);
        }
        const bool bMixer = pSys->core.app.mode != VMXDECK_APP_MODE_DIAGNOSTICS;
        if (bMixer)
        {
            vmxDeckPerfAddTime(&pSys->core.perfStats, dtMs);
        }

        uint32_t dirty    = vmxDeckSystemTakeDirtyStrips(pSys);
        uint32_t seenMs   = nowMs;
        bool bUrgentInput = s_drainInputEvents(pSys, nowMs, &dirty, &seenMs);

        /*
         * Rate-limit peak-only redraws to ~20 FPS while keeping user inputs
         * instantaneous. "Peak-only" means every dirty strip is a peak strip
         * of the current mode; on panels with coarse strips that can be all
         * of them, so this must not test against allStrips. Only this task
         * changes app.mode (via s_drainInputEvents()), so no lock is needed.
         */
        const uint32_t peakStrips =
            vmxDeckUiPeakDirtyMask(pSys->core.app.mode, &pSys->core.display);
        const bool bPeakOnly = (dirty != 0U) && ((dirty & ~peakStrips) == 0U);
        if (!bUrgentInput && bPeakOnly && (nowMs - lastRenderMs) < 50U)
        {
            vmxDeckSystemRestoreDirtyStrips(pSys, dirty);
            continue;
        }

        /*
         * Advance peak-hold ballistics and refresh Diagnostics page
         * periodically.
         */
        if (embrOsMutexLock(&pSys->os.stateMutex, EMBR_OS_WAIT_FOREVER) ==
            EMBR_OS_OK)
        {
            vmxDeckClientAppSyncScroll(&pSys->core.app, &pSys->core.audioState);
            if (vmxDeckClientStateTickPeaks(&pSys->core.audioState, dtMs))
            {
                dirty |= vmxDeckUiPeakDirtyMask(
                    pSys->core.app.mode, &pSys->core.display
                );
            }
            if (pSys->core.app.mode == VMXDECK_APP_MODE_DIAGNOSTICS &&
                (nowMs - lastDiagMs) >= 250U)
            {
                lastDiagMs = nowMs;
                dirty      = allStrips;
            }

            if (dirty != 0U)
            {
                pSys->core.renderState = pSys->core.audioState;
                vmxDeckClientProtoGetDiag(
                    &pSys->core.proto, &pSys->core.renderDiag
                );
            }
            (void)embrOsMutexUnlock(&pSys->os.stateMutex);
        }

        if (dirty != 0U)
        {
            const uint32_t startMs = embrOsNowMs();
            s_renderDirtyStrips(pSys, &uiTarget, dirty);
            const uint32_t doneMs = embrOsNowMs();
            if (bMixer)
            {
                vmxDeckPerfAddFrame(&pSys->core.perfStats, doneMs - startMs);
            }
            if (bUrgentInput)
            {
                vmxDeckPerfAddKnob(&pSys->core.perfStats, doneMs - seenMs);
            }
            lastRenderMs = nowMs;
        }
    }
}

/* ==== Static Function Implementations ===================================== */

/** @brief The most telling of the `EMBR_BOOT_RESET_*` bits, as text. */
static const char *
s_resetCauseName
(
    uint32_t cause
)
{
    if ((cause & EMBR_BOOT_RESET_WATCHDOG) != 0U)
    {
        return "watchdog";
    }
    if ((cause & EMBR_BOOT_RESET_LOCKUP) != 0U)
    {
        return "lockup";
    }
    if ((cause & EMBR_BOOT_RESET_SOFTWARE) != 0U)
    {
        return "software";
    }
    if ((cause & EMBR_BOOT_RESET_PIN) != 0U)
    {
        return "reset pin";
    }
    if ((cause & EMBR_BOOT_RESET_POWER) != 0U)
    {
        return "power-on";
    }
    return NULL;
}

/** @brief In words of 32 bits, as the diagnostics page shows it. */
static uint16_t
s_stackLeftWords
(
    embrOsTaskRef_t task
)
{
    uint32_t bytes = 0U;
    (void)embrOsTaskStackLeft(task, &bytes);
    const uint32_t words = bytes / 4U;
    return words < UINT16_MAX ? (uint16_t)words : UINT16_MAX;
}

/** @brief Adds each task's share of the time since the last call to `core.cpuStats`. */
static void
s_sampleTasks
(
    vmxDeckSystem_t *pSys
)
{
    vmxDeckSystemCore_t *pCore = &pSys->core;
    if (embrOsTaskList(
            pCore->taskList, pCore->taskListWork, VMXDECK_CPU_TASKS_MAX,
            &pCore->taskListCount
        ) != EMBR_OS_OK)
    {
        return;
    }
    for (size_t i = 0U; i < pCore->taskListCount; ++i)
    {
        const embrOsTaskInfo_t *pInfo = &pCore->taskList[i];
        if (pInfo->cpuPermille == EMBR_OS_CPU_UNKNOWN)
        {
            return;
        }
        pCore->cpuSamples[i] = (vmxDeckCpuSample_t){
            .pTask          = pInfo->task,
            .pName          = pInfo->name,
            .corePermille   = pInfo->cpuPermille,
            .stackLeftBytes = pInfo->stackLeftBytes,
        };
    }
    vmxDeckCpuStatsAdd(
        &pCore->cpuStats, pCore->cpuSamples, pCore->taskListCount
    );
}

/** @brief Notes what the idle task has done so far. */
static void
s_sampleIdle
(
    vmxDeckSystem_t *pSys,
    uint32_t         nowMs
)
{
    embrOsIdleInfo_t info;
    if (embrOsIdleInfo(&info) == EMBR_OS_OK)
    {
        const vmxDeckPerfIdle_t idle = {
            .atMs     = nowMs,
            .wakeUps  = info.wakeUps,
            .asleepUs = info.asleepUs,
        };
        vmxDeckPerfAddIdle(
            &pSys->core.perfStats, &idle,
            info.asleepUs != EMBR_OS_ASLEEP_UNKNOWN
        );
    }
}

static void
s_lcdFlushAdapter
(
    uint16_t        x0,
    uint16_t        y0,
    uint16_t        x1,
    uint16_t        y1,
    const uint16_t *pPixels,
    void           *pUserData
)
{
    embrDrvSt7789Dev_t *pLcd = (embrDrvSt7789Dev_t *)pUserData;
    /*
     * Strip buffers are exclusively owned by DisplayTask; in-place byte-swap is
     * safe.
     */
    embrDrvSt7789FlushRect(
        pLcd, x0, y0, x1, y1, (uint16_t *)(uintptr_t)pPixels
    );
}

static bool
s_drainInputEvents
(
    vmxDeckSystem_t *pSys,
    uint32_t         nowMs,
    uint32_t        *pDirty,
    uint32_t        *pSeenMs
)
{
    bool                bUrgentInput = false;
    vmxDeckTimedInput_t input;

    /* Drain all pending encoder/button events and apply under mutex. */
    while (vmxDeckInputQueueReceive(
               &pSys->os.inputQueue, &input, EMBR_OS_NO_WAIT
           ) == EMBR_OS_OK)
    {
        vmxDeckClientAppActions_t act = {0};
        if (embrOsMutexLock(&pSys->os.stateMutex, EMBR_OS_WAIT_FOREVER) ==
            EMBR_OS_OK)
        {
            act = vmxDeckClientAppHandleInput(
                &pSys->core.app, &pSys->core.proto, &input.event, nowMs
            );
            (void)embrOsMutexUnlock(&pSys->os.stateMutex);
        }
        if (act.bBacklightChanged)
        {
            embrDrvBacklightSet(
                &pSys->devices.backlight, act.effectiveBacklightPct
            );
        }
        if (act.bFullRedraw || act.bUiDirty)
        {
            if (!bUrgentInput)
            {
                *pSeenMs = input.atMs; /* The first of several waits longest */
            }
            *pDirty      = vmxDeckSystemAllStrips(pSys);
            bUrgentInput = true;
        }
    }

    return bUrgentInput;
}

static void
s_renderDirtyStrips
(
    vmxDeckSystem_t         *pSys,
    const vmxDeckUiTarget_t *pTarget,
    uint32_t                 dirty
)
{
    /*
     * Populate live OS telemetry via portable OS interface before rendering.
     */
    embrOsHeapInfo_t heap;
    (void)embrOsHeapInfo(&heap);

    pSys->core.renderDiag.rtosFreeHeapBytes = heap.freeBytes;
    pSys->core.renderDiag.rtosMinHeapBytes  = heap.leastFreeBytes;
    pSys->core.renderDiag.rtosProtoStackHwm =
        s_stackLeftWords(embrOsTaskRef(&pSys->os.protocolTask));
    pSys->core.renderDiag.rtosInputStackHwm =
        s_stackLeftWords(embrOsTaskRef(&pSys->os.inputTask));
    pSys->core.renderDiag.rtosDisplayStackHwm =
        s_stackLeftWords(embrOsTaskSelf());
    pSys->core.renderDiag.rtosHealthStackHwm =
        s_stackLeftWords(embrOsTaskRef(&pSys->os.healthTask));
    pSys->core.renderDiag.pBoardName =
        (pSys->pBoard != NULL) ? pSys->pBoard->pName : NULL;

    pSys->core.cpuStats.cores   = VMXDECK_BOARD_CORES;
    pSys->core.renderDiag.pCpu  = &pSys->core.cpuStats;
    pSys->core.renderDiag.pPerf = &pSys->core.perfStats;

    const embrBootInfoBlock_t *pBootInfo = embrBootAppInfo(&pSys->boot);
    pSys->core.renderDiag.bootloaderVersion =
        (pBootInfo != NULL) ? pBootInfo->bootloaderVersion : 0U;
    pSys->core.renderDiag.bImageConfirmed = embrBootAppIsConfirmed(&pSys->boot);
    pSys->core.renderDiag.pResetCause =
        s_resetCauseName(embrBootAppResetCause(&pSys->boot));

    (void)vmxDeckUiRender(
        pTarget, &pSys->core.app, &pSys->core.renderState,
        &pSys->core.renderDiag, dirty
    );
    embrDrvSt7789WaitIdle(&pSys->devices.display);
}
