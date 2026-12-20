/**
 * @file bl_keys.h
 * @ingroup vmxdeck_bootloader_board
 * @brief The keys every VMX Deck bootloader trusts: the test signing key
 *        (tests/bootloader/keys) and the release signing key, shared by the
 *        bootloader image (main.c) and ESP-IDF's 2nd-stage bootloader
 *        (esp32_common's bl_bsp.c).
 */
#pragma once

/* ==== Library Includes ==================================================== */

#include <embr/boot/core/bl_hal.h>
#include <embr/boot/image/image_crypto.h>

/* ==== Standard Library Includes =========================================== */

#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Defines ============================================================= */

/** @brief The test signing key's ID (tests/bootloader/keys). Release
 *         bootloaders trust it too, so anyone can build firmware for their
 *         own deck (the deck still asks for its button). */
#define VMXDECK_BL_TEST_KEY_ID 0U
/** @brief The release signing key's ID; the release workflow signs with it
 *         (docs/topics/releasing.md). */
#define VMXDECK_BL_RELEASE_KEY_ID 1U

/* ==== Public Function Implementations ===================================== */

/**
 * @brief Gives the boot configuration the two trusted keys.
 * @param pConfig The configuration (after embrBootConfigDefaults()).
 */
static inline void
vmxDeckBlConfigureKeys(
    embrBootConfig_t *pConfig
)
{
    /** @brief Ed25519 public key of the test signing key. */
    static const uint8_t kTestPublicKey[EMBR_BOOT_IMAGE_PUBLIC_KEY_SIZE] = {
        0xed, 0x54, 0xa5, 0x9f, 0xb1, 0xac, 0x3a, 0x51, 0x23, 0x93, 0x51,
        0x36, 0x29, 0x41, 0xb8, 0x68, 0xe8, 0x5a, 0x60, 0xe3, 0xd7, 0xb2,
        0x48, 0x5d, 0x82, 0x88, 0x21, 0xdc, 0x7a, 0x69, 0xc2, 0x79,
    };
    /** @brief Ed25519 public key of the release signing key (its seed is
     *         kept offline and in the release workflow's secrets, never
     *         here). */
    static const uint8_t kReleasePublicKey[EMBR_BOOT_IMAGE_PUBLIC_KEY_SIZE] = {
        0x87, 0x10, 0xba, 0x06, 0xd6, 0x84, 0x40, 0xce, 0x9e, 0xea, 0x0f,
        0x44, 0x71, 0x01, 0xcb, 0x9c, 0x22, 0xfc, 0x4d, 0x48, 0x5c, 0x98,
        0x8f, 0x52, 0x79, 0xd7, 0x20, 0x4f, 0x36, 0xa6, 0xf6, 0x3c,
    };

    pConfig->keyCount  = 2U;
    pConfig->keyIds[0] = VMXDECK_BL_TEST_KEY_ID;
    (void)memcpy(pConfig->publicKeys[0], kTestPublicKey, sizeof kTestPublicKey);
    pConfig->keyIds[1] = VMXDECK_BL_RELEASE_KEY_ID;
    (void)memcpy(
        pConfig->publicKeys[1], kReleasePublicKey, sizeof kReleasePublicKey
    );
}

#ifdef __cplusplus
}
#endif
