/**
 * @file PairingTypes.h
 * @ingroup vmxdeck_client_auth
 * @brief The values `vmxdeck::client_auth::PairingStore` hands out.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmxdeck/wire_protocol/vmx_serial_if.h>

/* ==== Standard Library Includes =========================================== */
#include <array>
#include <chrono>
#include <cstdint>
#include <string>

namespace vmxdeck::client_auth
{

/** @brief A paired client's access token (`VMXDECK_TOKEN_SIZE` bytes). */
using AccessToken = std::array<uint8_t, VMXDECK_TOKEN_SIZE>;

/** @brief One paired client, as the host app lists it. */
struct PairedDevice
{
    std::string id;   /**< Random, stable; what `revoke()` takes. */
    std::string name; /**< What the client called itself when pairing. */
    std::chrono::system_clock::time_point pairedAt; /**< When it paired. */
    std::chrono::system_clock::time_point lastSeen; /**< Last authenticated. */
};

/** @brief A pairing code the host app shows, until it expires or is used. */
struct PairingCode
{
    uint32_t                              code = 0U; /**< 0 to 999999. */
    std::chrono::system_clock::time_point expiresAt; /**< When it lapses. */

    /** @brief The code as six digits, e.g. `"042917"`. */
    [[nodiscard]] std::string text() const;
};

/** @brief A successful pairing: the new device and the token it keeps. */
struct Pairing
{
    PairedDevice device; /**< The new paired device. */
    AccessToken token{}; /**< Sent to the client once; only its hash is kept. */
};

} // namespace vmxdeck::client_auth
