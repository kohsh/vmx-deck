/**
 * @file PortListing.cpp
 * @ingroup vmxdeck_server
 * @brief `server --list-ports`: the serial ports and their VMX Deck match scores.
 */

/* ==== Application Includes ================================================ */
#include "PortListing.h"

/* ==== Library Includes ==================================================== */
#include <embr/link/serial/SerialDiscovery.h>
#include <fmt/core.h>
#include <vmxdeck/host_service/ClientHost.h>

namespace vmxdeck::server
{

/* ==== Public Function Implementations ===================================== */

void
listSerialPorts()
{
    const auto ports    = embr::link::enumerateSerialPorts();
    const auto criteria = vmxdeck::host_service::vmxDeckDeviceCriteria();
    const auto best     = embr::link::findBestSerialPort(ports, criteria);
    if (ports.empty())
    {
        fmt::print("No serial ports detected.\n");
        return;
    }
    for (const auto &port : ports)
    {
        const int  score   = embr::link::scoreSerialPort(port, criteria);
        const bool bIsBest = best.has_value() && (best->port == port.port);
        fmt::print(
            "{}  score={:<3}{}\n", embr::link::formatSerialPortInfo(port),
            score, bIsBest ? "  <-- auto-select" : ""
        );
    }
}

} // namespace vmxdeck::server
