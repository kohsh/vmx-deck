/**
 * @file bl_board.c
 * @ingroup vmxdeck_bootloader_board
 * @brief An ESP32 board's flash map for the bootloader: the
 *        state sector, then the slot's 4 KB sectors.
 */

/* ==== Library Includes ==================================================== */

#include <embr/boot/contract/slot_layout.h>

/* ==== Application Includes ================================================ */

#include <vmxdeck/bootloader_board/bl_board.h>

/* ==== Standard Library Includes =========================================== */

#include <stdbool.h>

/* ==== Compile-Time Checks ================================================= */

/* flash_map.cmake's values come in as VMXDECK_FLASH_* (not in ESP-IDF's
 * 2nd-stage bootloader, which compiles this file too). */
#ifdef VMXDECK_FLASH_SLOT_ADDRESS
_Static_assert(
    VMXDECK_FLASH_SLOT_ADDRESS == VMXDECK_BL_SLOT_ADDRESS,
    "slot address"
);
_Static_assert(VMXDECK_FLASH_SLOT_SIZE == VMXDECK_BL_SLOT_SIZE, "slot size");
_Static_assert(VMXDECK_FLASH_BOARD_ID == VMXDECK_BL_BOARD_ID, "board ID");
_Static_assert(
    VMXDECK_FLASH_INFO_BLOCK_ADDRESS == VMXDECK_BL_INFO_BLOCK_ADDRESS,
    "info block address"
);
_Static_assert(
    VMXDECK_FLASH_STATE_ADDRESS == VMXDECK_BL_STATE_ADDRESS,
    "state address"
);
#endif
_Static_assert(
    VMXDECK_BL_SLOT_ADDRESS + EMBR_BOOT_SLOT_OFF_BODY ==
        VMXDECK_BL_APP_LOAD_ADDRESS,
    "the body starts the ota_0 partition"
);

/**
 * @brief What Embr Boot programs at once: the SPI NOR flash's 256-byte page.
 *        A state word is still programmed with its own 4 bytes (stride 4,
 *        as in the field). With 4, an update took 64 times the flash
 *        operations, each of which parks the other core.
 */
enum
{
    BlProgramGranule = 256,
};

_Static_assert(
    (VMXDECK_BL_SLOT_ADDRESS % BlProgramGranule) == 0U,
    "the slot's header is programmed in whole granules: align the slot to one"
);

/* ==== Private Variables =================================================== */

static embrBootSector_t s_sectors[VMXDECK_BL_SECTOR_COUNT];
static bool             s_bSectorsInit = false;

static const embrBootLayout_t kLayout = {
    .pSectors            = s_sectors,
    .sectorCount         = VMXDECK_BL_SECTOR_COUNT,
    .slotFirstSector     = VMXDECK_BL_SLOT_FIRST_SECTOR,
    .slotAddress         = VMXDECK_BL_SLOT_ADDRESS,
    .slotSize            = VMXDECK_BL_SLOT_SIZE,
    .stateAddress        = VMXDECK_BL_STATE_ADDRESS,
    .stateSectorIndex    = VMXDECK_BL_STATE_SECTOR_INDEX,
    .programGranuleBytes = BlProgramGranule,
    .stateWordStride     = 4U,
    .bStrictEcc          = false,
    .arch                = VMXDECK_BL_ARCH,
    .ramStart            = 0U,
    .mailboxAddress      = 0U,
};

/* ==== Public Function Implementations ===================================== */

const embrBootLayout_t *
vmxDeckBlBoardLayout
(
    void
)
{
    if (!s_bSectorsInit)
    {
        s_sectors[0].index   = VMXDECK_BL_STATE_SECTOR_INDEX;
        s_sectors[0].address = VMXDECK_BL_STATE_ADDRESS;
        s_sectors[0].size    = 4096UL;
        const uint32_t first = VMXDECK_BL_SLOT_ADDRESS & ~4095UL;
        for (uint32_t i = 0U; i < VMXDECK_BL_SLOT_SECTOR_COUNT; ++i)
        {
            embrBootSector_t *pSector =
                &s_sectors[VMXDECK_BL_SLOT_FIRST_SECTOR + i];
            pSector->address = first + (i * 4096UL);
            pSector->index   = pSector->address / 4096UL;
            pSector->size    = 4096UL;
        }
        s_bSectorsInit = true;
    }
    return &kLayout;
}
