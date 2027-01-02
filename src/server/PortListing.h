/**
 * @file PortListing.h
 * @ingroup vmxdeck_server
 * @brief `server --list-ports`: the serial ports and their VMX Deck match scores.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <embr/link/serial/SerialDiscovery.h>

/* ==== Standard Library Includes =========================================== */
#include <functional>
#include <iosfwd>
#include <vector>

namespace vmxdeck::server
{

/** @brief Lists serial ports (empty means `embr::link::enumerateSerialPorts()`). */
using SerialPortEnumerator =
    std::function<std::vector<embr::link::SerialPortInfo>()>;

/**
 * @brief Prints every detected serial port with its VMX Deck match score
 *        (`vmxdeck::host_service::vmxDeckDeviceCriteria()`), marking the best
 *        one.
 * @param pOut       Output stream (`std::cout` if null).
 * @param enumerator Port lister; empty uses
 *                   `embr::link::enumerateSerialPorts()`.
 */
void listSerialPorts(
    std::ostream               *pOut       = nullptr,
    const SerialPortEnumerator &enumerator = {}
);

} // namespace vmxdeck::server
