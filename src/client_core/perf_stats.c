/**
 * @file perf_stats.c
 * @ingroup vmxdeck_client_core
 * @brief The windows behind the Diagnostics page's performance figures.
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_core/perf_stats.h>

/* ==== Standard Library Includes =========================================== */
#include <stddef.h>

/* ==== Constants =========================================================== */

#define SECOND_MS  1000U
#define IDLE_SLOTS (VMXDECK_PERF_IDLE_SAMPLES + 1U)

/* ==== Forward Declarations ================================================ */

static uint16_t s_toU16(uint64_t value);
static void
s_knobs(const vmxDeckPerfStats_t *pStats, vmxDeckPerfSummary_t *pSummary);
static void
s_frames(const vmxDeckPerfStats_t *pStats, vmxDeckPerfSummary_t *pSummary);
static void
s_idle(const vmxDeckPerfStats_t *pStats, vmxDeckPerfSummary_t *pSummary);

/* ==== Public Function Implementations ===================================== */

void
vmxDeckPerfAddKnob
(
    vmxDeckPerfStats_t *pStats,
    uint32_t            ms
)
{
    const uint16_t delay                               = s_toU16(ms);
    pStats->knobMs[pStats->knobs % VMXDECK_PERF_KNOBS] = delay;
    ++pStats->knobs;
    if (delay > pStats->worstKnobMs)
    {
        pStats->worstKnobMs = delay;
    }
}

void
vmxDeckPerfAddTime
(
    vmxDeckPerfStats_t *pStats,
    uint32_t            ms
)
{
    vmxDeckPerfSecond_t *pNow =
        &pStats->seconds[pStats->second % VMXDECK_PERF_SECONDS];
    if (pNow->ms >= SECOND_MS)
    {
        ++pStats->second;
        pNow  = &pStats->seconds[pStats->second % VMXDECK_PERF_SECONDS];
        *pNow = (vmxDeckPerfSecond_t){0};
    }
    pNow->ms += ms;
}

void
vmxDeckPerfAddFrame
(
    vmxDeckPerfStats_t *pStats,
    uint32_t            ms
)
{
    vmxDeckPerfSecond_t *pNow =
        &pStats->seconds[pStats->second % VMXDECK_PERF_SECONDS];
    ++pNow->frames;
    pNow->drawMs += ms;
    if (ms > pNow->slowestMs)
    {
        pNow->slowestMs = ms;
    }
}

void
vmxDeckPerfAddIdle
(
    vmxDeckPerfStats_t      *pStats,
    const vmxDeckPerfIdle_t *pNow,
    bool                     bAsleepKnown
)
{
    pStats->idle[pStats->idleSamples % IDLE_SLOTS] = *pNow;
    ++pStats->idleSamples;
    pStats->bAsleepKnown = bAsleepKnown;
}

vmxDeckPerfSummary_t
vmxDeckPerfGet
(
    const vmxDeckPerfStats_t *pStats
)
{
    vmxDeckPerfSummary_t summary = {0};
    if (pStats != NULL)
    {
        s_knobs(pStats, &summary);
        s_frames(pStats, &summary);
        s_idle(pStats, &summary);
    }
    return summary;
}

/* ==== Static Function Implementations ===================================== */

static uint16_t
s_toU16
(
    uint64_t value
)
{
    return value < UINT16_MAX ? (uint16_t)value : UINT16_MAX;
}

static void
s_knobs
(
    const vmxDeckPerfStats_t *pStats,
    vmxDeckPerfSummary_t     *pSummary
)
{
    const uint32_t count =
        pStats->knobs < VMXDECK_PERF_KNOBS ? pStats->knobs : VMXDECK_PERF_KNOBS;
    uint32_t sum = 0U;
    for (uint32_t i = 0U; i < count; ++i)
    {
        sum += pStats->knobMs[i];
        if (pStats->knobMs[i] > pSummary->slowestKnobMs)
        {
            pSummary->slowestKnobMs = pStats->knobMs[i];
        }
    }
    pSummary->bKnob       = count > 0U;
    pSummary->knobMs      = count > 0U ? s_toU16(sum / count) : 0U;
    pSummary->worstKnobMs = pStats->worstKnobMs;
}

static void
s_frames
(
    const vmxDeckPerfStats_t *pStats,
    vmxDeckPerfSummary_t     *pSummary
)
{
    vmxDeckPerfSecond_t all = {0};
    for (uint32_t i = 0U; i < VMXDECK_PERF_SECONDS; ++i)
    {
        const vmxDeckPerfSecond_t *pOne  = &pStats->seconds[i];
        all.ms                          += pOne->ms;
        all.frames                      += pOne->frames;
        all.drawMs                      += pOne->drawMs;
        if (pOne->slowestMs > all.slowestMs)
        {
            all.slowestMs = pOne->slowestMs;
        }
    }
    pSummary->bFrames        = all.frames > 0U && all.ms > 0U;
    pSummary->slowestFrameMs = s_toU16(all.slowestMs);
    if (pSummary->bFrames)
    {
        pSummary->frameMs = s_toU16(all.drawMs / all.frames);
        pSummary->framesPer10s =
            s_toU16(((uint64_t)all.frames * 10U * SECOND_MS) / all.ms);
    }
}

static void
s_idle
(
    const vmxDeckPerfStats_t *pStats,
    vmxDeckPerfSummary_t     *pSummary
)
{
    if (pStats->idleSamples < 2U)
    {
        return;
    }
    const uint32_t last = pStats->idleSamples - 1U;
    const uint32_t back =
        last < VMXDECK_PERF_IDLE_SAMPLES ? last : VMXDECK_PERF_IDLE_SAMPLES;
    const vmxDeckPerfIdle_t *pNow  = &pStats->idle[last % IDLE_SLOTS];
    const vmxDeckPerfIdle_t *pThen = &pStats->idle[(last - back) % IDLE_SLOTS];
    /* Both counters may have started over. */
    const uint32_t ms      = pNow->atMs - pThen->atMs;
    const uint32_t wakeUps = pNow->wakeUps - pThen->wakeUps;
    const uint64_t asleep  = pNow->asleepUs - pThen->asleepUs;
    if (ms == 0U)
    {
        return;
    }
    pSummary->bIdle = true;
    pSummary->wakeUpsPerSecond =
        (uint32_t)(((uint64_t)wakeUps * SECOND_MS) / ms);
    if (pStats->bAsleepKnown)
    {
        const uint64_t permille = asleep / ms;
        pSummary->bAsleep       = true;
        pSummary->asleepPermille =
            permille < 1000U ? (uint16_t)permille : 1000U;
        pSummary->sleepUs = wakeUps > 0U ? (uint32_t)(asleep / wakeUps) : 0U;
    }
}
