/**
 * @file PortListing.cpp
 * @ingroup vmxdeck_server
 * @brief `server --list-ports`: the serial ports and their VMX Deck match scores.
 */

/* ==== Application Includes ================================================ */
#include "PortListing.h"

/* ==== Library Includes ==================================================== */
#include <embr/link/serial/SerialDiscovery.h>
#include <fmt/format.h>
#include <vmxdeck/host_service/ClientHost.h>

/* ==== Standard Library Includes =========================================== */
#include <iostream>
#include <ostream>

namespace vmxdeck::server
{

/* ==== Public Function Implementations ===================================== */

void
listSerialPorts
(
    std::ostream               *pOut,
    const SerialPortEnumerator &enumerator
)
{
    std::ostream &out = (pOut != nullptr) ? *pOut : std::cout;
    const auto    ports =
        enumerator ? enumerator() : embr::link::enumerateSerialPorts();
    const auto criteria = vmxdeck::host_service::vmxDeckDeviceCriteria();
    const auto best     = embr::link::findBestSerialPort(ports, criteria);
    if (ports.empty())
    {
        out << "No serial ports detected.\n";
        return;
    }
    for (const auto &port : ports)
    {
        const int  score   = embr::link::scoreSerialPort(port, criteria);
        const bool bIsBest = best.has_value() && (best->port == port.port);
        out << fmt::format(
            "{}  score={:<3}{}\n", embr::link::formatSerialPortInfo(port),
            score, bIsBest ? "  <-- auto-select" : ""
        );
    }
}

} // namespace vmxdeck::server
