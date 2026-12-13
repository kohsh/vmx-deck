/**
 * @file bl_chip.c
 * @ingroup vmxdeck_bl_platform
 * @brief STM32F411 chip services, register level.
 */

/* ==== Application Includes ================================================ */
#include <vmxdeck/bl_platform/bl_chip.h>

/* ==== Library Includes ==================================================== */
#include <vmxdeck/boot_contract/mailbox.h>
#include <vmxdeck/bootloader_core/bl_hal.h>

/* ==== System Includes ===================================================== */
#include <stm32f4xx.h>

/* ==== Standard Library Includes =========================================== */
#include <string.h>

/* ==== Private Macros ====================================================== */

/** @brief The unique device ID. */
#define CHIP_UID_ADDRESS 0x1FFF7A10UL
/** @brief The knob button: PB3 (encoder 2 switch). */
#define CHIP_BUTTON_PIN 3U
/** @brief IWDG keys. */
#define CHIP_IWDG_KEY_START  0xCCCCU
#define CHIP_IWDG_KEY_ACCESS 0x5555U
#define CHIP_IWDG_KEY_RELOAD 0xAAAAU

/* ==== Public Function Implementations ===================================== */

uint32_t
vmxDeckBlChipTakeResetCause
(
    void
)
{
    const uint32_t csr   = RCC->CSR;
    uint32_t       cause = 0U;
    if ((csr & (RCC_CSR_PORRSTF | RCC_CSR_BORRSTF)) != 0U)
    {
        cause |= VMXDECK_RESET_POWER;
    }
    if ((csr & RCC_CSR_SFTRSTF) != 0U)
    {
        cause |= VMXDECK_RESET_SOFTWARE;
    }
    if ((csr & (RCC_CSR_IWDGRSTF | RCC_CSR_WWDGRSTF)) != 0U)
    {
        cause |= VMXDECK_RESET_WATCHDOG;
    }
    if ((csr & RCC_CSR_PINRSTF) != 0U && cause == 0U)
    {
        /* Every reset also pulls NRST, so PIN alone means the pin. */
        cause |= VMXDECK_RESET_PIN;
    }
    RCC->CSR |= RCC_CSR_RMVF;
    return cause;
}

void
vmxDeckBlChipUid
(
    uint8_t uid[12]
)
{
    (void)memcpy(uid, (const void *)CHIP_UID_ADDRESS, 12U);
}

uint32_t
vmxDeckBlChipCrc
(
    uint32_t address,
    uint32_t len
)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_CRCEN;
    (void)RCC->AHB1ENR;
    CRC->CR                        = CRC_CR_RESET;
    const volatile uint32_t *pWord = (const volatile uint32_t *)address;
    for (uint32_t i = 0U; i < (len / 4U); ++i)
    {
        CRC->DR = pWord[i];
        if ((i & 0x3FFFU) == 0U)
        {
            vmxDeckBlChipWatchdogKick();
        }
    }
    const uint32_t crc  = CRC->DR;
    RCC->AHB1ENR       &= ~RCC_AHB1ENR_CRCEN;
    return crc;
}

void
vmxDeckBlChipWatchdogStart
(
    uint32_t timeoutMs
)
{
    /* LSI about 32 kHz, prescaler 64: 0.5 kHz, so reload = ms / 2. */
    uint32_t reload = timeoutMs / 2U;
    if (reload > 0xFFFU)
    {
        reload = 0xFFFU;
    }
    IWDG->KR  = CHIP_IWDG_KEY_START;
    IWDG->KR  = CHIP_IWDG_KEY_ACCESS;
    IWDG->PR  = 4U; /* /64 */
    IWDG->RLR = reload;
    IWDG->KR  = CHIP_IWDG_KEY_RELOAD;
}

void
vmxDeckBlChipWatchdogKick
(
    void
)
{
    /* Harmless while the watchdog is stopped; an app inherits it running. */
    IWDG->KR = CHIP_IWDG_KEY_RELOAD;
}

void
vmxDeckBlChipButtonInit
(
    void
)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN;
    (void)RCC->AHB1ENR;
    GPIOB->MODER &= ~(3UL << (2U * CHIP_BUTTON_PIN));
    GPIOB->PUPDR  = (GPIOB->PUPDR & ~(3UL << (2U * CHIP_BUTTON_PIN))) |
                    (1UL << (2U * CHIP_BUTTON_PIN));
}

bool
vmxDeckBlChipButtonDown
(
    void
)
{
    return (GPIOB->IDR & (1UL << CHIP_BUTTON_PIN)) == 0U;
}

uint32_t
vmxDeckBlChipOptionBytes
(
    void
)
{
    const uint32_t optcr = FLASH->OPTCR;
    const uint32_t wrp =
        (~(optcr >> FLASH_OPTCR_nWRP_Pos)) & VMXDECK_BL_OPT_WRP_MASK;
    const uint32_t bor =
        (optcr >> FLASH_OPTCR_BOR_LEV_Pos) & VMXDECK_BL_OPT_BOR_MASK;
    const uint32_t rdp = (optcr >> FLASH_OPTCR_RDP_Pos) & 0xFFU;
    return wrp | (bor << VMXDECK_BL_OPT_BOR_SHIFT) |
           (rdp << VMXDECK_BL_OPT_RDP_SHIFT);
}

_Noreturn void
vmxDeckBlChipReset
(
    void
)
{
    NVIC_SystemReset();
}

_Noreturn void
vmxDeckBlChipJump
(
    uint32_t vectorTable,
    uint32_t sp,
    uint32_t entry
)
{
    __disable_irq();
    SysTick->CTRL = 0U;
    for (uint32_t i = 0U; i < 8U; ++i)
    {
        NVIC->ICER[i] = 0xFFFFFFFFU;
        NVIC->ICPR[i] = 0xFFFFFFFFU;
    }
    SCB->VTOR = vectorTable;
    __DSB();
    __ISB();
    __set_MSP(sp);
    __enable_irq();
    ((void (*)(void))entry)();
    for (;;)
    {
    }
}

void
vmxDeckBlChipDelayAtResetClock
(
    uint32_t ms
)
{
    /* About 4 cycles per pass at 16 MHz. */
    for (volatile uint32_t i = 0U; i < (ms * 4000U); ++i)
    {
    }
}
