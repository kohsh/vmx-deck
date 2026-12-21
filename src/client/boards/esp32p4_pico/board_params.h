/**
 * @file board_params.h
 * @ingroup vmxdeck_client_firmware
 * @brief The Waveshare ESP32-P4-Pico's own values for the ESP32 board package
 *        (../esp32_common): its name, pins, USB core and USB product ID.
 *
 * Pins keep clear of the strapping pins (GPIO34-GPIO38, but for UART0's
 * default GPIO37/38), the in-package flash and PSRAM, the full-speed USB
 * PHY pads (GPIO24-GPIO27) and JTAG (GPIO2-GPIO5). Bench-check the board
 * revision's headers before wiring.
 */
#pragma once

/* ==== Defines ============================================================= */

/** @brief The board's name. */
#define VMXDECK_BOARD_NAME "Waveshare ESP32-P4-Pico"

/** @brief The boot banner on the debug UART. */
#define VMXDECK_BOARD_BOOT_BANNER "ESP32-P4-Pico boot (ESP-IDF, RTOS)"

/** @brief Status LED (active-high). */
#define VMXDECK_BOARD_PIN_LED (51U)

/** @brief Debug / host UART (UART0) TX. */
#define VMXDECK_BOARD_PIN_UART_TX (37U)

/** @brief Debug / host UART (UART0) RX. */
#define VMXDECK_BOARD_PIN_UART_RX (38U)

/** @brief Encoder 1 (nav / mode) A. */
#define VMXDECK_BOARD_PIN_ENC_NAV_A (45U)

/** @brief Encoder 1 (nav / mode) B. */
#define VMXDECK_BOARD_PIN_ENC_NAV_B (46U)

/** @brief Encoder 1 switch (active-low). */
#define VMXDECK_BOARD_PIN_ENC_NAV_SW (47U)

/** @brief Encoder 2 (volume / mute) A. */
#define VMXDECK_BOARD_PIN_ENC_VOL_A (48U)

/** @brief Encoder 2 (volume / mute) B. */
#define VMXDECK_BOARD_PIN_ENC_VOL_B (49U)

/** @brief Encoder 2 switch (active-low). */
#define VMXDECK_BOARD_PIN_ENC_VOL_SW (50U)

/** @brief LCD backlight (LEDC channel 0). */
#define VMXDECK_BOARD_PIN_LCD_BL (33U)

/** @brief LCD CS. */
#define VMXDECK_BOARD_PIN_LCD_CS (32U)

/** @brief LCD DC. */
#define VMXDECK_BOARD_PIN_LCD_DC (31U)

/** @brief LCD RST. */
#define VMXDECK_BOARD_PIN_LCD_RST (30U)

/** @brief LCD SPI2 SCK. */
#define VMXDECK_BOARD_PIN_LCD_SCK (28U)

/** @brief LCD SPI2 MOSI. */
#define VMXDECK_BOARD_PIN_LCD_MOSI (29U)

/** @brief USB-C: the high-speed OTG core on its dedicated UTMI pins, run at full speed. */
#define VMXDECK_BOARD_USB EMBR_HAL_USB_OTG_HS_FS

/** @brief USB product ID (Espressif's generic CDC). */
#define VMXDECK_BOARD_USB_PID (0x4001U)
