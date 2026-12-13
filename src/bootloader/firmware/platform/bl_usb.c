/**
 * @file bl_usb.c
 * @ingroup vmxdeck_bl_platform
 * @brief Bare-metal clocks, tick and USB CDC on the deck's HAL and USB stack.
 *
 * The CDC driver (client_drivers/serial_usb) waits on semaphores through an
 * OS interface. Without an RTOS those become flags set from the USB interrupt
 * and polled against the tick, which is what this file supplies.
 */

/* ==== Application Includes ================================================ */
#include <vmxdeck/bl_platform/bl_chip.h>
#include <vmxdeck/bl_platform/bl_usb.h>

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_hal/system.h>
#include <vmxdeck/client_hal/timebase.h>
#include <vmxdeck/client_hal/usb_pcd.h>
#include <vmxdeck/client_os/os.h>
#include <vmxdeck/drivers/serial_usb.h>

/* ==== System Includes ===================================================== */
#include <stm32f4xx.h>

/* ==== Standard Library Includes =========================================== */
#include <string.h>

/* ==== Private Macros ====================================================== */

/** @brief Semaphores and mutexes the CDC driver may ask for. */
#define USB_SYNC_POOL 4U
/** @brief bcdDevice offset in the device descriptor. */
#define USB_DESC_BCD_DEVICE 12U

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

static vmxDeckHalTimebaseObj_t s_timebase;
static vmxDeckSerialUsbDev_t   s_serial;
static bool                    s_bUsbStarted = false;
static struct vmxDeckOsSem     s_sems[USB_SYNC_POOL];
static struct vmxDeckOsMutex   s_mutexes[USB_SYNC_POOL];
static uint32_t                s_semCount   = 0U;
static uint32_t                s_mutexCount = 0U;

/* ==== Interrupt Handlers ================================================== */

void TIM1_TRG_COM_TIM11_IRQHandler(void);
void OTG_FS_IRQHandler(void);

void
TIM1_TRG_COM_TIM11_IRQHandler
(
    void
)
{
    vmxDeckHalTimebaseIrqHandler(&s_timebase);
}

void
OTG_FS_IRQHandler
(
    void
)
{
    if (s_bUsbStarted)
    {
        vmxDeckSerialUsbIrqHandler(&s_serial);
    }
}

/* ==== Bare-Metal OS Interface ============================================= */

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
    if (s_semCount >= USB_SYNC_POOL)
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
    if (s_mutexCount >= USB_SYNC_POOL)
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

bool
vmxDeckBlClockInit
(
    void
)
{
    /* 25 MHz HSE -> PLL -> 96 MHz SYSCLK; 48 MHz APB1 and USB (PLLQ). */
    static const vmxDeckHalClockConfig_t kClock = {
        .pllM            = 25U,
        .pllN            = 192U,
        .pllP            = 2U,
        .pllQ            = 4U,
        .ahbDiv          = 1U,
        .apb1Div         = 2U,
        .apb2Div         = 1U,
        .flashWaitStates = 3U,
        .voltageScale    = 1U,
    };
    static const vmxDeckHalTimebaseConfig_t kTick = {
        .timerId = 11U,
        .tickHz  = 1000U,
    };
    vmxDeckHalTimebaseBind(&s_timebase, &kTick);
    return vmxDeckHalSystemInit() && vmxDeckHalSystemClockInit(&kClock);
}

uint32_t
vmxDeckBlNowMs
(
    void
)
{
    return vmxDeckHalSystemGetTickMs();
}

