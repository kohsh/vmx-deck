/**
 * @file bl_board.c
 * @brief The WeAct STM32G474CE's flash map for the bootloader.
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

/* ==== Private Macros ====================================================== */

#define G4_SECTOR_1(base)                                                      \
    {(base), 0x08000000UL + ((uint32_t)(base) * 2048UL), 2048UL}
#define G4_SECTORS_4(base)                                                     \
    G4_SECTOR_1((base) + 0U), G4_SECTOR_1((base) + 1U),                        \
        G4_SECTOR_1((base) + 2U), G4_SECTOR_1((base) + 3U)
#define G4_SECTORS_16(base)                                                    \
    G4_SECTORS_4((base) + 0U), G4_SECTORS_4((base) + 4U),                      \
        G4_SECTORS_4((base) + 8U), G4_SECTORS_4((base) + 12U)
#define G4_SECTORS_64(base)                                                    \
    G4_SECTORS_16((base) + 0U), G4_SECTORS_16((base) + 16U),                   \
        G4_SECTORS_16((base) + 32U), G4_SECTORS_16((base) + 48U)

/* ==== Private Variables =================================================== */

static const embrBootSector_t kSectors[VMXDECK_BL_SECTOR_COUNT] = {
    G4_SECTORS_64(0U),
    G4_SECTORS_64(64U),
    G4_SECTORS_64(128U),
    G4_SECTORS_64(192U),
};

static const embrBootLayout_t kLayout = {
    .pSectors            = kSectors,
    .sectorCount         = VMXDECK_BL_SECTOR_COUNT,
    .slotFirstSector     = VMXDECK_BL_SLOT_FIRST_SECTOR,
    .slotAddress         = VMXDECK_BL_SLOT_ADDRESS,
    .slotSize            = VMXDECK_BL_SLOT_SIZE,
    .stateAddress        = VMXDECK_BL_SLOT_ADDRESS + EMBR_BOOT_SLOT_OFF_STATE,
    .stateSectorIndex    = UINT32_MAX,
    .programGranuleBytes = 8U,
    .stateWordStride     = 8U,
    .bStrictEcc          = true,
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
