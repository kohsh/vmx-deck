/**
 * @file bl_board.h
 * @ingroup vmxdeck_bootloader_board
 * @brief The bootloader's board values for an STM32 board: 512 KB of flash
 *        at 0x08000000 and 128 KB of SRAM on both, the info block after the
 *        bootloader's vector table and the mailbox at the top of SRAM; the
 *        board's sectors and app slot from its bl_board_params.h.
 *
 * Pure data, so the host simulator models exactly the map the firmware uses.
 *
 * @defgroup vmxdeck_bootloader_board Bootloader Board (C11)
 * @brief The board's flash map, app slot and RAM bounds for the bootloader, shared by the firmware and the host simulator.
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

/** @brief Flash base address. */
#define VMXDECK_BL_FLASH_BASE 0x08000000UL
/** @brief Flash size. */
#define VMXDECK_BL_FLASH_SIZE (512UL * 1024UL)

/** @brief Where app bodies are linked (slot + 0x200). */
#define VMXDECK_BL_APP_LOAD_ADDRESS (VMXDECK_BL_SLOT_ADDRESS + 0x200UL)

/** @brief SRAM start. */
#define VMXDECK_BL_RAM_START 0x20000000UL
/** @brief SRAM size. */
#define VMXDECK_BL_RAM_SIZE (128UL * 1024UL)
/** @brief The mailbox: the top 64 bytes of SRAM. */
#define VMXDECK_BL_MAILBOX_ADDRESS 0x2001FFC0UL

/** @brief The bootloader info block (after the bootloader's vector table). */
#define VMXDECK_BL_INFO_BLOCK_ADDRESS 0x08000200UL

/* ==== Public Function Declarations ======================================== */

/** @brief The board's layout. */
const embrBootLayout_t *vmxDeckBlBoardLayout(void);

#ifdef __cplusplus
}
#endif
