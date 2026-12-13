/**
 * @file bl_layout.h
 * @ingroup vmxdeck_bootloader_core
 * @brief The memory map the bootloader core works with; each board package
 *        provides one (for example vmxDeckBlBoardLayout()).
 */
#pragma once

/* ==== Standard Library Includes =========================================== */

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Types =============================================================== */

/** @brief One flash sector. */
typedef struct vmxDeckBlSector
{
    /** @brief The sector's number, as the flash controller names it. */
    uint8_t index;
    /** @brief Its first address. */
    uint32_t address;
    /** @brief Its size. */
    uint32_t size;
} vmxDeckBlSector_t;

/** @brief The memory map the bootloader works with. */
typedef struct vmxDeckBlLayout
{
    /** @brief Every flash sector, in address order. */
    const vmxDeckBlSector_t *pSectors;
    /** @brief Number of entries in @ref pSectors. */
    uint8_t sectorCount;
    /** @brief Index in @ref pSectors of the slot's first sector. */
    uint8_t slotFirstSector;
    /** @brief The slot's address. */
    uint32_t slotAddress;
    /** @brief The slot's size. */
    uint32_t slotSize;
    /** @brief SRAM start (an app's initial stack pointer must be above it). */
    uint32_t ramStart;
    /** @brief The mailbox address (an app's stack must end at or below it). */
    uint32_t mailboxAddress;
} vmxDeckBlLayout_t;

#ifdef __cplusplus
}
#endif
