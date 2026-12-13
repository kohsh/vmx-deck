/**
 * @file bl_flash.c
 * @ingroup vmxdeck_bl_platform
 * @brief Flash programming and erase with a slot-only whitelist.
 */

/* ==== Application Includes ================================================ */
#include <vmxdeck/bl_platform/bl_flash.h>

/* ==== Library Includes ==================================================== */
#include <vmxdeck/bootloader_board/bl_board.h>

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

static bool
flashInSlot
(
    uint32_t address
)
{
    return (address >= VMXDECK_BL_SLOT_ADDRESS) &&
           (address < (VMXDECK_BL_SLOT_ADDRESS + VMXDECK_BL_SLOT_SIZE));
}

/* ==== Public Function Implementations ===================================== */

bool
vmxDeckBlFlashProgramWord
(
    uint32_t address,
    uint32_t value
)
{
    if (!flashInSlot(address) || ((address & 3U) != 0U))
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
    const uint32_t sr = FLASH->SR;
    FLASH->CR         = FLASH_CR_LOCK;
    FLASH->SR         = FLASH_ERRORS;
    flashFlushCaches();
    return (sr & FLASH_ERRORS) == 0U;
}

bool
vmxDeckBlFlashEraseStart
(
    uint8_t sectorIndex
)
{
    if ((sectorIndex < VMXDECK_BL_SLOT_FIRST_SECTOR) ||
        (sectorIndex >= VMXDECK_BL_SECTOR_COUNT))
    {
        return false;
    }
    flashWaitIdle();
    flashUnlock();
    FLASH->SR = FLASH_ERRORS;
    /* Whole-register writes, STRT again with SER and SNB: some models (and
     * Renode) only see the sector fields in the same write as STRT. */
    const uint32_t cr = FLASH_CR_PSIZE_1 | FLASH_CR_SER |
                        ((uint32_t)sectorIndex << FLASH_CR_SNB_Pos);
    FLASH->CR         = cr;
    FLASH->CR         = cr | FLASH_CR_STRT;
    return true;
}

vmxDeckBlEraseState_t
vmxDeckBlFlashErasePoll
(
    void
)
{
    if ((FLASH->SR & FLASH_SR_BSY) != 0U)
    {
        return VMXDECK_BL_ERASE_BUSY;
    }
    const uint32_t sr = FLASH->SR;
    FLASH->CR         = FLASH_CR_LOCK;
    FLASH->SR         = FLASH_ERRORS;
    flashFlushCaches();
    return ((sr & FLASH_ERRORS) == 0U) ? VMXDECK_BL_ERASE_DONE
                                       : VMXDECK_BL_ERASE_ERROR;
}
