/**
 * @file image_crypto.c
 * @brief Body hash and Ed25519 signature checks on Monocypher's optional
 *        SHA-512 and Ed25519 (RFC 8032).
 */

/* ==== Application Includes ================================================ */

#include <vmxdeck/firmware_image/image_crypto.h>

/* ==== Library Includes ==================================================== */

#include <monocypher-ed25519.h>

/* ==== Standard Library Includes =========================================== */

#include <string.h>

/* ==== Private Macros ====================================================== */

_Static_assert(
    sizeof(crypto_sha512_ctx) <= sizeof(((vmxDeckFwHash_t *)0)->storage),
    "vmxDeckFwHash_t holds a crypto_sha512_ctx"
);

/* ==== Private Function Implementations ==================================== */

static crypto_sha512_ctx *
fwHashContext
(
    vmxDeckFwHash_t *pHash
)
{
    return (crypto_sha512_ctx *)(void *)pHash->storage;
}

/* ==== Public Function Implementations ===================================== */

void
vmxDeckFwHashInit
(
    vmxDeckFwHash_t *pHash
)
{
    crypto_sha512_init(fwHashContext(pHash));
}

void
vmxDeckFwHashUpdate
(
    vmxDeckFwHash_t *pHash,
    const uint8_t   *pData,
    size_t           len
)
{
    crypto_sha512_update(fwHashContext(pHash), pData, len);
}

void
vmxDeckFwHashFinal
(
    vmxDeckFwHash_t *pHash,
    uint8_t          pOut[VMXDECK_FW_BODY_HASH_SIZE]
)
{
    uint8_t full[64];
    crypto_sha512_final(fwHashContext(pHash), full);
    (void)memcpy(pOut, full, VMXDECK_FW_BODY_HASH_SIZE);
    crypto_wipe(full, sizeof full);
}

bool
vmxDeckFwSignatureCheck
(
    const uint8_t pRaw[VMXDECK_FW_HEADER_SIZE],
    const uint8_t pPublicKey[VMXDECK_FW_PUBLIC_KEY_SIZE]
)
{
    return crypto_ed25519_check(
               &pRaw[VMXDECK_FW_OFF_SIGNATURE], pPublicKey,
               &pRaw[VMXDECK_FW_SIGNED_BEGIN],
               VMXDECK_FW_SIGNED_END - VMXDECK_FW_SIGNED_BEGIN
           ) == 0;
}
