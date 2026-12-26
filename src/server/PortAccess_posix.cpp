/**
 * @file PortAccess_posix.cpp
 * @ingroup vmxdeck_server
 * @brief Checks the permissions of decks' serial ports.
 */

/* ==== Application Includes ================================================ */
#include "PortAccess.h"

/* ==== Library Includes ==================================================== */
#include <embr/link/serial/SerialDiscovery.h>
#include <vmxdeck/host_service/ClientHost.h>

/* ==== System Includes ===================================================== */
#include <unistd.h>

/* ==== Standard Library Includes =========================================== */
#include <cerrno>

namespace vmxdeck::server
{

/* ==== Public Function Implementations ===================================== */

std::vector<std::string>
decksWithoutAccess()
{
    std::vector<std::string> refused;
    const auto criteria = vmxdeck::host_service::vmxDeckDeviceCriteria();
    for (const auto &port : embr::link::enumerateSerialPorts())
    {
        if ((embr::link::scoreSerialPort(port, criteria) > 0) &&
            (access(port.port.c_str(), R_OK | W_OK) != 0) && (errno == EACCES))
        {
            refused.push_back(port.port);
        }
    }
    return refused;
}

} // namespace vmxdeck::server
