/**
 * @file SerialTouch.h
 * @ingroup vmxdeck_server_transport
 * @brief The 1200-baud touch that sends a deck to its bootloader.
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <cstdint>
#include <string>

namespace vmxdeck::server_transport
{

/** @brief What `touchSerialPort()` did. */
enum class SerialTouchResult : uint8_t
{
    Touched, /**< Opened at 1200 baud and dropped DTR. */
    Busy,    /**< Another process holds the port (a running VMX Deck app). */
    Failed,  /**< The port could not be opened. */
};

/**
 * @brief Opens @p port, claims it as `SerialTransport` does (so it never
 *        touches a deck another host is serving), sets 1200 baud and drops
 *        DTR, then closes it. A deck that sees this resets into its
 *        bootloader.
 */
SerialTouchResult touchSerialPort(const std::string &port);

/** @brief A name for @p result, for logs. */
const char *serialTouchResultName(SerialTouchResult result);

} // namespace vmxdeck::server_transport
