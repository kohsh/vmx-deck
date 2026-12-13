/**
 * @file bl_bsp.h
 * @ingroup vmxdeck_bootloader_board
 * @brief The Black Pill's board support package for Embr Boot's STM32F4
 *        port: clocks, the update button, USB and the LCD (firmware only).
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <embr/boot/port/stm32f4/bsp.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Public Function Declarations ======================================== */

/** @brief The VMX Deck's Black Pill, as the port needs it. */
const embrBootBsp_t *vmxDeckBlBsp(void);

#ifdef __cplusplus
}
#endif
