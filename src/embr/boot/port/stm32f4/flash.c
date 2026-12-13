/**
 * @file flash.c
 * @ingroup embr_boot_port_stm32f4
 * @brief Register-level word programming and sector erase (RM0383 §3.5),
 *        limited to the slot of the board's layout.
 */

/* ==== Application Includes ================================================ */
#include <embr/boot/port/stm32f4/flash.h>

/* ==== System Includes ===================================================== */
#include <stm32f4xx.h>

/* ==== Private Macros ====================================================== */

#define FLASH_KEY1 0x45670123UL
#define FLASH_KEY2 0xCDEF89ABUL
#define FLASH_ERRORS                                                           \
    (FLASH_SR_WRPERR | FLASH_SR_PGAERR | FLASH_SR_PGPERR | FLASH_SR_PGSERR |   \
     FLASH_SR_SOP | FLASH_SR_RDERR)

/* ==== Private Function Implementations ==================================== */

static void
flashUnlock
(
    void
)
{
    if ((FLASH->CR & FLASH_CR_LOCK) != 0U)
    {
        FLASH->KEYR = FLASH_KEY1;
        FLASH->KEYR = FLASH_KEY2;
    }
}

static void
flashWaitIdle
(
    void
)
{
    while ((FLASH->SR & FLASH_SR_BSY) != 0U)
    {
    }
}

/** @brief Drops stale lines from the ART caches after an erase or program. */
static void
flashFlushCaches
(
    void
)
{
    const uint32_t acr = FLASH->ACR;
    FLASH->ACR         = acr & ~(FLASH_ACR_DCEN | FLASH_ACR_ICEN);
    FLASH->ACR = (acr & ~(FLASH_ACR_DCEN | FLASH_ACR_ICEN)) | FLASH_ACR_DCRST |
                 FLASH_ACR_ICRST;
    FLASH->ACR = acr & ~(FLASH_ACR_DCRST | FLASH_ACR_ICRST);
}

/** @brief Locks the controller and reports the last operation's errors. */
static bool
flashFinish
(
    void
)
{
    const uint32_t sr = FLASH->SR;
    FLASH->CR         = FLASH_CR_LOCK;
    FLASH->SR         = FLASH_ERRORS;
    flashFlushCaches();
    return (sr & FLASH_ERRORS) == 0U;
}

/* ==== Public Function Implementations ===================================== */

bool
embrBootPortFlashProgramWord
(
    const embrBootLayout_t *pLayout,
    uint32_t                address,
    uint32_t                value
)
{
    if ((address < pLayout->slotAddress) ||
        (address >= (pLayout->slotAddress + pLayout->slotSize)) ||
        ((address & 3U) != 0U))
    {
        return false;
    }
    flashWaitIdle();
    flashUnlock();
    FLASH->SR                     = FLASH_ERRORS;
    FLASH->CR                     = FLASH_CR_PSIZE_1 | FLASH_CR_PG;
    *(volatile uint32_t *)address = value;
    __DSB();
    flashWaitIdle();
    return flashFinish();
}

bool
embrBootPortFlashEraseStart
(
    const embrBootLayout_t *pLayout,
    uint8_t                 sectorNumber
)
{
    bool bInSlot = false;
    for (uint8_t i = pLayout->slotFirstSector; i < pLayout->sectorCount; ++i)
    {
        bInSlot = bInSlot || (pLayout->pSectors[i].index == sectorNumber);
    }
    if (!bInSlot)
    {
        return false;
    }
    flashWaitIdle();
    flashUnlock();
    FLASH->SR = FLASH_ERRORS;
    /* Whole-register writes, STRT again with SER and SNB: some models (and
     * Renode) only see the sector fields in the same write as STRT. */
    const uint32_t cr = FLASH_CR_PSIZE_1 | FLASH_CR_SER |
                        ((uint32_t)sectorNumber << FLASH_CR_SNB_Pos);
    FLASH->CR         = cr;
    FLASH->CR         = cr | FLASH_CR_STRT;
    return true;
}

embrBootEraseState_t
embrBootPortFlashErasePoll
(
    void
)
{
    if ((FLASH->SR & FLASH_SR_BSY) != 0U)
    {
        return EMBR_BOOT_ERASE_BUSY;
    }
    return flashFinish() ? EMBR_BOOT_ERASE_DONE : EMBR_BOOT_ERASE_ERROR;
}
