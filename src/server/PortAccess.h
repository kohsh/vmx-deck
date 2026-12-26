/**
 * @file PortAccess.h
 * @ingroup vmxdeck_server
 * @brief Finds decks the server isn't allowed to open.
 *
 * CMake compiles exactly one implementation: `PortAccess_posix.cpp`, or
 * `PortAccess_windows.cpp`, where every user may open them.
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <string>
#include <vector>

namespace vmxdeck::server
{

/** @brief Ports of decks plugged in that this user may not open. */
std::vector<std::string> decksWithoutAccess();

} // namespace vmxdeck::server
