/**
 * @file Sha256.h
 * @ingroup vmxdeck_client_auth
 * @brief SHA-256 (FIPS 180-4), for storing paired clients' tokens as hashes.
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace vmxdeck::client_auth
{

/** @brief A SHA-256 digest. */
using Sha256Digest = std::array<uint8_t, 32U>;

/** @brief Computes SHA-256 digests. */
class Sha256
{
  public:
    /** @brief The digest of @p data. */
    [[nodiscard]] static Sha256Digest digest(std::span<const uint8_t> data);

    /**
     * @brief Compares two digests in time independent of where they differ,
     *        so timing does not reveal how much of a guess was right.
     */
    [[nodiscard]] static bool
    equalConstantTime(const Sha256Digest &lhs, const Sha256Digest &rhs);
};

} // namespace vmxdeck::client_auth
