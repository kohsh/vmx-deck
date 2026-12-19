/**
 * @file bl_app_platform.h
 * @ingroup vmxdeck_bootloader_board
 * @brief STM32G4 Embr Boot app-port bridge for bootloader test apps.
 */
#pragma once

#include <embr/boot/app/stm32g4/app_port.h>
#include <embr/lite/stm32g4/chip.h>
#include <embr/lite/stm32g4/clock.h>
#include <embr/lite/stm32g4/usb_cdc.h>
#include <stm32g4xx.h>

/** @brief Returns the STM32G4 app-side bootloader port. */
static inline const embrBootAppPort_t *
vmxDeckBlAppPort(
    void
)
{
    return embrBootAppStm32g4Port();
}
