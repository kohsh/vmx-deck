/**
 * @file Hex.cpp
 * @ingroup vmxdeck_client_auth
 * @brief Lowercase hexadecimal text.
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_auth/Hex.h>

namespace vmxdeck::client_auth
{

/* ==== Public Function Implementations ===================================== */

std::string
Hex::encode
(
    std::span<const uint8_t> bytes
)
{
    constexpr std::string_view kDigits = "0123456789abcdef";
    std::string                out;
    out.reserve(bytes.size() * 2U);
    for (const uint8_t byte : bytes)
    {
        out.push_back(kDigits[byte >> 4U]);
        out.push_back(kDigits[byte & 0x0FU]);
    }
    return out;
}

bool
Hex::decode
(
    std::string_view   text,
    std::span<uint8_t> out
)
{
    if (text.size() != (out.size() * 2U))
    {
        return false;
    }
    const auto nibble = [](char c) -> int
    {
        if ((c >= '0') && (c <= '9'))
        {
            return c - '0';
        }
        if ((c >= 'a') && (c <= 'f'))
        {
            return (c - 'a') + 10;
        }
        if ((c >= 'A') && (c <= 'F'))
        {
            return (c - 'A') + 10;
        }
        return -1;
    };
    for (size_t i = 0U; i < out.size(); ++i)
    {
        const int high = nibble(text[i * 2U]);
        const int low  = nibble(text[(i * 2U) + 1U]);
        if ((high < 0) || (low < 0))
        {
            return false;
        }
        out[i] = static_cast<uint8_t>(
            (static_cast<unsigned>(high) << 4U) | static_cast<unsigned>(low)
        );
    }
    return true;
}

} // namespace vmxdeck::client_auth
