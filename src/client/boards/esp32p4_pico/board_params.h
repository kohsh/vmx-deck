/**
 * @file board_params.h
 * @ingroup vmxdeck_client_firmware
 * @brief The Waveshare ESP32-P4-Pico's own values for the ESP32 board package
 *        (../esp32_common): its name, pins, USB core and USB product ID.
 *
 * All deck signals sit on the Waveshare ESP32-P4-Pico's physical 2x20 header
 * for clean two-sided breadboard wiring (LCD in exact 1:1 order on the right
 * header; encoders grouped on the left header). Pins keep clear of JTAG
 * (GPIO2-GPIO5), onboard ES8311 I2C/I2S (GPIO7-GPIO13, GPIO53), USB FS pads
 * (GPIO24-GPIO25), strapping pins (GPIO34-GPIO38, except UART0 on the onboard
 * CH343P USB-C bridge at GPIO37/GPIO38), and the micro-SD slot (GPIO39-GPIO45).
 */
#pragma once

/* ==== Defines ============================================================= */

/** @brief The board's name. */
#define VMXDECK_BOARD_NAME "Waveshare ESP32-P4-Pico"

/** @brief The boot banner on the debug UART. */
#define VMXDECK_BOARD_BOOT_BANNER "ESP32-P4-Pico boot (ESP-IDF, RTOS)"

/** @brief Status LED (active-high, header pin 1; board has no user LED). */
#define VMXDECK_BOARD_PIN_LED (54U)

/** @brief Debug / host UART (UART0) TX (wired onboard to CH343P USB-C). */
#define VMXDECK_BOARD_PIN_UART_TX (37U)

/** @brief Debug / host UART (UART0) RX (wired onboard to CH343P USB-C). */
#define VMXDECK_BOARD_PIN_UART_RX (38U)

/** @brief Encoder 1 (nav / mode) A (left header pin 7). */
#define VMXDECK_BOARD_PIN_ENC_NAV_A (15U)

/** @brief Encoder 1 (nav / mode) B (left header pin 9). */
#define VMXDECK_BOARD_PIN_ENC_NAV_B (14U)

/** @brief Encoder 1 switch, active-low (left header pin 10). */
#define VMXDECK_BOARD_PIN_ENC_NAV_SW (6U)

/** @brief Encoder 2 (volume / mute) A (left header pin 5). */
#define VMXDECK_BOARD_PIN_ENC_VOL_A (17U)

/** @brief Encoder 2 (volume / mute) B (left header pin 6). */
#define VMXDECK_BOARD_PIN_ENC_VOL_B (16U)

/** @brief Encoder 2 switch, active-low (left header pin 4). */
#define VMXDECK_BOARD_PIN_ENC_VOL_SW (18U)

/** @brief LCD backlight, LEDC channel 0 (right header pin 27). */
#define VMXDECK_BOARD_PIN_LCD_BL (27U)

/** @brief LCD CS (right header pin 29). */
#define VMXDECK_BOARD_PIN_LCD_CS (26U)

/** @brief LCD DC (right header pin 31). */
#define VMXDECK_BOARD_PIN_LCD_DC (23U)

/** @brief LCD RST (right header pin 32). */
#define VMXDECK_BOARD_PIN_LCD_RST (22U)

/** @brief LCD SPI2 SCK (right header pin 35). */
#define VMXDECK_BOARD_PIN_LCD_SCK (20U)

/** @brief LCD SPI2 MOSI (right header pin 34). */
#define VMXDECK_BOARD_PIN_LCD_MOSI (21U)

/** @brief USB-C: the high-speed OTG core on its dedicated UTMI pins, run at full speed. */
#define VMXDECK_BOARD_USB EMBR_HAL_USB_OTG_HS_FS

/** @brief USB product ID (Espressif's generic CDC). */
#define VMXDECK_BOARD_USB_PID (0x4001U)
