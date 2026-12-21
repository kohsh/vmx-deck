/**
 * @file bl_board_params.h
 * @ingroup vmxdeck_bootloader_board
 * @brief The Waveshare ESP32-P4-Pico's own bootloader values: its board ID,
 *        flash
 *        size, USB product ID, update button and crash instruction (the
 *        rest is esp32_common's).
 */
#pragma once

/* ==== Defines ============================================================= */

/** @brief The board ID packages carry. */
#define VMXDECK_BL_BOARD_ID 0xE5329401UL

/** @brief Flash size. */
#define VMXDECK_BL_FLASH_SIZE (16UL * 1024UL * 1024UL)

/** @brief USB product ID (Espressif's generic CDC). */
#define VMXDECK_BL_USB_PID 0x4001U

/** @brief The VOL knob's switch (encoder 2): GPIO18 (left header pin 4). */
#define VMXDECK_BL_BUTTON_PIN 18U

/** @brief An illegal instruction on the ESP32-P4's RISC-V cores. */
#define VMXDECK_BL_CRASH_INSTRUCTION "unimp"
