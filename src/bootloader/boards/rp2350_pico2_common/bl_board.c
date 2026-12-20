/**
 * @file bl_board.c
 * @brief The Raspberry Pi Pico 2 (RP2350)'s flash map for the bootloader.
 */

/* ==== Library Includes ==================================================== */

#include <embr/boot/contract/slot_layout.h>

/* ==== Application Includes ================================================ */

#include <vmxdeck/bootloader_board/bl_board.h>

/* ==== Compile-Time Checks ================================================= */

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

#define RP2350_SECTOR_1(base)                                                  \
    {(base), 0x10000000UL + ((uint32_t)(base) * 4096UL), 4096UL}
#define RP2350_SECTORS_4(base)                                                 \
    RP2350_SECTOR_1((base) + 0U), RP2350_SECTOR_1((base) + 1U),                \
        RP2350_SECTOR_1((base) + 2U), RP2350_SECTOR_1((base) + 3U)
#define RP2350_SECTORS_16(base)                                                \
    RP2350_SECTORS_4((base) + 0U), RP2350_SECTORS_4((base) + 4U),              \
        RP2350_SECTORS_4((base) + 8U), RP2350_SECTORS_4((base) + 12U)
#define RP2350_SECTORS_64(base)                                                \
    RP2350_SECTORS_16((base) + 0U), RP2350_SECTORS_16((base) + 16U),           \
        RP2350_SECTORS_16((base) + 32U), RP2350_SECTORS_16((base) + 48U)
#define RP2350_SECTORS_256(base)                                               \
    RP2350_SECTORS_64((base) + 0U), RP2350_SECTORS_64((base) + 64U),           \
        RP2350_SECTORS_64((base) + 128U), RP2350_SECTORS_64((base) + 192U)

/* ==== Private Variables =================================================== */

static const embrBootSector_t kSectors[VMXDECK_BL_SECTOR_COUNT] = {
    RP2350_SECTORS_256(0U),
    RP2350_SECTORS_256(256U),
    RP2350_SECTORS_256(512U),
    RP2350_SECTORS_256(768U),
};

static const embrBootLayout_t kLayout = {
    .pSectors            = kSectors,
    .sectorCount         = VMXDECK_BL_SECTOR_COUNT,
    .slotFirstSector     = VMXDECK_BL_SLOT_FIRST_SECTOR,
    .slotAddress         = VMXDECK_BL_SLOT_ADDRESS,
    .slotSize            = VMXDECK_BL_SLOT_SIZE,
    .stateAddress        = VMXDECK_BL_STATE_ADDRESS,
    .stateSectorIndex    = VMXDECK_BL_STATE_SECTOR_INDEX,
    .programGranuleBytes = 256U,
    .stateWordStride     = 256U,
    .bStrictEcc          = false,
    .arch                = VMXDECK_BL_ARCH,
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
