/**
 * @file bl_board_params.h
 * @ingroup vmxdeck_bootloader_board
 * @brief The Adafruit ESP32-S3 Feather's own bootloader values: its board ID, flash
 *        size, USB product ID, update button and crash instruction (the
 *        rest is esp32_common's).
 */
#pragma once

/* ==== Defines ============================================================= */

/** @brief The board ID packages carry. */
#define VMXDECK_BL_BOARD_ID 0xE5325301UL

/** @brief Flash size. */
#define VMXDECK_BL_FLASH_SIZE (4UL * 1024UL * 1024UL)

/** @brief USB product ID (Espressif's generic CDC). */
#define VMXDECK_BL_USB_PID 0x4002U

/** @brief The VOL knob's switch (encoder 2): GPIO18 (A0). */
#define VMXDECK_BL_BUTTON_PIN 18U

/** @brief An illegal instruction on the ESP32-S3's Xtensa cores. */
#define VMXDECK_BL_CRASH_INSTRUCTION "ill"
