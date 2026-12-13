/**
 * @file bl_usb_identity.h
 * @ingroup vmxdeck_bootloader_board
 * @brief The VMX Deck bootloader's USB identity, chosen so released hosts
 *        ignore it.
 *
 * Hosts since v0.4.0 score a port by its serial prefix `VXD-`, a product
 * containing "VMX Deck Audio Controller" and a manufacturer containing
 * "VMX Deck". None of these strings contain any of those, so such hosts never
 * open the bootloader's port. The serial carries the same MCU UID as the app's.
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
/** @brief USB vendor ID: the same as the app's (plan D6). */
#define VMXDECK_BL_USB_VID 0x0483U
/** @brief USB product ID: the same as the app's (plan D6). */
#define VMXDECK_BL_USB_PID 0x5740U
