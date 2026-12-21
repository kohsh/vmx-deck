/**
 * @file bl_bsp.h
 * @ingroup vmxdeck_bootloader_board
 * @brief An ESP32 board's board support package for Embr Boot's
 *        ESP-IDF port.
 */
#pragma once

/* ==== Library Includes ==================================================== */

#include <embr/boot/port/espidf/bsp.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Public Function Declarations ======================================== */

/**
 * @brief The board's BSP: flash map, update-mode clock, update button and
 *        USB controller.
 * @return The BSP (static storage).
 */
const embrBootBsp_t *vmxDeckBlBsp(void);

#ifdef __cplusplus
}
#endif