bool
vmxDeckBlUsbStart
(
    const vmxDeckBlUsbIdentity_t *pIdentity
)
{
    static const vmxDeckHalUsbPcdConfig_t kPcd = {
        .usb = VMXDECK_USB_OTG_FS,
        .pinDm =
            {
                .port      = VMXDECK_GPIO_PORT_A,
                .pin       = 11U, /* PA11: OTG_FS_DM */
                .pull      = VMXDECK_GPIO_PULL_NONE,
                .speed     = VMXDECK_GPIO_SPEED_VERY_HIGH,
                .alternate = 10U,
            },
        .pinDp =
            {
                .port      = VMXDECK_GPIO_PORT_A,
                .pin       = 12U, /* PA12: OTG_FS_DP */
                .pull      = VMXDECK_GPIO_PULL_NONE,
                .speed     = VMXDECK_GPIO_SPEED_VERY_HIGH,
                .alternate = 10U,
            },
        .irqPrio    = 6U,
        .pCallbacks = NULL,
        .pCbCtx     = NULL,
    };
    const vmxDeckSerialUsbConfig_t config = {
        .pPcdCfg       = &kPcd,
        .os            = {.pOps = &kBareMetalOs, .pCtx = NULL},
        .vid           = pIdentity->vid,
        .pid           = pIdentity->pid,
        .pManufacturer = pIdentity->pManufacturer,
        .pProduct      = pIdentity->pProduct,
        .pSerialPrefix = pIdentity->pSerialPrefix,
    };
    if (!vmxDeckSerialUsbInit(&s_serial, &config))
    {
        return false;
    }
    /* The driver builds the descriptor with bcdDevice 2.00; the host
     * enumerates later, from the interrupt, so patching it here is in time. */
    s_serial.deviceDesc[USB_DESC_BCD_DEVICE] =
        (uint8_t)(pIdentity->bcdDevice & 0xFFU);
    s_serial.deviceDesc[USB_DESC_BCD_DEVICE + 1U] =
        (uint8_t)(pIdentity->bcdDevice >> 8U);
    s_bUsbStarted = true;
    return true;
}

size_t
vmxDeckBlUsbRead
(
    uint8_t *pDst,
    size_t   maxLen
)
{
    return s_bUsbStarted ? vmxDeckSerialUsbRead(&s_serial, pDst, maxLen) : 0U;
}

bool
vmxDeckBlUsbWrite
(
    const uint8_t *pData,
    size_t         len
)
{
    if (!s_bUsbStarted)
    {
        return false;
    }
    while (len > 0U)
    {
        const size_t n =
            (len < VMXDECK_USB_TX_BUF_SIZE) ? len : VMXDECK_USB_TX_BUF_SIZE;
        if (!vmxDeckSerialUsbWrite(&s_serial, pData, n))
        {
            return false;
        }
        pData += n;
        len   -= n;
    }
    return true;
}

uint32_t
vmxDeckBlUsbBaud
(
    void
)
{
    const uint8_t *pCoding = s_serial.lineCoding;
    return (uint32_t)pCoding[0] | ((uint32_t)pCoding[1] << 8U) |
           ((uint32_t)pCoding[2] << 16U) | ((uint32_t)pCoding[3] << 24U);
}

bool
vmxDeckBlUsbDtr
(
    void
)
{
    return s_bUsbStarted && s_serial.bUsbDtr;
}

bool
vmxDeckBlUsbTakeTouch
(
    void
)
{
    if (!s_bUsbStarted)
    {
        return false;
    }
    const uint32_t events = vmxDeckSerialUsbTakeEvents(&s_serial);
    return ((events & VMXDECK_USB_EVENT_DTR_DROPPED) != 0U) &&
           (vmxDeckBlUsbBaud() == 1200U);
}

void
vmxDeckBlUsbStop
(
    void
)
{
    __disable_irq();
    if (s_bUsbStarted)
    {
        /* Soft-disconnect so the host sees the device leave at once. */
        USB_OTG_DeviceTypeDef *pDevice =
            (USB_OTG_DeviceTypeDef *)(USB_OTG_FS_PERIPH_BASE +
                                      USB_OTG_DEVICE_BASE);
        pDevice->DCTL |= USB_OTG_DCTL_SDIS;
        vmxDeckBlChipDelayAtResetClock(5U);
        NVIC_DisableIRQ(OTG_FS_IRQn);
        RCC->AHB2RSTR |= RCC_AHB2RSTR_OTGFSRST;
        RCC->AHB2RSTR &= ~RCC_AHB2RSTR_OTGFSRST;
        s_bUsbStarted  = false;
    }
    NVIC_DisableIRQ(TIM1_TRG_COM_TIM11_IRQn);
}
