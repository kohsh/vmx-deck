/**
 * @file SecureRandom_posix.cpp
 * @brief `SecureRandom` on macOS and Linux: `getentropy()`.
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_auth/SecureRandom.h>

/* ==== System Includes ===================================================== */
#include <sys/random.h> // getentropy() (macOS, glibc 2.25+)
#include <unistd.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <cstddef>

namespace vmxdeck::client_auth
{

bool
SecureRandom::fill
(
    std::span<uint8_t> out
) noexcept
{
    // getentropy() returns at most 256 bytes per call.
    constexpr size_t kMaxChunk = 256U;
    size_t           offset    = 0U;
    while (offset < out.size())
    {
        const size_t chunk = std::min(kMaxChunk, out.size() - offset);
        if (getentropy(&out[offset], chunk) != 0)
        {
            return false;
        }
        offset += chunk;
    }
    return true;
}

} // namespace vmxdeck::client_auth
