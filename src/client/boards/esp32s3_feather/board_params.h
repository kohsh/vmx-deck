/**
 * @file board_params.h
 * @ingroup vmxdeck_client_firmware
 * @brief The Adafruit ESP32-S3 Feather's own values for the ESP32 board package
 *        (../esp32_common): its name, pins, USB core and USB product ID.
 *
 * Pins are the Feather's header pins,
 * clear of the strapping pins (GPIO0, GPIO3, GPIO45, GPIO46), the flash and
 * PSRAM (GPIO26-GPIO32), the USB pads (GPIO19/GPIO20) and the NeoPixel
 * (GPIO33): LED GPIO13 (red), UART TX/RX, A0-A5 for the encoders, SCK/MO for
 * the LCD's SPI. Bench-check the wiring before powering the panel.
 */
#pragma once

/* ==== Defines ============================================================= */

/** @brief The board's name. */
#define VMXDECK_BOARD_NAME "Adafruit ESP32-S3 Feather"

/** @brief The boot banner on the debug UART. */
#define VMXDECK_BOARD_BOOT_BANNER "ESP32-S3 Feather boot (ESP-IDF, RTOS)"

/** @brief Status LED (active-high). */
#define VMXDECK_BOARD_PIN_LED (13U)

/** @brief Debug / host UART (UART0) TX. */
#define VMXDECK_BOARD_PIN_UART_TX (39U)

/** @brief Debug / host UART (UART0) RX. */
#define VMXDECK_BOARD_PIN_UART_RX (38U)

/** @brief Encoder 1 (nav / mode) A. */
#define VMXDECK_BOARD_PIN_ENC_NAV_A (18U)

/** @brief Encoder 1 (nav / mode) B. */
#define VMXDECK_BOARD_PIN_ENC_NAV_B (17U)

/** @brief Encoder 1 switch (active-low). */
#define VMXDECK_BOARD_PIN_ENC_NAV_SW (16U)

/** @brief Encoder 2 (volume / mute) A. */
#define VMXDECK_BOARD_PIN_ENC_VOL_A (15U)

/** @brief Encoder 2 (volume / mute) B. */
#define VMXDECK_BOARD_PIN_ENC_VOL_B (14U)

/** @brief Encoder 2 switch (active-low). */
#define VMXDECK_BOARD_PIN_ENC_VOL_SW (8U)

/** @brief LCD backlight (LEDC channel 0). */
#define VMXDECK_BOARD_PIN_LCD_BL (10U)

/** @brief LCD CS. */
#define VMXDECK_BOARD_PIN_LCD_CS (9U)

/** @brief LCD DC. */
#define VMXDECK_BOARD_PIN_LCD_DC (6U)

/** @brief LCD RST. */
#define VMXDECK_BOARD_PIN_LCD_RST (5U)

/** @brief LCD SPI2 SCK. */
#define VMXDECK_BOARD_PIN_LCD_SCK (36U)

/** @brief LCD SPI2 MOSI. */
#define VMXDECK_BOARD_PIN_LCD_MOSI (35U)

/** @brief USB-C: the full-speed OTG core on GPIO19 (D-) / GPIO20 (D+). */
#define VMXDECK_BOARD_USB EMBR_HAL_USB_OTG_FS

/** @brief USB product ID (Espressif's generic CDC). */
#define VMXDECK_BOARD_USB_PID (0x4002U)
