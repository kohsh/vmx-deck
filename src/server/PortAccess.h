/**
 * @file PortAccess.h
 * @ingroup vmxdeck_server
 * @brief Finds decks the server isn't allowed to open.
 *
 * CMake compiles exactly one implementation: `PortAccess_posix.cpp`, or
 * `PortAccess_windows.cpp`, where every user may open them.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <embr/link/serial/SerialDiscovery.h>

/* ==== Standard Library Includes =========================================== */
#include <string>
#include <vector>

namespace vmxdeck::server
{

/** @brief Those of @p ports that are decks this user may not open. */
std::vector<std::string>
decksWithoutAccess(const std::vector<embr::link::SerialPortInfo> &ports);

} // namespace vmxdeck::server
