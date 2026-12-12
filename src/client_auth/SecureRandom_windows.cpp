/**
 * @file SecureRandom_windows.cpp
 * @brief `SecureRandom` on Windows: `BCryptGenRandom()` with the system
 *        preferred generator.
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_auth/SecureRandom.h>

/* ==== System Includes ===================================================== */
// clang-format off
#include <windows.h>
#include <bcrypt.h>
// clang-format on

/* ==== Standard Library Includes =========================================== */
#include <limits>

namespace vmxdeck::client_auth
{

bool
SecureRandom::fill
(
    std::span<uint8_t> out
) noexcept
{
    if (out.size() > std::numeric_limits<ULONG>::max())
    {
        return false;
    }
    const NTSTATUS status = BCryptGenRandom(
        nullptr, out.data(), static_cast<ULONG>(out.size()),
        BCRYPT_USE_SYSTEM_PREFERRED_RNG
    );
    return BCRYPT_SUCCESS(status);
}

} // namespace vmxdeck::client_auth
