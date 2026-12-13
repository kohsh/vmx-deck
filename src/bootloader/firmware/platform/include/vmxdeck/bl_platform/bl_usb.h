/**
 * @file bl_usb.h
 * @ingroup vmxdeck_bl_platform
 * @brief Clocks, a millisecond tick and a USB CDC serial port for bare-metal
 *        firmware (no RTOS), on the deck's own USB stack (client_drivers).
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Types =============================================================== */

/** @brief The USB identity the port enumerates with. */
typedef struct vmxDeckBlUsbIdentity
{
    uint16_t vid;
    uint16_t pid;
    /** @brief bcdDevice (the bootloader reports 0xB100). */
    uint16_t    bcdDevice;
    const char *pManufacturer;
    const char *pProduct;
    /** @brief Prepended to the 12-hex-digit UID for the serial number. */
    const char *pSerialPrefix;
} vmxDeckBlUsbIdentity_t;

/* ==== Public Function Declarations ======================================== */

/** @brief 96 MHz from the 25 MHz crystal, 48 MHz USB, and a 1 ms tick (TIM11). */
bool vmxDeckBlClockInit(void);

/** @brief Milliseconds since vmxDeckBlClockInit(). */
uint32_t vmxDeckBlNowMs(void);

/** @brief Starts the CDC port (call after vmxDeckBlClockInit()). */
bool vmxDeckBlUsbStart(const vmxDeckBlUsbIdentity_t *pIdentity);

/** @brief Reads what the host sent; returns the byte count. */
size_t vmxDeckBlUsbRead(uint8_t *pDst, size_t maxLen);

/** @brief Sends @p len bytes (in packets); false if the host isn't listening. */
bool vmxDeckBlUsbWrite(const uint8_t *pData, size_t len);

/** @brief The host's current line-coding baud rate (0 before any). */
uint32_t vmxDeckBlUsbBaud(void);

/** @brief True while the host holds DTR (the port is open). */
bool vmxDeckBlUsbDtr(void);

/**
 * @brief True once after the host dropped DTR while the line coding was
 *        1200 baud: the 1200-baud touch (plan D2).
 */
bool vmxDeckBlUsbTakeTouch(void);

/** @brief Detaches from the bus and stops the tick, before a reset or jump. */
void vmxDeckBlUsbStop(void);

#ifdef __cplusplus
}
#endif
