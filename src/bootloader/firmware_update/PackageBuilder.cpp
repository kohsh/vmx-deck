/**
 * @file PackageBuilder.cpp
 * @ingroup vmxdeck_firmware_update
 * @brief Builds and signs firmware packages.
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/firmware_image/crc32.h>
#include <vmxdeck/firmware_image/image_crypto.h>
#include <vmxdeck/firmware_update/PackageBuilder.h>

#include <monocypher-ed25519.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <cstdlib>
#include <stdexcept>

namespace vmxdeck::firmware_update
{

/* ==== Public Function Implementations ===================================== */

SigningKey
SigningKey::fromSeed
(
    std::span<const uint8_t, 32> seed
)
{
    SigningKey              key;
    std::array<uint8_t, 32> copy{};
    std::ranges::copy(seed, copy.begin());
    crypto_ed25519_key_pair(
        key.secretKey.data(), key.publicKey.data(), copy.data()
    );
    return key;
}

SigningKey
SigningKey::fromSeedHex
(
    const std::string &hex
)
{
    std::string digits;
    for (char const c : hex)
    {
        if (std::isxdigit(static_cast<unsigned char>(c)) != 0)
        {
            digits.push_back(c);
        }
    }
    if (digits.size() != 64U)
    {
        throw std::invalid_argument("a signing key seed is 64 hex digits");
    }
    std::array<uint8_t, 32> seed{};
    for (size_t i = 0; i < seed.size(); ++i)
    {
        seed[i] = static_cast<uint8_t>(
            std::stoul(digits.substr(2U * i, 2U), nullptr, 16)
        );
    }
    return fromSeed(seed);
}

Package
PackageBuilder::build
(
    std::span<const uint8_t>         body,
    const PackageInfo               &info,
    const std::optional<SigningKey> &key,
    uint8_t                          keyId
)
{
    std::vector<uint8_t> padded(body.begin(), body.end());
    while ((padded.size() % 4U) != 0U)
    {
        padded.push_back(0xFF);
    }

    vmxDeckFwHeader_t header{};
    header.headerVersion = VMXDECK_FW_HEADER_VERSION;
    header.headerSize    = VMXDECK_FW_HEADER_SIZE;
    header.boardId       = info.boardId;
    header.loadAddress   = info.loadAddress;
    header.bodySize      = static_cast<uint32_t>(padded.size());
    header.bodyCrc       = vmxDeckFwCrc32Update(
        VMXDECK_FW_CRC32_INIT, padded.data(), padded.size()
    );
    vmxDeckFwHash_t hash;
    vmxDeckFwHashInit(&hash);
    vmxDeckFwHashUpdate(&hash, padded.data(), padded.size());
    vmxDeckFwHashFinal(&hash, header.bodyHash);
    header.version          = info.version;
    header.minProtocolMinor = info.minProtocolMinor;
    header.flags            = info.flags;
    std::ranges::copy(info.gitSha, header.gitSha);
    header.signatureScheme = key ? VMXDECK_FW_SIG_ED25519 : VMXDECK_FW_SIG_NONE;
    header.keyId           = key ? keyId : 0U;

    std::vector<uint8_t> bytes(VMXDECK_FW_HEADER_SIZE);
    vmxDeckFwHeaderEncode(&header, bytes.data());
    if (key)
    {
        crypto_ed25519_sign(
            &bytes[VMXDECK_FW_OFF_SIGNATURE], key->secretKey.data(),
            &bytes[VMXDECK_FW_SIGNED_BEGIN],
            VMXDECK_FW_SIGNED_END - VMXDECK_FW_SIGNED_BEGIN
        );
    }
    vmxDeckFwHeaderSeal(bytes.data());
    bytes.insert(bytes.end(), padded.begin(), padded.end());
    return Package::parse(bytes);
}

uint32_t
PackageBuilder::parseVersion
(
    const std::string &text
)
{
    unsigned long parts[3] = {0, 0, 0};
    size_t        pos      = 0;
    for (int i = 0; i < 3; ++i)
    {
        size_t used  = 0;
        parts[i]     = std::stoul(text.substr(pos), &used, 10);
        pos         += used;
        if (i < 2)
        {
            if (pos >= text.size() || text[pos] != '.')
            {
                throw std::invalid_argument("a version is major.minor.patch");
            }
            ++pos;
        }
    }
    if (pos != text.size() || parts[0] > 255 || parts[1] > 255 ||
        parts[2] > 65535)
    {
        throw std::invalid_argument(
            "a version is major.minor.patch (255.255.65535 at most)"
        );
    }
    return static_cast<uint32_t>(
        (parts[0] << 24U) | (parts[1] << 16U) | parts[2]
    );
}

} // namespace vmxdeck::firmware_update
