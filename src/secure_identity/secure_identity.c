/**
 * @file secure_identity.c
 * @ingroup vmxdeck_secure_identity
 * @brief VMX Deck's secure channel identity.
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/secure_identity/secure_identity.h>

/* ==== Public Data ========================================================= */

const embrLinkChannelIdentity_t vmxDeckSecureIdentity = {
    .magic  = {0x00U, 0x00U, 'V', 'X', 'S', 'C', '0', '1'},
    .pLabel = "VMX Deck secure channel v1",
};
