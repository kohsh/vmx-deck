/**
 * @file bl_board.h
 * @ingroup vmxdeck_bootloader_board
 * @brief The bootloader's board values for the STM32F411CE Black Pill: flash
 *        sectors, the app slot, RAM bounds and the mailbox address.
 *
 * Pure data, so the host simulator models exactly the map the firmware uses.
 *
 * @defgroup vmxdeck_bootloader_board Bootloader Board (C11)
 * @brief The board's flash map, app slot and RAM bounds for the bootloader, shared by the firmware and the host simulator.
 */
#pragma once

/* ==== Library Includes ==================================================== */

#include <vmxdeck/bootloader_core/bl_layout.h>

/* ==== Standard Library Includes =========================================== */

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Defines ============================================================= */

/** @brief Board ID images must carry. */
#define VMXDECK_BL_BOARD_ID 0x0F411B01UL

/** @brief Flash base address. */
#define VMXDECK_BL_FLASH_BASE 0x08000000UL
/** @brief Flash size. */
#define VMXDECK_BL_FLASH_SIZE (512UL * 1024UL)
/** @brief Number of flash sectors. */
#define VMXDECK_BL_SECTOR_COUNT 8U

/** @brief The app slot: sectors 4–7. */
#define VMXDECK_BL_SLOT_ADDRESS 0x08010000UL
/** @brief The app slot's size. */
#define VMXDECK_BL_SLOT_SIZE (448UL * 1024UL)
/** @brief The first sector of the slot. */
#define VMXDECK_BL_SLOT_FIRST_SECTOR 4U

/** @brief Where app bodies are linked (slot + 0x200). */
#define VMXDECK_BL_APP_LOAD_ADDRESS 0x08010200UL

/** @brief SRAM start. */
#define VMXDECK_BL_RAM_START 0x20000000UL
/** @brief SRAM size. */
#define VMXDECK_BL_RAM_SIZE (128UL * 1024UL)
/** @brief The mailbox: the top 64 bytes of SRAM. */
#define VMXDECK_BL_MAILBOX_ADDRESS 0x2001FFC0UL

/** @brief The bootloader info block (after the bootloader's vector table). */
#define VMXDECK_BL_INFO_BLOCK_ADDRESS 0x08000200UL

/* ==== Public Function Declarations ======================================== */

/** @brief The STM32F411CE's layout. */
const vmxDeckBlLayout_t *vmxDeckBlBoardLayout(void);

#ifdef __cplusplus
}
#endif
