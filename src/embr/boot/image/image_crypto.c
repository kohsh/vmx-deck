/**
 * @file image_crypto.c
 * @brief Body hash and Ed25519 signature checks on Monocypher's optional
 *        SHA-512 and Ed25519 (RFC 8032).
 */

/* ==== Application Includes ================================================ */

#include <embr/boot/image/image_crypto.h>

/* ==== Library Includes ==================================================== */

#include <monocypher-ed25519.h>

/* ==== Standard Library Includes =========================================== */

#include <string.h>

/* ==== Private Macros ====================================================== */

_Static_assert(
    sizeof(crypto_sha512_ctx) <= sizeof(((embrBootImageHash_t *)0)->storage),
    "embrBootImageHash_t holds a crypto_sha512_ctx"
);

/* ==== Private Function Implementations ==================================== */

static crypto_sha512_ctx *
fwHashContext
(
    embrBootImageHash_t *pHash
)
{
    return (crypto_sha512_ctx *)(void *)pHash->storage;
}

/* ==== Public Function Implementations ===================================== */

void
embrBootImageHashInit
(
    embrBootImageHash_t *pHash
)
{
    crypto_sha512_init(fwHashContext(pHash));
}

void
embrBootImageHashUpdate
(
    embrBootImageHash_t *pHash,
    const uint8_t       *pData,
    size_t               len
)
{
    crypto_sha512_update(fwHashContext(pHash), pData, len);
}

void
embrBootImageHashFinal
(
    embrBootImageHash_t *pHash,
    uint8_t              pOut[EMBR_BOOT_IMAGE_BODY_HASH_SIZE]
)
{
    uint8_t full[64];
    crypto_sha512_final(fwHashContext(pHash), full);
    (void)memcpy(pOut, full, EMBR_BOOT_IMAGE_BODY_HASH_SIZE);
    crypto_wipe(full, sizeof full);
}

bool
embrBootImageSignatureCheck
(
    const uint8_t pRaw[EMBR_BOOT_IMAGE_HEADER_SIZE],
    const uint8_t pPublicKey[EMBR_BOOT_IMAGE_PUBLIC_KEY_SIZE]
)
{
    return crypto_ed25519_check(
               &pRaw[EMBR_BOOT_IMAGE_OFF_SIGNATURE], pPublicKey,
               &pRaw[EMBR_BOOT_IMAGE_SIGNED_BEGIN],
               EMBR_BOOT_IMAGE_SIGNED_END - EMBR_BOOT_IMAGE_SIGNED_BEGIN
           ) == 0;
}
