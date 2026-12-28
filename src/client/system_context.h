/**
 * @file system_context.h
 * @ingroup vmxdeck_client_firmware
 * @brief Single global firmware object tree (`vmxDeckSystem_t`) owning all opaque
 *        HAL objects, the tasks and their locks, portable driver devices, and client
 *        core state.
 *
 * Exposes zero MCU vendor headers and zero RTOS kernel headers. Hardware
 * (`embr::hal_backend`) and OS (`embr::os_freertos`) abstractions are cleanly
 * separated into distinct subtrees.
 */
#pragma once

/* ==== Application Includes ================================================ */
#include "board.h"

/* ==== Library Includes ==================================================== */
#include <embr/drv/backlight/backlight.h>
#include <embr/drv/encoder/encoder.h>
#include <embr/drv/led/led.h>
#include <embr/drv/serial_uart/serial_uart.h>
#include <embr/drv/serial_usb/serial_usb.h>
#include <embr/drv/st7789/st7789.h>
#include <embr/hal/timebase.h>
#include <embr/os/os.h>
#include <vmxdeck/board/spec.h>
#include <vmxdeck/client_core/client_app.h>
#include <vmxdeck/client_core/client_proto.h>
#include <vmxdeck/client_core/client_state.h>
#include <vmxdeck/client_core/client_ui.h>
#include <vmxdeck/client_core/cpu_stats.h>
#include <vmxdeck/client_core/perf_stats.h>

/* ==== Standard Library Includes =========================================== */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* ==== Defines ============================================================= */

/** @name Task Sizing & Timing Constants (OS-independent relative priorities)
 * @{ */
/*
 * A board package may scale every task stack (its CMake target's INTERFACE
 * definition): an RTOS whose drivers and interrupt entry run on the task's
 * stack (ESP-IDF) needs several times what a bare FreeRTOS port does.
 */
#ifndef VMXDECK_BOARD_TASK_STACK_SCALE
#define VMXDECK_BOARD_TASK_STACK_SCALE (1U)
#endif
/* On how many cores the tasks run; the ESP32s' package says 2. */
#ifndef VMXDECK_BOARD_CORES
#define VMXDECK_BOARD_CORES (1U)
#endif
#define VMXDECK_PROTO_TASK_STACK_BYTES (2560U * VMXDECK_BOARD_TASK_STACK_SCALE)
#define VMXDECK_INPUT_TASK_STACK_BYTES (1024U * VMXDECK_BOARD_TASK_STACK_SCALE)
#define EMBR_DRV_DISPLAY_TASK_STACK_BYTES                                      \
    (2560U * VMXDECK_BOARD_TASK_STACK_SCALE)
#define VMXDECK_HEALTH_TASK_STACK_BYTES (1536U * VMXDECK_BOARD_TASK_STACK_SCALE)

#define VMXDECK_PROTO_TASK_PRIORITY    (3U)
#define VMXDECK_INPUT_TASK_PRIORITY    (2U)
#define EMBR_DRV_DISPLAY_TASK_PRIORITY (1U)
/*
 * The lowest, shared with the display: if any task hogs the CPU, the health
 * task starves and the watchdog goes unfed.
 */
#define VMXDECK_HEALTH_TASK_PRIORITY (1U)

/** @brief The one signal of each task: look for something to do. */
#define VMXDECK_SIGNAL_WAKE (1U)

#define VMXDECK_INPUT_QUEUE_LENGTH       (16U)
#define VMXDECK_INPUT_POLL_PERIOD_MS     (10U)
#define EMBR_DRV_DISPLAY_FRAME_PERIOD_MS (25U) /* Up to 40 FPS */
/** @} */

/* ==== Types =============================================================== */

/** @brief The tasks that check in with the bootloader's watchdog. */
typedef enum vmxDeckBootTask
{
    VMXDECK_BOOT_TASK_PROTOCOL = 0,
    VMXDECK_BOOT_TASK_INPUT,
    VMXDECK_BOOT_TASK_DISPLAY,
    VMXDECK_BOOT_TASK_COUNT
} vmxDeckBootTask_t;

/** @brief An input event and when the input task saw it, by embrOsNowMs(). */
typedef struct vmxDeckTimedInput
{
    vmxDeckInputEvent_t event;
    uint32_t            atMs;
} vmxDeckTimedInput_t;

/** @brief `vmxDeckInputQueue_t`: input events from the input task to the display task. */
EMBR_OS_QUEUE_TYPE(
    vmxDeckInputQueue,
    vmxDeckTimedInput_t,
    VMXDECK_INPUT_QUEUE_LENGTH
)

/** @brief The tasks, and what they share. Their stacks are in `main.c`. */
typedef struct vmxDeckSystemOs
{
    embrOsMutexObj_t    stateMutex;
    embrOsSpinLock_t    dirtyLock; /**< Around `core.dirtyStrips`. */
    vmxDeckInputQueue_t inputQueue;
    embrOsTaskObj_t     protocolTask;
    embrOsTaskObj_t     inputTask;
    embrOsTaskObj_t     displayTask;
    embrOsTaskObj_t     healthTask;
} vmxDeckSystemOs_t;

/**
 * @brief All connected driver devices (each device owns its own HAL resources
 *        internally).
 */
typedef struct vmxDeckSystemDevices
{
    embrDrvLedDev_t        statusLed;
    embrDrvBacklightDev_t  backlight;
    embrDrvSt7789Dev_t     display;
    embrDrvEncoderDev_t    encNav;
    embrDrvEncoderDev_t    encVol;
    embrDrvSerialUartDev_t serialUart;
    embrDrvSerialUsbDev_t  serialUsb;
} vmxDeckSystemDevices_t;

