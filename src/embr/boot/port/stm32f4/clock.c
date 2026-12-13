/**
 * @file clock.c
 * @ingroup embr_boot_port_stm32f4
 * @brief HSE and PLL start-up (RM0383 §6) and the SysTick millisecond.
 */

/* ==== Application Includes ================================================ */
#include <embr/boot/port/stm32f4/clock.h>

/* ==== System Includes ===================================================== */
#include <stm32f4xx.h>

/* ==== Private Macros ====================================================== */

/** @brief The reset clock (HSI). */
#define CLOCK_RESET_HZ 16000000UL

/** @brief Polls of a ready flag before giving up (well over HSE's 2 ms). */
#define CLOCK_READY_POLLS 2000000UL

/* ==== Private Variables =================================================== */

static volatile uint32_t s_ms           = 0U;
static bool              s_bInterrupted = false;

/* ==== Interrupt Handlers ================================================== */

void SysTick_Handler(void);

void
SysTick_Handler
(
    void
)
{
    s_ms = s_ms + 1U;
}

/* ==== Private Function Implementations ==================================== */

/** @brief Waits for @p mask in @p *pReg to read @p want; false on time-out. */
static bool
clockWait
(
    const volatile uint32_t *pReg,
    uint32_t                 mask,
    uint32_t                 want
)
{
    for (uint32_t i = 0U; i < CLOCK_READY_POLLS; ++i)
    {
        if ((*pReg & mask) == want)
        {
            return true;
        }
    }
    return false;
}

/** @brief The PPRE field for an APB divider of @p div. */
static uint32_t
clockApbBits
(
    uint8_t div
)
{
    uint32_t bits = 0U; /* not divided */
    for (uint8_t d = 2U; d <= div; d = (uint8_t)(d * 2U))
    {
        bits = (bits == 0U) ? 4U : (bits + 1U);
    }
    return bits;
}

/* ==== Public Function Implementations ===================================== */

void
embrBootPortClockStartAtReset
(
    void
)
{
    SysTick->LOAD  = (CLOCK_RESET_HZ / 1000U) - 1U;
    SysTick->VAL   = 0U;
    SysTick->CTRL  = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
    s_bInterrupted = false;
}

bool
embrBootPortClockInit
(
    const embrBootClock_t *pClock
)
{
    SysTick->CTRL  = 0U;
    RCC->CR       |= RCC_CR_HSEON;
    if (!clockWait(&RCC->CR, RCC_CR_HSERDY, RCC_CR_HSERDY))
    {
        return false;
    }
    RCC->APB1ENR |= RCC_APB1ENR_PWREN;
    (void)RCC->APB1ENR;
    PWR->CR    |= PWR_CR_VOS; /* scale 1 */
    FLASH->ACR  = (uint32_t)pClock->flashLatency | FLASH_ACR_PRFTEN |
                  FLASH_ACR_ICEN | FLASH_ACR_DCEN;
    RCC->PLLCFGR =
        (uint32_t)pClock->pllM |
        ((uint32_t)pClock->pllN << RCC_PLLCFGR_PLLN_Pos) |
        ((((uint32_t)pClock->pllP / 2U) - 1U) << RCC_PLLCFGR_PLLP_Pos) |
        RCC_PLLCFGR_PLLSRC_HSE |
        ((uint32_t)pClock->pllQ << RCC_PLLCFGR_PLLQ_Pos);
    RCC->CR |= RCC_CR_PLLON;
    if (!clockWait(&RCC->CR, RCC_CR_PLLRDY, RCC_CR_PLLRDY))
    {
        return false;
    }
    RCC->CFGR =
        (RCC->CFGR &
         ~(RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2 | RCC_CFGR_SW)) |
        (clockApbBits(pClock->apb1Div) << RCC_CFGR_PPRE1_Pos) | RCC_CFGR_SW_PLL;
    if (!clockWait(&RCC->CFGR, RCC_CFGR_SWS, RCC_CFGR_SWS_PLL))
    {
        return false;
    }
    s_ms           = 0U;
    s_bInterrupted = true;
    SysTick->LOAD  = (pClock->sysclkHz / 1000U) - 1U;
    SysTick->VAL   = 0U;
    NVIC_SetPriority(SysTick_IRQn, (1UL << __NVIC_PRIO_BITS) - 1UL);
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk |
                    SysTick_CTRL_ENABLE_Msk;
    return true;
}

uint32_t
embrBootPortClockNowMs
(
    void
)
{
    if (!s_bInterrupted && ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) != 0U))
    {
        s_ms = s_ms + 1U;
    }
    return s_ms;
}

void
embrBootPortClockDelayMs
(
    uint32_t ms
)
{
    const uint32_t start = embrBootPortClockNowMs();
    while ((uint32_t)(embrBootPortClockNowMs() - start) < ms)
    {
    }
}

void
embrBootPortClockStop
(
    void
)
{
    SysTick->CTRL = 0U;
    SysTick->LOAD = 0U;
    SysTick->VAL  = 0U;
}
