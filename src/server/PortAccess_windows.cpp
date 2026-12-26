/**
 * @file PortAccess_windows.cpp
 * @ingroup vmxdeck_server
 * @brief Serial ports need no permission on Windows.
 */

/* ==== Application Includes ================================================ */
#include "PortAccess.h"

namespace vmxdeck::server
{

/* ==== Public Function Implementations ===================================== */

std::vector<std::string>
decksWithoutAccess
(
    const std::vector<embr::link::SerialPortInfo> & /*ports*/
)
{
    return {};
}

} // namespace vmxdeck::server
