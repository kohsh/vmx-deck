/**
 * @file PortProbe.h
 * @ingroup vmxdeck_web_service
 * @brief Tells whether another program is listening on a port.
 */

#pragma once

/* ==== Standard Library Includes =========================================== */
#include <cstdint>
#include <string>

namespace vmxdeck::web_service
{

/* ==== Function Prototypes ================================================= */

/**
 * @brief True if another socket already has @p port on @p host, where the
 *        system wouldn't say so by itself.
 *
 * Crow opens its port with `SO_REUSEADDR`. On Windows that lets two programs
 * listen on one port, and either may get a connection, so the Windows version
 * asks for the port without it first. Elsewhere Crow's own attempt fails, and
 * this returns false.
 */
[[nodiscard]] bool isPortTaken(const std::string &host, uint16_t port);

} // namespace vmxdeck::web_service
