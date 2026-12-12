/**
 * @file AppPairing.h
 * @ingroup vmxdeck_app_core
 * @brief What a host app shows to pair network clients and list them.
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <cstdint>
#include <string>
#include <vector>

namespace vmxdeck::app_core
{

/**
 * @brief A pairing code to show, with the link and QR code a phone can scan.
 *
 * Plain values only, so Swift and C++/CLI can read it directly.
 */
struct PairingOffer
{
    bool        bValid = false;      /**< False if no code could be made. */
    std::string code;                /**< Six digits, e.g. `"042917"`. */
    int64_t     expiresAtUnixMs = 0; /**< When the code lapses. */
    std::string url; /**< `http://<address>:<port>/#pair=<code>` while the web
                          mixer is serving; else empty. */
    uint32_t    qrSize = 0U; /**< The QR code's side in modules; 0 without a
                               `url`. */
    std::vector<uint8_t> qrModules; /**< `qrSize * qrSize` entries, row by
                                         row: 1 dark, 0 light. */
};

/** @brief A paired network client, as the host app lists it. */
struct PairedClient
{
    std::string id;   /**< What `AppCore::revokePairedClient()` takes. */
    std::string name; /**< What the client called itself, e.g.
                           `"iPhone · Safari"`. */
    int64_t     pairedAtUnixMs = 0; /**< When it paired. */
    int64_t     lastSeenUnixMs = 0; /**< When it last connected. */
};

} // namespace vmxdeck::app_core
