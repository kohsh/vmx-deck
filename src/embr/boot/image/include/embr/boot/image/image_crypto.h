/**
 * @file image_crypto.h
 * @ingroup embr_boot_image
 * @brief The body hash (the first 32 bytes of SHA-512) and Ed25519 signature
 *        checks, on Monocypher.
 *
 * SHA-512 is used because standard Ed25519 already needs it, so the
 * bootloader carries one hash function, not two.
 */
#pragma once

/* ==== Library Includes ==================================================== */

#include <embr/boot/image/image_header.h>

/* ==== Standard Library Includes =========================================== */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Defines ============================================================= */

/** @brief Size of an Ed25519 public key. */
#define EMBR_BOOT_IMAGE_PUBLIC_KEY_SIZE 32U

/* ==== Types =============================================================== */

/**
 * @brief A running body hash. Opaque storage for Monocypher's SHA-512
 *        context, so this header doesn't expose Monocypher.
 */
typedef struct embrBootImageHash
{
    /** @brief Monocypher's `crypto_sha512_ctx` (checked by a static assert). */
    uint64_t storage[28];
} embrBootImageHash_t;

/* ==== Public Function Declarations ======================================== */

/** @brief Starts a body hash. */
void embrBootImageHashInit(embrBootImageHash_t *pHash);

/** @brief Adds @p len bytes to the hash. */
void embrBootImageHashUpdate(
    embrBootImageHash_t *pHash,
    const uint8_t       *pData,
    size_t               len
);

/** @brief Finishes the hash: the first 32 bytes of SHA-512. */
void embrBootImageHashFinal(
    embrBootImageHash_t *pHash,
    uint8_t              pOut[EMBR_BOOT_IMAGE_BODY_HASH_SIZE]
);

/**
 * @brief Checks the header's Ed25519 signature (over bytes 4–127) against
 *        @p pPublicKey. Returns true only for a valid signature.
 */
bool embrBootImageSignatureCheck(
    const uint8_t pRaw[EMBR_BOOT_IMAGE_HEADER_SIZE],
    const uint8_t pPublicKey[EMBR_BOOT_IMAGE_PUBLIC_KEY_SIZE]
);

#ifdef __cplusplus
}
#endif
