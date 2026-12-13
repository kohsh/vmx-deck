/**
 * @file bl_flash.h
 * @ingroup vmxdeck_bl_platform
 * @brief STM32F411 flash programming and sector erase, register level.
 *
 * Only the app slot (sectors 4-7) may be written: anything else is refused
 * before the controller is touched (plan K-09), on top of WRP.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmxdeck/bootloader_core/bl_hal.h>

/* ==== Standard Library Includes =========================================== */
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Public Function Declarations ======================================== */

/** @brief Programs one aligned word in the slot (clearing bits only). */
bool vmxDeckBlFlashProgramWord(uint32_t address, uint32_t value);

/** @brief Starts erasing slot sector @p sectorIndex (4-7). */
bool vmxDeckBlFlashEraseStart(uint8_t sectorIndex);

/** @brief Whether the erase finished. */
vmxDeckBlEraseState_t vmxDeckBlFlashErasePoll(void);

#ifdef __cplusplus
}
#endif
