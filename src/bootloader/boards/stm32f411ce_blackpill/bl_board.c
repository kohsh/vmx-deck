/**
 * @file bl_board.c
 * @brief The STM32F411CE Black Pill's flash map for the bootloader.
 */

/* ==== Application Includes ================================================ */

#include <vmxdeck/bootloader_board/bl_board.h>

/* ==== Private Variables =================================================== */

static const vmxDeckBlSector_t kSectors[VMXDECK_BL_SECTOR_COUNT] = {
    {0U, 0x08000000UL, 16UL * 1024UL},  {1U, 0x08004000UL, 16UL * 1024UL},
    {2U, 0x08008000UL, 16UL * 1024UL},  {3U, 0x0800C000UL, 16UL * 1024UL},
    {4U, 0x08010000UL, 64UL * 1024UL},  {5U, 0x08020000UL, 128UL * 1024UL},
    {6U, 0x08040000UL, 128UL * 1024UL}, {7U, 0x08060000UL, 128UL * 1024UL},
};

static const vmxDeckBlLayout_t kLayout = {
    .pSectors        = kSectors,
    .sectorCount     = VMXDECK_BL_SECTOR_COUNT,
    .slotFirstSector = VMXDECK_BL_SLOT_FIRST_SECTOR,
    .slotAddress     = VMXDECK_BL_SLOT_ADDRESS,
    .slotSize        = VMXDECK_BL_SLOT_SIZE,
    .ramStart        = VMXDECK_BL_RAM_START,
    .mailboxAddress  = VMXDECK_BL_MAILBOX_ADDRESS,
};

/* ==== Public Function Implementations ===================================== */

const vmxDeckBlLayout_t *
vmxDeckBlBoardLayout
(
    void
)
{
    return &kLayout;
}
