/**
 * @file task_health.h
 * @ingroup vmxdeck_client_firmware
 * @brief OS `HealthTask` entry point (receives `vmxDeckSystem_t *` via `pArg`).
 */
#pragma once

/* ==== Public Function Declarations ======================================== */

/**
 * @brief Feeds the bootloader's watchdog while every task keeps checking in,
 *        confirms the image after 10 s of that, and clears the crash count
 *        after 60 s.
 * @param pArg Pointer to the root `vmxDeckSystem_t` object tree.
 */
void vmxDeckTaskHealth(void *pArg);
