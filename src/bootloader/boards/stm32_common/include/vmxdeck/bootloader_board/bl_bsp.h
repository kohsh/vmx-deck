/**
 * @file bl_bsp.h
 * @ingroup vmxdeck_bootloader_board
 * @brief An STM32 board's board support package for its chip's Embr Boot
 *        port (bl_platform.h): clocks, the update button, USB and the LCD
 *        (firmware only).
 */
#pragma once

/* ==== Application Includes ================================================ */
#include <vmxdeck/bootloader_board/bl_platform.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Public Function Declarations ======================================== */

/** @brief The VMX Deck's board, as the port needs it. */
const embrBootBsp_t *vmxDeckBlBsp(void);

#ifdef __cplusplus
}
#endif
