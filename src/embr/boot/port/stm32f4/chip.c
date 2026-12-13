/**
 * @file chip.c
 * @ingroup embr_boot_port_stm32f4
 * @brief The STM32F4's reset causes, unique ID, CRC unit, watchdog, option
 *        bytes, vector table, reset and jump, on the registers.
 */

/* ==== Application Includes ================================================ */
#include <embr/boot/port/stm32f4/chip.h>

/* ==== Library Includes ==================================================== */
#include <embr/boot/contract/mailbox.h>
#include <embr/boot/core/bl_hal.h>

/* ==== System Includes ===================================================== */
#include <stm32f4xx.h>

/* ==== Standard Library Includes =========================================== */
#include <string.h>

/* ==== Private Macros ====================================================== */

/** @brief The unique device ID (RM0383 §28.2). */
#define CHIP_UID_ADDRESS 0x1FFF7A10UL

/** @brief IWDG keys. */
#define CHIP_IWDG_KEY_START  0xCCCCU
#define CHIP_IWDG_KEY_ACCESS 0x5555U
#define CHIP_IWDG_KEY_RELOAD 0xAAAAU

/** @brief Vector table entries copied to RAM: enough for any STM32F4 (16
 *         core + up to 98 IRQs), and 512 bytes, VTOR's alignment. */
#define CHIP_VECTOR_COUNT 128U

/* ==== Private Variables =================================================== */

/** @brief The vector table in RAM. */
__attribute__((aligned(512))) static uint32_t s_ramVectors[CHIP_VECTOR_COUNT];

/* ==== Public Function Implementations ===================================== */

uint32_t
embrBootPortChipTakeResetCause
(
    void
)
{
    const uint32_t csr   = RCC->CSR;
    uint32_t       cause = 0U;
    if ((csr & (RCC_CSR_PORRSTF | RCC_CSR_BORRSTF)) != 0U)
    {
        cause |= EMBR_BOOT_RESET_POWER;
    }
    if ((csr & RCC_CSR_SFTRSTF) != 0U)
    {
        cause |= EMBR_BOOT_RESET_SOFTWARE;
    }
    if ((csr & (RCC_CSR_IWDGRSTF | RCC_CSR_WWDGRSTF)) != 0U)
    {
        cause |= EMBR_BOOT_RESET_WATCHDOG;
    }
    if (((csr & RCC_CSR_PINRSTF) != 0U) && (cause == 0U))
    {
        /* Every reset also pulls NRST, so PIN alone means the pin. */
        cause |= EMBR_BOOT_RESET_PIN;
    }
    RCC->CSR |= RCC_CSR_RMVF;
    return cause;
}

void
embrBootPortChipUid
(
    uint8_t uid[12]
)
{
    (void)memcpy(uid, (const void *)CHIP_UID_ADDRESS, 12U);
}

uint32_t
embrBootPortChipCrc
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
            embrBootPortChipWatchdogKick();
        }
    }
    const uint32_t crc  = CRC->DR;
    RCC->AHB1ENR       &= ~RCC_AHB1ENR_CRCEN;
    return crc;
}

void
embrBootPortChipWatchdogStart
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
embrBootPortChipWatchdogKick
(
    void
)
{
    /* Harmless while the watchdog is stopped; an app inherits it running. */
    IWDG->KR = CHIP_IWDG_KEY_RELOAD;
}

uint32_t
embrBootPortChipOptionBytes
(
    void
)
{
    const uint32_t optcr = FLASH->OPTCR;
    const uint32_t wrp =
        (~(optcr >> FLASH_OPTCR_nWRP_Pos)) & EMBR_BOOT_OPT_WRP_MASK;
    const uint32_t bor =
        (optcr >> FLASH_OPTCR_BOR_LEV_Pos) & EMBR_BOOT_OPT_BOR_MASK;
    const uint32_t rdp = (optcr >> FLASH_OPTCR_RDP_Pos) & 0xFFU;
    return wrp | (bor << EMBR_BOOT_OPT_BOR_SHIFT) |
           (rdp << EMBR_BOOT_OPT_RDP_SHIFT);
}

void
embrBootPortChipVectorsToRam
(
    uint32_t flashBase
)
{
    (void)memcpy(s_ramVectors, (const void *)flashBase, sizeof(s_ramVectors));
    SCB->VTOR = (uint32_t)s_ramVectors;
    __DSB();
    __ISB();
}

_Noreturn void
embrBootPortChipReset
(
    void
)
{
    NVIC_SystemReset();
}

_Noreturn void
embrBootPortChipJump
(
    uint32_t vectorTable,
    uint32_t sp,
    uint32_t entry
)
{
    __disable_irq();
    SysTick->CTRL = 0U;
    SysTick->LOAD = 0U;
    SysTick->VAL  = 0U;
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
