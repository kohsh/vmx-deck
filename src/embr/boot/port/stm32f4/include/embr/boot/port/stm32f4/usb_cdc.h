/**
 * @file usb_cdc.h
 * @ingroup embr_boot_port_stm32f4
 * @brief A USB CDC-ACM serial port on OTG_FS, and nothing more: one fixed
 *        configuration (a notification endpoint and a bulk pair), written on
 *        the registers (RM0383 §22) with no USB stack beneath it.
 *
 * The OTG_FS interrupt does the USB work: enumeration, the CDC requests and
 * moving packets. The caller only reads and writes bytes. The 1200-baud
 * touch (open at 1200 baud, then drop DTR) is reported once, for an app
 * that restarts into its bootloader on it.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <embr/boot/port/stm32f4/bsp.h>

/* ==== Standard Library Includes =========================================== */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Types =============================================================== */

/** @brief The identity the port enumerates with. */
typedef struct embrBootUsbIdentity
{
    /** @brief idVendor. */
    uint16_t vid;
    /** @brief idProduct. */
    uint16_t pid;
    /** @brief bcdDevice. */
    uint16_t bcdDevice;
    /** @brief The manufacturer string (ASCII, at most 31 characters). */
    const char *pManufacturer;
    /** @brief The product string (ASCII, at most 31 characters). */
    const char *pProduct;
    /** @brief Prepended to 12 hex digits of the chip's unique ID for the
     *         serial number (at most 19 characters). */
    const char *pSerialPrefix;
} embrBootUsbIdentity_t;

/* ==== Public Function Declarations ======================================== */

/**
 * @brief Starts the port on @p pUsb's pins as @p pIdentity (both must
 *        outlive it). Needs the 48 MHz clock (embrBootPortClockInit()).
 *        False if the core doesn't come out of reset.
 */
bool embrBootPortUsbStart(
    const embrBootUsb_t         *pUsb,
    const embrBootUsbIdentity_t *pIdentity
);

/** @brief Copies up to @p maxLen received bytes; returns how many. */
size_t embrBootPortUsbRead(uint8_t *pDst, size_t maxLen);

/**
 * @brief Sends @p len bytes, in packets; false if the host isn't listening
 *        (not configured, suspended, or not taking packets).
 */
bool embrBootPortUsbWrite(const uint8_t *pData, size_t len);

/** @brief The host's line-coding baud rate (115200 until it sets one). */
uint32_t embrBootPortUsbBaud(void);

/** @brief True while the host holds DTR (its port is open). */
bool embrBootPortUsbDtr(void);

/** @brief True once after the host drops DTR at 1200 baud (the touch). */
bool embrBootPortUsbTakeTouch(void);

/** @brief Leaves the bus at once and resets the controller. */
void embrBootPortUsbStop(void);

#ifdef __cplusplus
}
#endif
