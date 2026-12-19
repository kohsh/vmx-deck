/**
 * @file bl_app_platform.h
 * @ingroup vmxdeck_bootloader_board
 * @brief STM32F4 Embr Boot app-port bridge for bootloader test apps.
 */
#pragma once

#include <embr/boot/app/stm32f4/app_port.h>
#include <embr/lite/stm32f4/chip.h>
#include <embr/lite/stm32f4/clock.h>
#include <embr/lite/stm32f4/usb_cdc.h>
#include <stm32f4xx.h>

/** @brief Returns the STM32F4 app-side bootloader port. */
static inline const embrBootAppPort_t *
vmxDeckBlAppPort(
    void
)
{
    return embrBootAppStm32f4Port();
}
