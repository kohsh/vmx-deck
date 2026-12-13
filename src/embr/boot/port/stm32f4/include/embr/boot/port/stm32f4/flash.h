/**
 * @file flash.h
 * @ingroup embr_boot_port_stm32f4
 * @brief Programming and erasing the app slot, and nothing else: every call
 *        checks its target against the board's layout.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <embr/boot/core/bl_hal.h>
#include <embr/boot/core/bl_layout.h>

/* ==== Standard Library Includes =========================================== */
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Public Function Declarations ======================================== */

/**
 * @brief Programs one aligned word in the slot (clearing bits only); false
 *        outside the slot or on a flash error.
 */
bool embrBootPortFlashProgramWord(
    const embrBootLayout_t *pLayout,
    uint32_t                address,
    uint32_t                value
);

/**
 * @brief Starts erasing the slot sector the flash controller numbers
 *        @p sectorNumber; false if it isn't one of the slot's.
 */
bool embrBootPortFlashEraseStart(
    const embrBootLayout_t *pLayout,
    uint8_t                 sectorNumber
);

/** @brief Whether the erase finished. */
embrBootEraseState_t embrBootPortFlashErasePoll(void);

#ifdef __cplusplus
}
#endif
