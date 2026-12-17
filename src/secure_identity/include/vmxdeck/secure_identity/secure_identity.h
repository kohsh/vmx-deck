/**
 * @file secure_identity.h
 * @brief VMX Deck's names for its secure channel and pairing files.
 *
 * @defgroup vmxdeck_secure_identity Secure Identity (C11)
 * @brief What VMX Deck passes to Embr Link: the secure channel's identity
 *        (its hello magic and key label) and the tags its host key and
 *        pairing files start with. Fixed for good: changing any of them
 *        breaks every paired client and existing file.
 * @{
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <embr/link/channel/channel.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Macros & Constants ================================================== */

/** @brief The host key file's tag: its line reads `vmxdeck-host-key 1 ...`. */
#define VMXDECK_HOST_KEY_FILE_TAG "vmxdeck-host-key"

/** @brief The pairing file's tag: its header reads `vmxdeck-pairing 1`. */
#define VMXDECK_PAIRING_FILE_TAG "vmxdeck-pairing"

/* ==== Public Data ========================================================= */

/**
 * @brief VMX Deck's secure channel: hellos start with two zero bytes (never
 *        the start of a plain wire frame) and `"VXSC01"`; the keys mix in
 *        `"VMX Deck secure channel v1"`.
 */
extern const embrLinkChannelIdentity_t vmxDeckSecureIdentity;

#ifdef __cplusplus
}
#endif

/** @} */ /* end of vmxdeck_secure_identity */
