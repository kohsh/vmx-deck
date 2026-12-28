/**
 * @file cpu_stats.h
 * @ingroup vmxdeck_client_core
 * @brief Each task's share of the processor over two moving windows, for the Diagnostics page.
 *
 * The firmware adds a sample twice a second, whatever the panel shows. The short window tells
 * what happens now, which is the page itself being drawn; the long one still covers what ran
 * before somebody opened it.
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Defines ============================================================= */

/** @brief The most tasks it follows. The ESP32s' own bring about eight. */
#define VMXDECK_CPU_TASKS_MAX (16U)
/** @brief How often to add a sample. */
#define VMXDECK_CPU_SAMPLE_PERIOD_MS (500U)
/** @brief Samples in the short window: 4 seconds. */
#define VMXDECK_CPU_SHORT_SAMPLES (8U)
/** @brief Short windows in the long one: 60 seconds. */
#define VMXDECK_CPU_LONG_WINDOWS (15U)
/** @brief A task's name with its end; a longer one is cut. */
#define VMXDECK_CPU_NAME_SIZE (12U)

/* ==== Types =============================================================== */

/** @brief One task since the last sample. */
typedef struct vmxDeckCpuSample
{
    const void *pTask; /**< Tells tasks apart; never followed. */
    const char *pName;
    uint16_t    corePermille;   /**< Of one core's time, in thousandths. */
    uint32_t    stackLeftBytes; /**< The least there has ever been. */
} vmxDeckCpuSample_t;

/** @brief A task's history. */
typedef struct vmxDeckCpuTask
{
    const void *pTask;
    char        name[VMXDECK_CPU_NAME_SIZE];
    uint32_t    stackLeftBytes;
    uint16_t    recent[VMXDECK_CPU_SHORT_SAMPLES];
    uint16_t    windows[VMXDECK_CPU_LONG_WINDOWS];
} vmxDeckCpuTask_t;

/** @brief All tasks' history. Zero it, then set `cores`. */
typedef struct vmxDeckCpuStats
{
    vmxDeckCpuTask_t tasks[VMXDECK_CPU_TASKS_MAX];
    size_t           taskCount;
    uint32_t         samples; /**< Ever added. */
    uint8_t          cores;   /**< 0 counts as 1. */
} vmxDeckCpuStats_t;

/** @brief A line of the page. Shares are of the whole chip: they add up to 1000. */
typedef struct vmxDeckCpuRow
{
    const char *pName;
    uint16_t    shortPermille;
    uint16_t    longPermille;
    uint32_t    stackLeftBytes;
} vmxDeckCpuRow_t;

/* ==== Public Function Declarations ======================================== */

/**
 * @brief Adds a sample of every task there is. One that is missing has ended, and is forgotten.
 * @param pStats   The history.
 * @param pSamples The tasks, the idle ones, too.
 * @param count    How many; those past #VMXDECK_CPU_TASKS_MAX are left out.
 */
void vmxDeckCpuStatsAdd(
    vmxDeckCpuStats_t        *pStats,
    const vmxDeckCpuSample_t *pSamples,
    size_t                    count
);

/**
 * @brief The tasks but for the idle ones, by their share of the long window, the busiest first.
 * @param pStats   The history.
 * @param pRows    Where to put them. Valid until the next sample.
 * @param capacity How many rows there are. If there are more tasks, the last row is all of the
 *                 rest together, named "other".
 * @param pLoad    All of them together: what the chip isn't idle. May be NULL.
 * @return How many rows there are now.
 */
size_t vmxDeckCpuStatsRows(
    const vmxDeckCpuStats_t *pStats,
    vmxDeckCpuRow_t         *pRows,
    size_t                   capacity,
    vmxDeckCpuRow_t         *pLoad
);

#ifdef __cplusplus
}
#endif
