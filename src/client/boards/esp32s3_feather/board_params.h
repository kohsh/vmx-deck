/**
 * @file board_params.h
 * @ingroup vmxdeck_client_firmware
 * @brief The Adafruit ESP32-S3 Feather's own values for the ESP32 board package
 *        (../esp32_common): its name, pins, USB core and USB product ID.
 *
 * Pins match the Adafruit ESP32-S3 Feather's physical headers for clean
 * two-sided breadboard wiring: all 6 LCD signals sit consecutively in exact
 * 1:1 header order on the right header (D12/GPIO12 native FSPICLK, D11/GPIO11
 * native FSPID, D10, D9, D6, D5), all 6 encoder signals sit consecutively on
 * the left header (A0-A5), and UART0 sits on RX/TX (GPIO38/39). Keeps clear of
 * strapping pins (GPIO0, GPIO3, GPIO45, GPIO46), flash/PSRAM (GPIO26-32), USB
 * (GPIO19/20), STEMMA QT I2C (GPIO3/4), and NeoPixel (GPIO33/21).
 */
#pragma once

/* ==== Defines ============================================================= */

/** @brief The board's name. */
#define VMXDECK_BOARD_NAME "Adafruit ESP32-S3 Feather"

/** @brief The boot banner on the debug UART. */
#define VMXDECK_BOARD_BOOT_BANNER "ESP32-S3 Feather boot (ESP-IDF, RTOS)"

/** @brief Status LED (onboard red LED on D13, active-high). */
#define VMXDECK_BOARD_PIN_LED (13U)

/** @brief Debug / host UART (UART0) TX (Feather TX). */
#define VMXDECK_BOARD_PIN_UART_TX (39U)

/** @brief Debug / host UART (UART0) RX (Feather RX). */
#define VMXDECK_BOARD_PIN_UART_RX (38U)

/** @brief Encoder 1 (nav / mode) A (Feather A3). */
#define VMXDECK_BOARD_PIN_ENC_NAV_A (15U)

/** @brief Encoder 1 (nav / mode) B (Feather A4). */
#define VMXDECK_BOARD_PIN_ENC_NAV_B (14U)

/** @brief Encoder 1 switch, active-low (Feather A5). */
#define VMXDECK_BOARD_PIN_ENC_NAV_SW (8U)

/** @brief Encoder 2 (volume / mute) A (Feather A1). */
#define VMXDECK_BOARD_PIN_ENC_VOL_A (17U)

/** @brief Encoder 2 (volume / mute) B (Feather A2). */
#define VMXDECK_BOARD_PIN_ENC_VOL_B (16U)

/** @brief Encoder 2 switch, active-low (Feather A0). */
#define VMXDECK_BOARD_PIN_ENC_VOL_SW (18U)

/** @brief LCD backlight, LEDC channel 0 (Feather D5). */
#define VMXDECK_BOARD_PIN_LCD_BL (5U)

/** @brief LCD CS (Feather D6). */
#define VMXDECK_BOARD_PIN_LCD_CS (6U)

/** @brief LCD DC (Feather D9). */
#define VMXDECK_BOARD_PIN_LCD_DC (9U)

/** @brief LCD RST (Feather D10). */
#define VMXDECK_BOARD_PIN_LCD_RST (10U)

/** @brief LCD SPI2 SCK (Feather D12, native FSPICLK). */
#define VMXDECK_BOARD_PIN_LCD_SCK (12U)

/** @brief LCD SPI2 MOSI (Feather D11, native FSPID). */
#define VMXDECK_BOARD_PIN_LCD_MOSI (11U)

/** @brief USB-C: the full-speed OTG core on GPIO19 (D-) / GPIO20 (D+). */
#define VMXDECK_BOARD_USB EMBR_HAL_USB_OTG_FS

/** @brief USB product ID (Espressif's generic CDC). */
#define VMXDECK_BOARD_USB_PID (0x4002U)
