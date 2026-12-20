/**
 * @file bl_usb_identity.h
 * @ingroup vmxdeck_bootloader_board
 * @brief The VMX Deck bootloader's USB identity on Pico 2 (RP2350).
 */
#pragma once

/** @brief USB manufacturer string. */
#define VMXDECK_BL_USB_MANUFACTURER_STR "VMXD"
/** @brief USB product string. */
#define VMXDECK_BL_USB_PRODUCT_STR "VMXD Bootloader"
/** @brief USB serial prefix, followed by the MCU UID in hex. */
#define VMXDECK_BL_USB_SERIAL_PREFIX_STR "VXB-"
/** @brief `bcdDevice`: `0xB1` (protocol 1) and the minor version. */
#define VMXDECK_BL_USB_BCD_DEVICE 0xB100U
/** @brief USB vendor ID: Raspberry Pi. */
#define VMXDECK_BL_USB_VID 0x2E8AU
/** @brief USB product ID: Pico 2 CDC. */
#define VMXDECK_BL_USB_PID 0x000FU
