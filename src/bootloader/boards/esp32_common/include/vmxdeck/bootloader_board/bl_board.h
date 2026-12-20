/**
 * @file bl_board.h
 * @ingroup vmxdeck_bootloader_board
 * @brief The bootloader's board values for an ESP32 board: its flash in
 *        4 KB sectors, the state sector at 0x18000, the app
 *        slot at 0x8FE00 (body = ota_0 at 0x90000), the info block at
 *        0x17000 (partitions.csv); the board's ID and flash size from its
 *        bl_board_params.h.
 */
#pragma once

/* ==== Library Includes ==================================================== */

#include <embr/boot/core/bl_layout.h>

/* ==== Application Includes ================================================ */

#include <vmxdeck/bootloader_board/bl_board_params.h>

/* ==== Standard Library Includes =========================================== */

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Defines ============================================================= */

/** @brief Flash offsets are absolute: the flash starts at 0. */
#define VMXDECK_BL_FLASH_BASE 0x00000000UL

/** @brief The info block (the `bl_info` partition). */
#define VMXDECK_BL_INFO_BLOCK_ADDRESS 0x00017000UL

/** @brief The state sector (the `bl_state` partition). */
#define VMXDECK_BL_STATE_ADDRESS 0x00018000UL

/** @brief The state sector's index (4 KB sectors). */
#define VMXDECK_BL_STATE_SECTOR_INDEX 0x18U

/** @brief Update mode (the `factory` app partition). */
#define VMXDECK_BL_FACTORY_ADDRESS 0x00020000UL

/** @brief The app slot: its header, 0x200 before the `ota_0` partition. */
#define VMXDECK_BL_SLOT_ADDRESS 0x0008FE00UL

/** @brief The app slot's size (header + the 2 MB `ota_0` partition). */
#define VMXDECK_BL_SLOT_SIZE 0x00200200UL

/** @brief Where the app's body starts (the `ota_0` partition). */
#define VMXDECK_BL_APP_LOAD_ADDRESS 0x00090000UL

/** @brief The layout's first slot sector (sector 0 is the state sector). */
#define VMXDECK_BL_SLOT_FIRST_SECTOR 1U

/** @brief The slot's 4 KB sectors (0x8F000..0x28FFFF). */
#define VMXDECK_BL_SLOT_SECTOR_COUNT 0x201U

/** @brief The layout's sectors: the state sector, then the slot's. */
#define VMXDECK_BL_SECTOR_COUNT (1U + VMXDECK_BL_SLOT_SECTOR_COUNT)

/** @brief The slot body is an ESP-IDF app image (0xE9 header). */
#define VMXDECK_BL_ARCH EMBR_BOOT_ARCH_XTENSA

/* ==== Public Function Declarations ======================================== */

/**
 * @brief The board's flash map (the state sector and the slot's sectors).
 * @return The layout (static storage).
 */
const embrBootLayout_t *vmxDeckBlBoardLayout(void);

#ifdef __cplusplus
}
#endif
