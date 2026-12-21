/**
 * @file bl_board.c
 * @ingroup vmxdeck_bootloader_board
 * @brief An STM32 board's flash map for the bootloader (its sectors and
 *        program granule from its bl_board_params.h).
 */

/* ==== Library Includes ==================================================== */

#include <embr/boot/contract/slot_layout.h>

/* ==== Application Includes ================================================ */

#include <vmxdeck/bootloader_board/bl_board.h>

/* ==== Compile-Time Checks ================================================= */

/* The apps' link map (flash_map.cmake, passed in as VMXDECK_FLASH_*) must
 * match the bootloader's. */
_Static_assert(
    VMXDECK_FLASH_SLOT_ADDRESS == VMXDECK_BL_SLOT_ADDRESS,
    "slot address"
);
_Static_assert(VMXDECK_FLASH_SLOT_SIZE == VMXDECK_BL_SLOT_SIZE, "slot size");
_Static_assert(VMXDECK_FLASH_RAM_ADDRESS == VMXDECK_BL_RAM_START, "RAM start");
_Static_assert(VMXDECK_FLASH_RAM_SIZE == VMXDECK_BL_RAM_SIZE, "RAM size");
_Static_assert(VMXDECK_FLASH_BOARD_ID == VMXDECK_BL_BOARD_ID, "board ID");
_Static_assert(
    VMXDECK_FLASH_INFO_BLOCK_ADDRESS == VMXDECK_BL_INFO_BLOCK_ADDRESS,
    "info block address"
);

/* ==== Private Variables =================================================== */

static const embrBootSector_t kSectors[VMXDECK_BL_SECTOR_COUNT] =
    VMXDECK_BL_SECTORS;

static const embrBootLayout_t kLayout = {
    .pSectors            = kSectors,
    .sectorCount         = VMXDECK_BL_SECTOR_COUNT,
    .slotFirstSector     = VMXDECK_BL_SLOT_FIRST_SECTOR,
    .slotAddress         = VMXDECK_BL_SLOT_ADDRESS,
    .slotSize            = VMXDECK_BL_SLOT_SIZE,
    .stateAddress        = VMXDECK_BL_SLOT_ADDRESS + EMBR_BOOT_SLOT_OFF_STATE,
    .stateSectorIndex    = UINT32_MAX,
    .programGranuleBytes = VMXDECK_BL_PROGRAM_GRANULE,
    .stateWordStride     = VMXDECK_BL_PROGRAM_GRANULE,
    .bStrictEcc          = VMXDECK_BL_STRICT_ECC,
    .arch                = EMBR_BOOT_ARCH_ARM_CORTEX_M,
    .ramStart            = VMXDECK_BL_RAM_START,
    .mailboxAddress      = VMXDECK_BL_MAILBOX_ADDRESS,
};

/* ==== Public Function Implementations ===================================== */

const embrBootLayout_t *
vmxDeckBlBoardLayout
(
    void
)
{
    return &kLayout;
}
