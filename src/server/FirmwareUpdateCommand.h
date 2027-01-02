/**
 * @file FirmwareUpdateCommand.h
 * @ingroup vmxdeck_server
 * @brief `server --update-firmware`: installs a firmware package on a deck.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmxdeck/host_service/DeckFirmwareUpdate.h>

/* ==== Standard Library Includes =========================================== */
#include <cstdint>
#include <iosfwd>
#include <string>

namespace vmxdeck::server
{

/**
 * @brief Hooks and output streams for `runFirmwareUpdate()`.
 *
 * Empty hooks in `updater` use the real host implementations
 * (`embr::link::enumerateSerialPorts()`, `embr::link::touchSerialPort()`, and
 * `embr::boot::StreamTransport`); null streams use `std::cout` and `std::cerr`.
 */
struct FirmwareUpdateCommandHooks
{
    /** @brief Port discovery, touch, transport factory and timeouts (`port` and
     *         `client.responseTimeout` are set by `runFirmwareUpdate()`). */
    host_service::DeckFirmwareUpdateConfig updater;
    std::ostream *pOut = nullptr; /**< Progress stream (`std::cout` if null). */
    std::ostream *pErr = nullptr; /**< Error stream (`std::cerr` if null). */
};

/**
 * @brief Installs the package at @p packagePath on the deck at @p port (or,
 *        if empty, the one VMX Deck plugged in, in its app or in update
 *        mode), printing progress.
 *
 * Another program holding the deck's port (a running VMX Deck app) is
 * refused, not disturbed: that app updates its decks itself.
 * @p responseTimeoutMs bounds each bootloader reply (an emulated deck is
 * slower than a real one).
 * @p hooks replaces port discovery, the touch/transport factory and output
 * streams for tests; default-constructed hooks use the real host devices and
 * standard output/error.
 * @return The process exit code.
 */
int runFirmwareUpdate(
    const std::string                &packagePath,
    const std::string                &port,
    uint32_t                          responseTimeoutMs,
    const FirmwareUpdateCommandHooks &hooks = {}
);

} // namespace vmxdeck::server
