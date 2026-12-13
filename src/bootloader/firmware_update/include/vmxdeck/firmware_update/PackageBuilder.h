/**
 * @file PackageBuilder.h
 * @ingroup vmxdeck_firmware_update
 * @brief Makes firmware packages from an app's binary, and Ed25519 keys to
 *        sign them.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmxdeck/firmware_update/Package.h>

/* ==== Standard Library Includes =========================================== */
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace vmxdeck::firmware_update
{

/** @brief An Ed25519 key pair (Monocypher's 64-byte secret form). */
struct SigningKey
{
    /** @brief The secret key (seed followed by the public key). */
    std::array<uint8_t, 64> secretKey{};
    /** @brief The public key. */
    Package::PublicKey publicKey{};

    /** @brief The key pair for a 32-byte @p seed. */
    static SigningKey fromSeed(std::span<const uint8_t, 32> seed);

    /** @brief Parses 64 hex digits (the seed). @throws std::invalid_argument */
    static SigningKey fromSeedHex(const std::string &hex);
};

/** @brief What goes into a package's header besides the body. */
struct PackageInfo
{
    uint32_t boardId     = 0;
    uint32_t loadAddress = 0;
    /** @brief major in bits 31–24, minor 23–16, patch 15–0. */
    uint32_t                                     version          = 0;
    uint16_t                                     minProtocolMinor = 0;
    uint16_t                                     flags            = 0;
    std::array<uint8_t, VMXDECK_FW_GIT_SHA_SIZE> gitSha{};
};

/** @brief Builds packages. */
class PackageBuilder
{
  public:
    /**
     * @brief Builds a package of @p body (padded with `0xFF` to a multiple of
     *        4). With @p key it is signed as key slot @p keyId.
     */
    static Package build(
        std::span<const uint8_t>         body,
        const PackageInfo               &info,
        const std::optional<SigningKey> &key,
        uint8_t                          keyId = 0
    );

    /** @brief Parses `major.minor.patch`. @throws std::invalid_argument */
    static uint32_t parseVersion(const std::string &text);
};

} // namespace vmxdeck::firmware_update
