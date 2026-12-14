/**
 * @file usb_identity.h
 * @ingroup vmxdeck_wire_protocol
 * @brief Single source of truth for the USB descriptor strings advertised by
 *        every VMX Deck client board and matched by host-side serial discovery.
 *
 * The firmware passes these strings to the USB CDC driver as its manufacturer,
 * product and serial-number-prefix descriptors. The host (`server`,
 * `server_test_client`) builds its serial-port match criteria from the very
 * same macros, so the two sides can never drift apart.
 *
 * These strings identify the *application*, not the hardware: they are the
 * same on every board variant. USB VID/PID values are deliberately absent
 * because they are owned by the MCU vendor and therefore stay a board-support
 * concern.
 *
 * The header is plain C11 and safe to include from C++.
 */
#pragma once

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Defines ============================================================= */

/** @brief USB `iManufacturer` string descriptor advertised by VMX Deck clients. */
#define VMXDECK_USB_MANUFACTURER_STR "VMX Deck"

/** @brief USB `iProduct` string descriptor advertised by VMX Deck clients. */
#define VMXDECK_USB_PRODUCT_STR "VMX Deck Audio Controller"

/**
 * @brief Prefix prepended verbatim to the device-unique hex ID to form the
 *        USB `iSerialNumber` string descriptor (e.g. `"VXD-3A1F09C2B7E4"`).
 *
 * Host discovery treats a serial number starting with this prefix as a VMX Deck
 * device.
 */
#define VMXDECK_USB_SERIAL_PREFIX_STR "VXD-"

/**
 * @brief The deck's bootloader's USB manufacturer, product and serial prefix,
 *        for hosts that follow a deck into update mode. Its serial is the
 *        prefix and the same chip ID as the app's. They score 0 in
 *        `scoreSerialPort()` against the app's criteria, on purpose; the
 *        bootloader's own copy is `bl_usb_identity.h` (a test keeps the two
 *        the same).
 */
#define VMXDECK_USB_BOOTLOADER_MANUFACTURER_STR "VMXD"
/** @brief See `VMXDECK_USB_BOOTLOADER_MANUFACTURER_STR`. */
#define VMXDECK_USB_BOOTLOADER_PRODUCT_STR "VMXD Bootloader"
/** @brief See `VMXDECK_USB_BOOTLOADER_MANUFACTURER_STR`. */
#define VMXDECK_USB_BOOTLOADER_SERIAL_PREFIX_STR "VXB-"

#ifdef __cplusplus
}
#endif
