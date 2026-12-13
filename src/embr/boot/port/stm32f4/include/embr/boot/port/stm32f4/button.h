/**
 * @file button.h
 * @ingroup embr_boot_port_stm32f4
 * @brief The board's update button (#embrBootButton_t).
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <embr/boot/port/stm32f4/bsp.h>

/* ==== Standard Library Includes =========================================== */
#include <stdbool.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Public Function Declarations ======================================== */

/** @brief Makes the pin an input, pulled away from its pressed level. */
void embrBootPortButtonInit(const embrBootButton_t *pButton);

/** @brief True while the button is pressed. */
bool embrBootPortButtonDown(const embrBootButton_t *pButton);

/** @brief Puts the pin back as reset left it, for the app. */
void embrBootPortButtonRelease(const embrBootButton_t *pButton);

#ifdef __cplusplus
}
#endif
