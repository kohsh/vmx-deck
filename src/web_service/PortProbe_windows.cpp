/**
 * @file PortProbe_windows.cpp
 * @ingroup vmxdeck_web_service
 * @brief Asks Windows for the port without `SO_REUSEADDR`.
 */

/* ==== Application Includes ================================================ */
#include "PortProbe.h"

/* ==== Library Includes ==================================================== */
#include <asio.hpp>

namespace vmxdeck::web_service
{

/* ==== Function Implementations ============================================ */

bool
isPortTaken
(
    const std::string &host,
    uint16_t           port
)
{
    if (port == 0U)
    {
        return false; // The system picks a free one
    }
    asio::error_code ec;
    const auto       address = asio::ip::make_address(host, ec);
    if (ec)
    {
        return false; // Crow reports it
    }
    const asio::ip::tcp::endpoint endpoint(address, port);
    asio::io_context              context;
    asio::ip::tcp::acceptor       probe(context);
    probe.open(endpoint.protocol(), ec);
    if (ec)
    {
        return false;
    }
    probe.bind(endpoint, ec);
    return (ec == asio::error::address_in_use) ||
           (ec == asio::error::access_denied);
}

} // namespace vmxdeck::web_service
