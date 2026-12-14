/**
 * @file FirmwareUpdateCommand.h
 * @ingroup vmxdeck_server
 * @brief `server --update-firmware`: installs a firmware package on a deck.
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <cstdint>
#include <string>

namespace vmxdeck::server
{

/**
 * @brief Installs the package at @p packagePath on the deck at @p port (or,
 *        if empty, the one VMX Deck plugged in, in its app or in update
 *        mode), printing progress.
 *
 * Another program holding the deck's port (a running VMX Deck app) is
 * refused, not disturbed: that app updates its decks itself.
 * @p responseTimeoutMs bounds each bootloader reply (an emulated deck is
 * slower than a real one).
 * @return The process exit code.
 */
int runFirmwareUpdate(
    const std::string &packagePath,
    const std::string &port,
    uint32_t           responseTimeoutMs
);

} // namespace vmxdeck::server
