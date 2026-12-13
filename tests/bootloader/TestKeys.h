/**
 * @file TestKeys.h
 * @brief Deterministic Ed25519 key pairs and a header builder for the
 *        bootloader tests. Test keys only: they sign nothing that ships.
 */
#pragma once

#include <embr/boot/image/crc32.h>
#include <embr/boot/image/image_crypto.h>
#include <embr/boot/image/image_header.h>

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
            &pRaw[EMBR_BOOT_IMAGE_OFF_SIGNATURE], secretKey.data(),
            &pRaw[EMBR_BOOT_IMAGE_SIGNED_BEGIN],
            EMBR_BOOT_IMAGE_SIGNED_END - EMBR_BOOT_IMAGE_SIGNED_BEGIN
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
inline embrBootImageHeader_t
describeBody(
    const std::vector<uint8_t> &body,
    uint32_t                    boardId,
    uint32_t                    loadAddress
)
{
    embrBootImageHeader_t header{};
    header.headerVersion = EMBR_BOOT_IMAGE_HEADER_VERSION;
    header.headerSize    = EMBR_BOOT_IMAGE_HEADER_SIZE;
    header.boardId       = boardId;
    header.loadAddress   = loadAddress;
    header.bodySize      = static_cast<uint32_t>(body.size());
    header.bodyCrc       = embrBootImageCrc32Update(
        EMBR_BOOT_IMAGE_CRC32_INIT, body.data(), body.size()
    );
    embrBootImageHash_t hash;
    embrBootImageHashInit(&hash);
    embrBootImageHashUpdate(&hash, body.data(), body.size());
    embrBootImageHashFinal(&hash, header.bodyHash);
    header.version         = 0x01020003U;
    header.signatureScheme = EMBR_BOOT_IMAGE_SIG_NONE;
    return header;
}

/** @brief Encodes, optionally signs (with key slot @p keyId) and seals a header. */
inline std::array<uint8_t, EMBR_BOOT_IMAGE_HEADER_SIZE>
sealHeader(
    embrBootImageHeader_t header,
    const TestKey        *pKey,
    uint8_t               keyId = 0
)
{
    std::array<uint8_t, EMBR_BOOT_IMAGE_HEADER_SIZE> raw{};
    if (pKey != nullptr)
    {
        header.signatureScheme = EMBR_BOOT_IMAGE_SIG_ED25519;
        header.keyId           = keyId;
    }
    embrBootImageHeaderEncode(&header, raw.data());
    if (pKey != nullptr)
    {
        pKey->sign(raw.data());
    }
    embrBootImageHeaderSeal(raw.data());
    return raw;
}

} // namespace vmxdeck::bltest
