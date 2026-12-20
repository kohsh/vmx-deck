/**
 * @file bl_usb_identity.h
 * @ingroup vmxdeck_bootloader_board
 * @brief The bootloader's USB identity on the Adafruit ESP32-S3 Feather.
 */
#pragma once

/** @brief USB manufacturer string. */
#define VMXDECK_BL_USB_MANUFACTURER_STR "VMXD"

/** @brief USB product string. */
#define VMXDECK_BL_USB_PRODUCT_STR "VMXD Bootloader"

/** @brief Serial number prefix (`VXB-<UID>`). */
#define VMXDECK_BL_USB_SERIAL_PREFIX_STR "VXB-"

/** @brief USB bcdDevice. */
#define VMXDECK_BL_USB_BCD_DEVICE 0xB100U

/** @brief USB vendor ID (Espressif). */
#define VMXDECK_BL_USB_VID 0x303AU

/** @brief USB product ID (Espressif's generic CDC). */
#define VMXDECK_BL_USB_PID 0x4002U
