/**
 * @file bl_os.c
 * @ingroup vmxdeck_bl_platform
 * @brief The OS interface (client_os) without an RTOS, for the deck's drivers.
 *
 * The drivers wait on semaphores given from their interrupts. Without an RTOS
 * those become flags checked on each interrupt, sleeping between (WFI) and
 * kicking the watchdog; delays sleep until enough ticks have passed. There is one thread of execution, so a mutex is
 * never contended.
 */

/* ==== Application Includes ================================================ */
#include <vmxdeck/bl_platform/bl_chip.h>
#include <vmxdeck/bl_platform/bl_os.h>

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_hal/system.h>

/* ==== System Includes ===================================================== */
#include <stm32f4xx.h>

/* ==== Private Macros ====================================================== */

/** @brief Semaphores and mutexes the drivers may ask for (USB and display). */
#define OS_SYNC_POOL 6U

/* ==== Private Types ======================================================= */

/** @brief A binary semaphore (or an uncontended mutex): a flag. */
struct vmxDeckOsSem
{
    volatile bool bGiven;
};

struct vmxDeckOsMutex
{
    volatile bool bLocked;
};

/* ==== Private Variables =================================================== */

static struct vmxDeckOsSem   s_sems[OS_SYNC_POOL];
static struct vmxDeckOsMutex s_mutexes[OS_SYNC_POOL];
static uint32_t              s_semCount   = 0U;
static uint32_t              s_mutexCount = 0U;

/* ==== Private Functions =================================================== */

static bool
osSchedulerRunning
(
    void *pCtx
)
{
    (void)pCtx;
    return true;
}

static uint32_t
osNowMs
(
    void *pCtx
)
{
    (void)pCtx;
    return vmxDeckHalSystemGetTickMs();
}

static void
osDelayMs
(
    void    *pCtx,
    uint32_t ms
)
{
    (void)pCtx;
    const uint32_t start = vmxDeckHalSystemGetTickMs();
    while ((uint32_t)(vmxDeckHalSystemGetTickMs() - start) < ms)
    {
        vmxDeckBlChipWatchdogKick();
        __WFI(); /* until the next tick */
    }
}

static void
osEnterCritical
(
    void *pCtx
)
{
    (void)pCtx;
    __disable_irq();
}

static void
osExitCritical
(
    void *pCtx
)
{
    (void)pCtx;
    __enable_irq();
}

static vmxDeckOsSem_t *
osSemCreate
(
    void *pCtx
)
{
    (void)pCtx;
    if (s_semCount >= OS_SYNC_POOL)
    {
        return NULL;
    }
    s_sems[s_semCount].bGiven = false;
    return &s_sems[s_semCount++];
}

static bool
osSemTake
(
    void           *pCtx,
    vmxDeckOsSem_t *pSem,
    uint32_t        timeoutMs
)
{
    (void)pCtx;
    const uint32_t start = vmxDeckHalSystemGetTickMs();
    while (!pSem->bGiven)
    {
        if ((uint32_t)(vmxDeckHalSystemGetTickMs() - start) >= timeoutMs)
        {
            return false;
        }
        vmxDeckBlChipWatchdogKick();
        __WFI(); /* until the giver's interrupt, or the next tick */
    }
    pSem->bGiven = false;
    return true;
}

static void
osSemGive
(
    void           *pCtx,
    vmxDeckOsSem_t *pSem
)
{
    (void)pCtx;
    pSem->bGiven = true;
}

static vmxDeckOsMutex_t *
osMutexCreate
(
    void *pCtx
)
{
    (void)pCtx;
    if (s_mutexCount >= OS_SYNC_POOL)
    {
        return NULL;
    }
    s_mutexes[s_mutexCount].bLocked = false;
    return &s_mutexes[s_mutexCount++];
}

static bool
osMutexLock
(
    void             *pCtx,
    vmxDeckOsMutex_t *pMutex,
    uint32_t          timeoutMs
)
{
    (void)pCtx;
    (void)timeoutMs;
    /* One thread of execution: never contended. */
    pMutex->bLocked = true;
    return true;
}

static void
osMutexUnlock
(
    void             *pCtx,
    vmxDeckOsMutex_t *pMutex
)
{
    (void)pCtx;
    pMutex->bLocked = false;
}

static const vmxDeckOsOps_t kBareMetalOs = {
    .isSchedulerRunning = osSchedulerRunning,
    .nowMs              = osNowMs,
    .delayMs            = osDelayMs,
    .enterCritical      = osEnterCritical,
    .exitCritical       = osExitCritical,
    .semCreateBinary    = osSemCreate,
    .semTake            = osSemTake,
    .semGive            = osSemGive,
    .semGiveFromIsr     = osSemGive,
    .mutexCreate        = osMutexCreate,
    .mutexLock          = osMutexLock,
    .mutexUnlock        = osMutexUnlock,
};

/* ==== Public Function Implementations ===================================== */

vmxDeckOs_t
vmxDeckBlOs
(
    void
)
{
    const vmxDeckOs_t os = {.pOps = &kBareMetalOs, .pCtx = NULL};
    return os;
}
