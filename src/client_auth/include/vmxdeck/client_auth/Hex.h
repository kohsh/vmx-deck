/**
 * @file Hex.h
 * @ingroup vmxdeck_client_auth
 * @brief Lowercase hexadecimal text for keys, hashes and ids.
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace vmxdeck::client_auth
{

/** @brief Lowercase hexadecimal text for keys, hashes and ids. */
class Hex
{
  public:
    /** @brief @p bytes as lowercase hex, two digits a byte. */
    [[nodiscard]] static std::string encode(std::span<const uint8_t> bytes);

    /**
     * @brief Reads exactly `out.size()` bytes of hex (either case).
     * @return False if @p text is the wrong length or not hex.
     */
    [[nodiscard]] static bool
    decode(std::string_view text, std::span<uint8_t> out);
};

} // namespace vmxdeck::client_auth
