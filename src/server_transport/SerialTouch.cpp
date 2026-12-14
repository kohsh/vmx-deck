/**
 * @file SerialTouch.cpp
 * @brief The 1200-baud touch, over Asio with the platform's port claim.
 */

/* ==== Application Includes ================================================ */
#include <vmxdeck/server_transport/SerialTouch.h>

#include "SerialPortControl.h"

/* ==== Library Includes ==================================================== */
#include <asio.hpp>

namespace vmxdeck::server_transport
{

/* ==== Public Function Implementations ===================================== */

SerialTouchResult
touchSerialPort
(
    const std::string &port
)
{
    constexpr unsigned kTouchBaud = 1200U;

    asio::io_context  io;
    asio::serial_port serial(io);
    asio::error_code  ec;
    serial.open(normalizeSerialPortPath(port), ec);
    if (ec)
    {
        return SerialTouchResult::Failed;
    }
    if (!claimSerialPort(serial))
    {
        serial.close(ec);
        return SerialTouchResult::Busy;
    }
    serial.set_option(asio::serial_port_base::baud_rate(kTouchBaud), ec);
    if (!isIgnorableSerialOptionError(ec))
    {
        serial.close(ec);
        return SerialTouchResult::Failed;
    }
    deassertModemLines(serial);
    serial.close(ec);
    return SerialTouchResult::Touched;
}

const char *
serialTouchResultName
(
    SerialTouchResult result
)
{
    switch (result)
    {
        case SerialTouchResult::Touched: return "touched";
        case SerialTouchResult::Busy: return "busy";
        case SerialTouchResult::Failed:
        default: return "failed";
    }
}

} // namespace vmxdeck::server_transport