/**
 * @brief Shared portable client core state, render snapshots, and ping-pong
 *        strip buffers.
 */
typedef struct vmxDeckSystemCore
{
    vmxDeckClientState_t audioState;
    vmxDeckClientProto_t proto;
    vmxDeckClientApp_t   app;

    /*
     * Static snapshot copy used by DisplayTask so pStateMutex is never held
     * across SPI DMA.
     */
    vmxDeckClientState_t renderState;
    vmxDeckClientDiag_t  renderDiag;

    /* DisplayTask's alone: what embrOsTaskList() found last, and its history. */
    embrOsTaskInfo_t   taskList[VMXDECK_CPU_TASKS_MAX];
    embrOsTaskWork_t   taskListWork[VMXDECK_CPU_TASKS_MAX];
    size_t             taskListCount;
    vmxDeckCpuSample_t cpuSamples[VMXDECK_CPU_TASKS_MAX];
    vmxDeckCpuStats_t  cpuStats;
    vmxDeckPerfStats_t perfStats;

    /*
     * Ping-pong RGB565 DMA strip buffers sized by the board spec
     * (2 x 320 x 24 x 2 B = 30 KB on the Black Pill).
     */
    uint16_t stripBufA[VMXDECK_BOARD_DISPLAY_STRIP_PIXELS];
    uint16_t stripBufB[VMXDECK_BOARD_DISPLAY_STRIP_PIXELS];
    uint32_t dirtyStrips;

    /* DisplayTask's alone: what the panel shows, so that only changes are sent. */
    vmxDeckUiShown_t shown;
    uint32_t         shownChecksums[VMXDECK_UI_BLOCKS(
        VMXDECK_BOARD_DISPLAY_WIDTH,
        VMXDECK_BOARD_DISPLAY_HEIGHT,
        VMXDECK_BOARD_DISPLAY_STRIP_H
    )];

    /** @brief Board panel geometry the UI layout is computed from. */
    vmxDeckUiDisplaySpec_t display;
} vmxDeckSystemCore_t;

/** @brief Root global object tree for the entire embedded client firmware. */
typedef struct vmxDeckSystem
{
    /** @brief Immutable hardware descriptor for active `VMXDECK_BOARD`. */
    const vmxDeckBoardConfig_t *pBoard;
    /** @brief System-wide 1 kHz hardware HAL tick timer. */
    embrHalTimebaseObj_t timebase;
    /** @brief The tasks, and what they share. */
    vmxDeckSystemOs_t os;
    /** @brief Connected devices (each owning its HAL + driver). */
    vmxDeckSystemDevices_t devices;
    /** @brief Portable client core state & render buffers. */
    vmxDeckSystemCore_t core;
    /** @brief The app's side of the bootloader contract (inert when no
     *         bootloader info block is present). */
    embrBootApp_t boot;
} vmxDeckSystem_t;

/* ==== Global Variables ==================================================== */

/**
 * @brief The single global system object tree (instantiated once in `main.c`).
 */
extern vmxDeckSystem_t gVmxDeckSystem;

/* ==== Public Function Declarations ======================================== */

/**
 * @brief Configures clocks, OS primitives, core state, LED, UART, encoders, and
 *        USB config.
 */
bool vmxDeckSystemInitPreScheduler(vmxDeckSystem_t *pSys);

/**
 * @brief Starts native USB-C CDC (real silicon) or binds UART RX task (Renode).
 */
bool vmxDeckSystemStartUsb(vmxDeckSystem_t *pSys, embrOsTaskRef_t rxTask);

/**
 * @brief Initializes PWM backlight and ST7789VW SPI+DMA display once scheduler
 *        is running.
 */
bool vmxDeckSystemInitDisplay(vmxDeckSystem_t *pSys);

/**
 * @brief Drives the board status LED on or off (respecting active-low
 *        polarity).
 */
void vmxDeckSystemSetStatusLed(vmxDeckSystem_t *pSys, bool bOn);

/** @brief Atomically sets dirty UI strip bits and wakes `DisplayTask`. */
void vmxDeckSystemMarkDirtyStrips(vmxDeckSystem_t *pSys, uint32_t mask);

/** @brief Atomically reads and clears dirty UI strip bits. */
uint32_t vmxDeckSystemTakeDirtyStrips(vmxDeckSystem_t *pSys);

/**
 * @brief Atomically merges strip bits back into `dirtyStrips` without waking
 *        `DisplayTask`.
 */
void vmxDeckSystemRestoreDirtyStrips(vmxDeckSystem_t *pSys, uint32_t mask);

/** @brief Mask with one bit per strip of the board panel. */
uint32_t vmxDeckSystemAllStrips(const vmxDeckSystem_t *pSys);

/**
 * @brief Writes a formatted timestamped debug log line over UART (real hardware
 *        only).
 */
void vmxDeckSystemDebugLog(vmxDeckSystem_t *pSys, const char *pFmt, ...);

/**
 * @brief Polling debug log write safe during early boot or fatal fault
 *        handlers.
 */
void vmxDeckSystemDebugPutsPolling(vmxDeckSystem_t *pSys, const char *pMsg);

/** @brief Logs fatal message over polling UART and halts the CPU. */
void vmxDeckSystemFatalHalt(vmxDeckSystem_t *pSys, const char *pReason);
