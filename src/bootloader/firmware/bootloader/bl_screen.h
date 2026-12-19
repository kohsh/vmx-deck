/**
 * @file bl_screen.h
 * @ingroup vmxdeck_bl_firmware
 * @brief The bootloader's status screen, if the build has one
 *        (VMXDECK_BL_DISPLAY): bl_screen.c draws it, bl_screen_none.c is the
 *        same calls doing nothing.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <embr/boot/core/bl_hal.h>
#include <vmxdeck/bootloader_board/bl_bsp.h>

/* ==== Standard Library Includes =========================================== */
#include <stdint.h>

/* ==== Public Function Declarations ======================================== */

/** @brief Starts the board's panel and shows update mode's first screen for
 *         entry reason @p reason (about 0.4 s; before USB starts). */
void vmxDeckBlScreenStart(const embrBootBsp_t *pBsp, uint8_t reason);

/** @brief The session's display hook (#embrBootHal_t::display). */
void vmxDeckBlScreenShow(void *pCtx, const embrBootView_t *pView);

/** @brief Turns the panel off before a reset. */
void vmxDeckBlScreenStop(void);
