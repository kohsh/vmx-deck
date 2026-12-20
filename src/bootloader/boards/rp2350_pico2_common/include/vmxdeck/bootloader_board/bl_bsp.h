/**
 * @file bl_bsp.h
 * @ingroup vmxdeck_bootloader_board
 * @brief The Raspberry Pi Pico 2's board support package for Embr Boot's
 *        RP2350 port: clocks, update button, USB and LCD (firmware only).
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <embr/boot/port/rp2350/bsp.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Public Function Declarations ======================================== */

/** @brief The VMX Deck's Pico 2 RP2350 BSP, as the port needs it. */
const embrBootBsp_t *vmxDeckBlBsp(void);

#ifdef __cplusplus
}
#endif
