/**
 * @file bl_board.h
 * @ingroup vmxdeck_bootloader_board
 * @brief The bootloader's board values for Raspberry Pi Pico 2 (RP2350):
 *        4 KB sectors, dedicated state sector at 0x10010000, app slot at
 *        0x10011000, RAM bounds, and mailbox at 0x20081FC0.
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

/** @brief Flash base address (XIP). */
#define VMXDECK_BL_FLASH_BASE 0x10000000UL
/** @brief Flash size (4 MB). */
#define VMXDECK_BL_FLASH_SIZE (4UL * 1024UL * 1024UL)
/** @brief Number of 4 KB erase sectors. */
#define VMXDECK_BL_SECTOR_COUNT 1024U

/** @brief Dedicated 4 KB state sector preceding the app slot (sector 16). */
#define VMXDECK_BL_STATE_ADDRESS 0x10010000UL
/** @brief Dedicated state sector erase index. */
#define VMXDECK_BL_STATE_SECTOR_INDEX 16U

/** @brief The app slot: sectors 17..1023. */
#define VMXDECK_BL_SLOT_ADDRESS 0x10011000UL
/** @brief The app slot's size (4028 KB). */
#define VMXDECK_BL_SLOT_SIZE 0x003EF000UL
/** @brief The first sector of the slot. */
#define VMXDECK_BL_SLOT_FIRST_SECTOR 17U

/** @brief Where app bodies are linked (slot + 0x200). */
#define VMXDECK_BL_APP_LOAD_ADDRESS 0x10011200UL

/** @brief SRAM start. */
#define VMXDECK_BL_RAM_START 0x20000000UL
/** @brief SRAM size (520 KB). */
#define VMXDECK_BL_RAM_SIZE 0x00082000UL
/** @brief The mailbox: the top 64 bytes of 520 KB SRAM. */
#define VMXDECK_BL_MAILBOX_ADDRESS 0x20081FC0UL

/** @brief The bootloader info block (after vectors & PICOBIN IMAGE_DEF). */
#define VMXDECK_BL_INFO_BLOCK_ADDRESS 0x10000200UL

/* ==== Public Function Declarations ======================================== */

/** @brief The RP2350 Pico 2's layout. */
const embrBootLayout_t *vmxDeckBlBoardLayout(void);

#ifdef __cplusplus
}
#endif
