/**
 * @file TestKeys.h
 * @brief Deterministic Ed25519 key pairs and a header builder for the
 *        bootloader tests. Test keys only: they sign nothing that ships.
 */
#pragma once

#include <vmxdeck/firmware_image/crc32.h>
#include <vmxdeck/firmware_image/image_crypto.h>
#include <vmxdeck/firmware_image/image_header.h>

#include <monocypher-ed25519.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

namespace vmxdeck::bltest
{

/** @brief An Ed25519 key pair made from a fixed seed. */
struct TestKey
{
    std::array<uint8_t, 64> secretKey{};
    std::array<uint8_t, 32> publicKey{};

    explicit TestKey(
        uint8_t seedByte
    )
    {
        std::array<uint8_t, 32> seed{};
        for (size_t i = 0; i < seed.size(); ++i)
        {
            seed[i] = static_cast<uint8_t>(seedByte + i);
        }
        crypto_ed25519_key_pair(
            secretKey.data(), publicKey.data(), seed.data()
        );
    }

    /** @brief Signs header bytes 4–127 into the signature field. */
    void sign(
        uint8_t *pRaw
    ) const
    {
        crypto_ed25519_sign(
            &pRaw[VMXDECK_FW_OFF_SIGNATURE], secretKey.data(),
            &pRaw[VMXDECK_FW_SIGNED_BEGIN],
            VMXDECK_FW_SIGNED_END - VMXDECK_FW_SIGNED_BEGIN
        );
    }
};

/** @brief A body of @p size bytes with a recognisable pattern. */
inline std::vector<uint8_t>
makeBody(
    size_t  size,
    uint8_t salt = 0
)
{
    std::vector<uint8_t> body(size);
    for (size_t i = 0; i < size; ++i)
    {
        body[i] = static_cast<uint8_t>(((i * 31U) + salt) ^ (i >> 8U));
    }
    return body;
}

/** @brief Fills the header fields that describe @p body. */
inline vmxDeckFwHeader_t
describeBody(
    const std::vector<uint8_t> &body,
    uint32_t                    boardId,
    uint32_t                    loadAddress
)
{
    vmxDeckFwHeader_t header{};
    header.headerVersion = VMXDECK_FW_HEADER_VERSION;
    header.headerSize    = VMXDECK_FW_HEADER_SIZE;
    header.boardId       = boardId;
    header.loadAddress   = loadAddress;
    header.bodySize      = static_cast<uint32_t>(body.size());
    header.bodyCrc =
        vmxDeckFwCrc32Update(VMXDECK_FW_CRC32_INIT, body.data(), body.size());
    vmxDeckFwHash_t hash;
    vmxDeckFwHashInit(&hash);
    vmxDeckFwHashUpdate(&hash, body.data(), body.size());
    vmxDeckFwHashFinal(&hash, header.bodyHash);
    header.version         = 0x01020003U;
    header.signatureScheme = VMXDECK_FW_SIG_NONE;
    return header;
}

/** @brief Encodes, optionally signs (with key slot @p keyId) and seals a header. */
inline std::array<uint8_t, VMXDECK_FW_HEADER_SIZE>
sealHeader(
    vmxDeckFwHeader_t header,
    const TestKey    *pKey,
    uint8_t           keyId = 0
)
{
    std::array<uint8_t, VMXDECK_FW_HEADER_SIZE> raw{};
    if (pKey != nullptr)
    {
        header.signatureScheme = VMXDECK_FW_SIG_ED25519;
        header.keyId           = keyId;
    }
    vmxDeckFwHeaderEncode(&header, raw.data());
    if (pKey != nullptr)
    {
        pKey->sign(raw.data());
    }
    vmxDeckFwHeaderSeal(raw.data());
    return raw;
}

} // namespace vmxdeck::bltest
