/**
 * @file bl_bsp.h
 * @ingroup vmxdeck_bootloader_board
 * @brief The WeAct STM32G474CE's board support package for Embr Boot's STM32G4
 *        port: clocks, the update button, USB and the LCD (firmware only).
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <embr/boot/port/stm32g4/bsp.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Public Function Declarations ======================================== */

/** @brief The VMX Deck's WeAct STM32G474CE, as the port needs it. */
const embrBootBsp_t *vmxDeckBlBsp(void);

#ifdef __cplusplus
}
#endif
