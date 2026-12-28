/**
 * @file cpu_stats.c
 * @ingroup vmxdeck_client_core
 * @brief Moving averages of each task's share of the processor.
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_core/cpu_stats.h>

/* ==== Standard Library Includes =========================================== */
#include <stdbool.h>
#include <string.h>

/* ==== Forward Declarations ================================================ */

static vmxDeckCpuTask_t
s_taskFor(const vmxDeckCpuStats_t *pStats, const vmxDeckCpuSample_t *pSample);
static vmxDeckCpuRow_t
s_rowFor(const vmxDeckCpuStats_t *pStats, const vmxDeckCpuTask_t *pTask);
static uint32_t s_sum(const uint16_t *pValues, uint32_t count);
static bool     s_isIdle(const vmxDeckCpuTask_t *pTask);
static void     s_addTo(vmxDeckCpuRow_t *pSum, const vmxDeckCpuRow_t *pRow);

/* ==== Public Function Implementations ===================================== */

void
vmxDeckCpuStatsAdd
(
    vmxDeckCpuStats_t        *pStats,
    const vmxDeckCpuSample_t *pSamples,
    size_t                    count
)
{
    if (pStats == NULL || (pSamples == NULL && count > 0U))
    {
        return;
    }
    if (count > VMXDECK_CPU_TASKS_MAX)
    {
        count = VMXDECK_CPU_TASKS_MAX;
    }
    const uint32_t slot = pStats->samples % VMXDECK_CPU_SHORT_SAMPLES;
    /* Found tasks go to the front, in the samples' order; what is left behind has ended. */
    for (size_t i = 0U; i < count; ++i)
    {
        const vmxDeckCpuTask_t task = s_taskFor(pStats, &pSamples[i]);
        size_t                 at   = i;
        while (at < pStats->taskCount &&
               pStats->tasks[at].pTask != pSamples[i].pTask)
        {
            ++at;
        }
        if (at == pStats->taskCount && at < VMXDECK_CPU_TASKS_MAX)
        {
            ++pStats
                  ->taskCount; /* A new one: room for whoever is in its place */
        }
        if (at < VMXDECK_CPU_TASKS_MAX)
        {
            pStats->tasks[at] = pStats->tasks[i];
        }
        pStats->tasks[i]              = task;
        pStats->tasks[i].recent[slot] = pSamples[i].corePermille;
    }
    pStats->taskCount = count;
    ++pStats->samples;

    if (slot == VMXDECK_CPU_SHORT_SAMPLES - 1U)
    {
        const uint32_t window =
            ((pStats->samples / VMXDECK_CPU_SHORT_SAMPLES) - 1U) %
            VMXDECK_CPU_LONG_WINDOWS;
        for (size_t i = 0U; i < count; ++i)
        {
            vmxDeckCpuTask_t *pTask = &pStats->tasks[i];
            pTask->windows[window] =
                (uint16_t)(s_sum(pTask->recent, VMXDECK_CPU_SHORT_SAMPLES) /
                           VMXDECK_CPU_SHORT_SAMPLES);
        }
    }
}

