/**
 * @file PairingTypes.cpp
 * @brief `vmxdeck::client_auth::PairingCode`'s text form.
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_auth/PairingTypes.h>

namespace vmxdeck::client_auth
{

std::string
PairingCode::text() const
{
    constexpr uint32_t kCodeRange = 1000000U;
    std::string        digits     = std::to_string(code % kCodeRange);
    digits.insert(0U, VMXDECK_PAIRING_CODE_DIGITS - digits.size(), '0');
    return digits;
}

} // namespace vmxdeck::client_auth
