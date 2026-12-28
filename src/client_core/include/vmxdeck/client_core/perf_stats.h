/**
 * @file perf_stats.h
 * @ingroup vmxdeck_client_core
 * @brief How quick the deck feels, and what the chip does in between, for the Diagnostics page.
 *
 * Frames are those of the mixer: time and frames only count while the Diagnostics page is
 * closed, or it would show its own four a second.
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Defines ============================================================= */

/** @brief The knob's average is over this many turns and presses. */
#define VMXDECK_PERF_KNOBS (16U)
/** @brief The frames' window: so many seconds. */
#define VMXDECK_PERF_SECONDS (10U)
/** @brief Idle samples in their window: 4 seconds, as for `VMXDECK_CPU_SHORT_SAMPLES`. */
#define VMXDECK_PERF_IDLE_SAMPLES (8U)

/* ==== Types =============================================================== */

/** @brief About a second of frames. */
typedef struct vmxDeckPerfSecond
{
    uint32_t ms;
    uint32_t frames;
    uint32_t drawMs;
    uint32_t slowestMs;
} vmxDeckPerfSecond_t;

/** @brief What the idle task had done at some time. */
typedef struct vmxDeckPerfIdle
{
    uint32_t atMs;
    uint32_t wakeUps;
    uint64_t asleepUs;
} vmxDeckPerfIdle_t;

/** @brief Everything measured. Zero it. */
typedef struct vmxDeckPerfStats
{
    uint16_t            knobMs[VMXDECK_PERF_KNOBS];
    uint32_t            knobs; /**< Ever. */
    uint16_t            worstKnobMs;
    vmxDeckPerfSecond_t seconds[VMXDECK_PERF_SECONDS];
    uint32_t            second; /**< Ever begun, less one. */
    vmxDeckPerfIdle_t   idle[VMXDECK_PERF_IDLE_SAMPLES + 1U];
    uint32_t            idleSamples; /**< Ever. */
    bool                bAsleepKnown;
} vmxDeckPerfStats_t;

/** @brief The figures to show. */
typedef struct vmxDeckPerfSummary
{
    bool     bKnob; /**< There was a turn or a press. */
    uint16_t knobMs;
    uint16_t slowestKnobMs; /**< Of those in the average. */
    uint16_t worstKnobMs;   /**< Since the start. */
    bool     bFrames;       /**< Something was drawn in the window. */
    uint16_t frameMs;
    uint16_t slowestFrameMs;
    uint16_t framesPer10s; /**< Frames a second, in tenths. */
    bool     bIdle;        /**< The kernel counts wake-ups. */
    uint32_t wakeUpsPerSecond;
    bool     bAsleep; /**< It also knows for how long. */
    uint16_t asleepPermille;
    uint32_t sleepUs; /**< From falling asleep to waking up, on average. */
} vmxDeckPerfSummary_t;

/* ==== Public Function Declarations ======================================== */

/** @brief A turn or press was seen @p ms before what it did had reached the screen. */
void vmxDeckPerfAddKnob(vmxDeckPerfStats_t *pStats, uint32_t ms);

/** @brief The mixer was on for another @p ms. */
void vmxDeckPerfAddTime(vmxDeckPerfStats_t *pStats, uint32_t ms);

/** @brief The mixer drew a frame, or the part of it that had changed, in @p ms. */
void vmxDeckPerfAddFrame(vmxDeckPerfStats_t *pStats, uint32_t ms);

/**
 * @brief The idle task's counters now. Regularly, some twice a second.
 * @param pStats       The history.
 * @param pNow         The counters since the start.
 * @param bAsleepKnown Whether `asleepUs` means anything.
 */
void vmxDeckPerfAddIdle(
    vmxDeckPerfStats_t      *pStats,
    const vmxDeckPerfIdle_t *pNow,
    bool                     bAsleepKnown
);

/** @brief The figures over their windows; all false and 0 for NULL. */
vmxDeckPerfSummary_t vmxDeckPerfGet(const vmxDeckPerfStats_t *pStats);

#ifdef __cplusplus
}
#endif