size_t
vmxDeckCpuStatsRows
(
    const vmxDeckCpuStats_t *pStats,
    vmxDeckCpuRow_t         *pRows,
    size_t                   capacity,
    vmxDeckCpuRow_t         *pLoad
)
{
    vmxDeckCpuRow_t load  = {.pName = "all"};
    vmxDeckCpuRow_t other = {.pName = "other"};
    size_t          count = 0U;
    if (pStats == NULL || (pRows == NULL && capacity > 0U))
    {
        return 0U;
    }
    size_t tasks = 0U;
    for (size_t i = 0U; i < pStats->taskCount; ++i)
    {
        tasks += s_isIdle(&pStats->tasks[i]) ? 0U : 1U;
    }
    const size_t named =
        tasks > capacity && capacity > 0U ? capacity - 1U : capacity;
    for (size_t i = 0U; i < pStats->taskCount; ++i)
    {
        if (s_isIdle(&pStats->tasks[i]))
        {
            continue;
        }
        vmxDeckCpuRow_t row = s_rowFor(pStats, &pStats->tasks[i]);
        s_addTo(&load, &row);
        for (size_t at = 0U; at < count; ++at)
        {
            if (row.longPermille > pRows[at].longPermille)
            {
                const vmxDeckCpuRow_t less = pRows[at];
                pRows[at]                  = row;
                row                        = less;
            }
        }
        if (count < named)
        {
            pRows[count++] = row;
        }
        else
        {
            s_addTo(&other, &row); /* The least of all so far */
        }
    }
    if (count < capacity && tasks > count)
    {
        pRows[count++] = other;
    }
    if (pLoad != NULL)
    {
        *pLoad = load;
    }
    return count;
}

/* ==== Static Function Implementations ===================================== */

/** @brief The history of the task in @p pSample, or a new one. */
static vmxDeckCpuTask_t
s_taskFor
(
    const vmxDeckCpuStats_t  *pStats,
    const vmxDeckCpuSample_t *pSample
)
{
    vmxDeckCpuTask_t task = {.pTask = pSample->pTask};
    for (size_t i = 0U; i < pStats->taskCount; ++i)
    {
        if (pStats->tasks[i].pTask == pSample->pTask)
        {
            task = pStats->tasks[i];
        }
    }
    task.stackLeftBytes = pSample->stackLeftBytes;
    (void)memset(task.name, 0, sizeof task.name);
    for (size_t i = 0U; pSample->pName != NULL && i < sizeof task.name - 1U &&
                        pSample->pName[i] != '\0';
         ++i)
    {
        task.name[i] = pSample->pName[i];
    }
    return task;
}

static vmxDeckCpuRow_t
s_rowFor
(
    const vmxDeckCpuStats_t *pStats,
    const vmxDeckCpuTask_t  *pTask
)
{
    const uint32_t cores = pStats->cores > 0U ? pStats->cores : 1U;
    const uint32_t full  = pStats->samples / VMXDECK_CPU_SHORT_SAMPLES;
    /* Shortly after the start there is less than a window. */
    const uint32_t recent = pStats->samples < VMXDECK_CPU_SHORT_SAMPLES
                                ? pStats->samples
                                : VMXDECK_CPU_SHORT_SAMPLES;
    const uint32_t windows =
        full < VMXDECK_CPU_LONG_WINDOWS ? full : VMXDECK_CPU_LONG_WINDOWS;
    const uint32_t now =
        recent > 0U ? s_sum(pTask->recent, recent) / recent : 0U;
    const uint32_t minute =
        windows > 0U ? s_sum(pTask->windows, windows) / windows : now;
    return (vmxDeckCpuRow_t){
        .pName          = pTask->name,
        .shortPermille  = (uint16_t)(now / cores),
        .longPermille   = (uint16_t)(minute / cores),
        .stackLeftBytes = pTask->stackLeftBytes,
    };
}

static uint32_t
s_sum
(
    const uint16_t *pValues,
    uint32_t        count
)
{
    uint32_t sum = 0U;
    for (uint32_t i = 0U; i < count; ++i)
    {
        sum += pValues[i];
    }
    return sum;
}

/** @brief FreeRTOS calls them "IDLE", ESP-IDF "IDLE0" and "IDLE1". */
static bool
s_isIdle
(
    const vmxDeckCpuTask_t *pTask
)
{
    return strncmp(pTask->name, "IDLE", 4U) == 0;
}

static void
s_addTo
(
    vmxDeckCpuRow_t       *pSum,
    const vmxDeckCpuRow_t *pRow
)
{
    pSum->shortPermille = (uint16_t)(pSum->shortPermille + pRow->shortPermille);
    pSum->longPermille  = (uint16_t)(pSum->longPermille + pRow->longPermille);
}
