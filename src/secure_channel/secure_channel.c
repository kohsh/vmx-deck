/**
 * @file secure_channel.c
 * @ingroup vmxdeck_secure_channel
 * @brief The encrypted channel: hellos, key agreement and records.
 */

/* ==== Application Includes ================================================ */
#include <vmxdeck/secure_channel/secure_channel.h>

/* ==== Library Includes ==================================================== */
#include <monocypher.h>

/* ==== Standard Library Includes =========================================== */
#include <string.h>

/* ==== Macros & Constants ================================================== */

/** @brief Monocypher's nonce and tag sizes. */
#define VMXDECK_SECURE_NONCE_SIZE (24U)
#define VMXDECK_SECURE_TAG_SIZE   (16U)
/** @brief Bytes of hashed transcript that key the key derivation. */
#define VMXDECK_SECURE_TRANSCRIPT_SIZE (64U)

const uint8_t vmxDeckSecureMagic[VMXDECK_SECURE_MAGIC_SIZE] = {
    0x00U,        0x00U,        (uint8_t)'V', (uint8_t)'X',
    (uint8_t)'S', (uint8_t)'C', (uint8_t)'0', (uint8_t)'1',
};

/** @brief Names the protocol in the transcript, so keys never mix with
 *         another protocol's. */
static const char protocolName[] = "VMX Deck secure channel v1";

/* ==== Forward Declarations ================================================ */

static bool s_deriveKeys(
    vmxDeckSecureChannel_t *pChannel,
    const uint8_t          *pPeerEphemeral,
    const uint8_t          *pClientHello,
    const uint8_t          *pHostHello
);
static void s_hostHello(const vmxDeckSecureChannel_t *pChannel, uint8_t *pOut);
static void s_nonce(uint64_t counter, uint8_t *pNonce);
static vmxDeckSecureState_t s_fail(vmxDeckSecureChannel_t *pChannel);
static size_t               s_needed(const vmxDeckSecureChannel_t *pChannel);
static bool                 s_consume(
    vmxDeckSecureChannel_t *pChannel,
    vmxDeckSecureSink_t     onPlain,
    vmxDeckSecureSink_t     onWire,
    void                   *pUserData
);

/* ==== Public Function Implementations ===================================== */

void
vmxDeckSecureInitClient
(
    vmxDeckSecureChannel_t *pChannel,
    const uint8_t          *pRandom
)
{
    memset(pChannel, 0, sizeof(*pChannel));
    pChannel->role = (uint8_t)VMXDECK_SECURE_ROLE_CLIENT;
    memcpy(pChannel->ephemeralSecret, pRandom, VMXDECK_SECURE_KEY_SIZE);
    crypto_x25519_public_key(
        pChannel->ephemeralPublic, pChannel->ephemeralSecret
    );
}

void
vmxDeckSecureInitHost
(
    vmxDeckSecureChannel_t *pChannel,
    const uint8_t          *pHostSecret,
    const uint8_t          *pRandom
)
{
    memset(pChannel, 0, sizeof(*pChannel));
    pChannel->role = (uint8_t)VMXDECK_SECURE_ROLE_HOST;
    memcpy(pChannel->hostSecret, pHostSecret, VMXDECK_SECURE_KEY_SIZE);
    crypto_x25519_public_key(pChannel->hostPublic, pChannel->hostSecret);
    memcpy(pChannel->ephemeralSecret, pRandom, VMXDECK_SECURE_KEY_SIZE);
    crypto_x25519_public_key(
        pChannel->ephemeralPublic, pChannel->ephemeralSecret
    );
}

void
vmxDeckSecureClientHello
(
    const vmxDeckSecureChannel_t *pChannel,
    uint8_t                      *pOut
)
{
    memcpy(pOut, vmxDeckSecureMagic, VMXDECK_SECURE_MAGIC_SIZE);
    memcpy(
        &pOut[VMXDECK_SECURE_MAGIC_SIZE], pChannel->ephemeralPublic,
        VMXDECK_SECURE_KEY_SIZE
    );
}

vmxDeckSecureState_t
vmxDeckSecureFeed
(
    vmxDeckSecureChannel_t *pChannel,
    const uint8_t          *pData,
    size_t                  len,
    vmxDeckSecureSink_t     onPlain,
    vmxDeckSecureSink_t     onWire,
    void                   *pUserData
)
{
    size_t at = 0U;
    while ((at < len) && (pChannel->state != (uint8_t)VMXDECK_SECURE_FAILED))
    {
        const size_t needed = s_needed(pChannel);
        size_t       take   = needed - pChannel->inLen;
        if (take > (len - at))
        {
            take = len - at;
        }
        memcpy(&pChannel->in[pChannel->inLen], &pData[at], take);
        pChannel->inLen += take;
        at              += take;
        if (pChannel->inLen < needed)
        {
            continue; // A record's length is known once two bytes are in.
        }
        if ((pChannel->inLen == s_needed(pChannel)) &&
            !s_consume(pChannel, onPlain, onWire, pUserData))
        {
            return s_fail(pChannel);
        }
    }
    return (vmxDeckSecureState_t)pChannel->state;
}

size_t
vmxDeckSecureSeal
(
    vmxDeckSecureChannel_t *pChannel,
    const uint8_t          *pPlain,
    size_t                  len,
    uint8_t                *pOut,
    size_t                  outCap
)
{
    if ((pChannel->state != (uint8_t)VMXDECK_SECURE_ESTABLISHED) ||
        (len > VMXDECK_SECURE_MAX_PLAIN) ||
        (outCap < (len + VMXDECK_SECURE_RECORD_OVERHEAD)))
    {
        return 0U;
    }
    pOut[0] = (uint8_t)(len & 0xFFU);
    pOut[1] = (uint8_t)((len >> 8U) & 0xFFU);
    uint8_t nonce[VMXDECK_SECURE_NONCE_SIZE];
    s_nonce(pChannel->txCounter, nonce);
    pChannel->txCounter++;
    crypto_aead_lock(
        &pOut[VMXDECK_SECURE_RECORD_OVERHEAD], &pOut[2], pChannel->txKey, nonce,
        pOut, 2U, pPlain, len
    );
    return len + VMXDECK_SECURE_RECORD_OVERHEAD;
}

vmxDeckSecureState_t
vmxDeckSecureGetState
(
    const vmxDeckSecureChannel_t *pChannel
)
{
    return (vmxDeckSecureState_t)pChannel->state;
}

const uint8_t *
vmxDeckSecureHostKey
(
    const vmxDeckSecureChannel_t *pChannel
)
{
    return pChannel->hostPublic;
}

void
vmxDeckSecureWipe
(
    vmxDeckSecureChannel_t *pChannel
)
{
    crypto_wipe(pChannel, sizeof(*pChannel));
}

void
vmxDeckSecurePublicKey
(
    const uint8_t *pSecret,
    uint8_t       *pPublic
)
{
    crypto_x25519_public_key(pPublic, pSecret);
}

void
vmxDeckSecureFingerprint
(
    const uint8_t *pPublic,
    uint8_t       *pOut
)
{
    crypto_blake2b(
        pOut, VMXDECK_SECURE_FINGERPRINT_SIZE, pPublic, VMXDECK_SECURE_KEY_SIZE
    );
}

/* ==== Static Function Implementations ===================================== */

/** @brief How many bytes the current hello or record takes. */
static size_t
s_needed
(
    const vmxDeckSecureChannel_t *pChannel
)
{
    if (pChannel->state == (uint8_t)VMXDECK_SECURE_HANDSHAKING)
    {
        return (pChannel->role == (uint8_t)VMXDECK_SECURE_ROLE_HOST)
                   ? VMXDECK_SECURE_CLIENT_HELLO_SIZE
                   : VMXDECK_SECURE_HOST_HELLO_SIZE;
    }
    if (pChannel->inLen < 2U)
    {
        return 2U;
    }
    const size_t plain =
        (size_t)pChannel->in[0] | ((size_t)pChannel->in[1] << 8U);
    // Too long: claim only what is in, so the caller's check fails it.
    return (plain > VMXDECK_SECURE_MAX_PLAIN)
               ? pChannel->inLen
               : (plain + VMXDECK_SECURE_RECORD_OVERHEAD);
}

/** @brief Handles the complete hello or record in `in`. */
static bool
s_consume
(
    vmxDeckSecureChannel_t *pChannel,
    vmxDeckSecureSink_t     onPlain,
    vmxDeckSecureSink_t     onWire,
    void                   *pUserData
)
{
    const size_t inLen = pChannel->inLen;
    pChannel->inLen    = 0U;
    if (pChannel->state == (uint8_t)VMXDECK_SECURE_HANDSHAKING)
    {
        if (memcmp(
                pChannel->in, vmxDeckSecureMagic, VMXDECK_SECURE_MAGIC_SIZE
            ) != 0)
        {
            return false;
        }
        const uint8_t *pPeerEphemeral =
            &pChannel->in[VMXDECK_SECURE_MAGIC_SIZE];
        if (pChannel->role == (uint8_t)VMXDECK_SECURE_ROLE_HOST)
        {
            uint8_t hello[VMXDECK_SECURE_HOST_HELLO_SIZE];
            s_hostHello(pChannel, hello);
            if (!s_deriveKeys(pChannel, pPeerEphemeral, pChannel->in, hello))
            {
                return false;
            }
            if (onWire != NULL)
            {
                onWire(hello, sizeof(hello), pUserData);
            }
            return true;
        }
        memcpy(
            pChannel->hostPublic, &pPeerEphemeral[VMXDECK_SECURE_KEY_SIZE],
            VMXDECK_SECURE_KEY_SIZE
        );
        uint8_t hello[VMXDECK_SECURE_CLIENT_HELLO_SIZE];
        vmxDeckSecureClientHello(pChannel, hello);
        return s_deriveKeys(pChannel, pPeerEphemeral, hello, pChannel->in);
    }

    if (inLen < VMXDECK_SECURE_RECORD_OVERHEAD)
    {
        return false; // The length was too long.
    }
    const size_t plain = inLen - VMXDECK_SECURE_RECORD_OVERHEAD;
    uint8_t      nonce[VMXDECK_SECURE_NONCE_SIZE];
    s_nonce(pChannel->rxCounter, nonce);
    uint8_t *pText = &pChannel->in[VMXDECK_SECURE_RECORD_OVERHEAD];
    if (crypto_aead_unlock(
            pText, &pChannel->in[2], pChannel->rxKey, nonce, pChannel->in, 2U,
            pText, plain
        ) != 0)
    {
        return false;
    }
    pChannel->rxCounter++;
    if ((plain > 0U) && (onPlain != NULL))
    {
        onPlain(pText, plain, pUserData);
    }
    return true;
}

/** @brief The host's hello: magic, ephemeral key, static key. */
static void
s_hostHello
(
    const vmxDeckSecureChannel_t *pChannel,
    uint8_t                      *pOut
)
{
    memcpy(pOut, vmxDeckSecureMagic, VMXDECK_SECURE_MAGIC_SIZE);
    memcpy(
        &pOut[VMXDECK_SECURE_MAGIC_SIZE], pChannel->ephemeralPublic,
        VMXDECK_SECURE_KEY_SIZE
    );
    memcpy(
        &pOut[VMXDECK_SECURE_MAGIC_SIZE + VMXDECK_SECURE_KEY_SIZE],
        pChannel->hostPublic, VMXDECK_SECURE_KEY_SIZE
    );
}

/**
 * @brief Both Diffie-Hellman results (ephemeral with ephemeral, and the
 *        client's ephemeral with the host's static key), keyed by the
 *        transcript, become one key per direction.
 */
static bool
s_deriveKeys
(
    vmxDeckSecureChannel_t *pChannel,
    const uint8_t          *pPeerEphemeral,
    const uint8_t          *pClientHello,
    const uint8_t          *pHostHello
)
{
    static const uint8_t zero[VMXDECK_SECURE_KEY_SIZE] = {0};
    const bool bHost = (pChannel->role == (uint8_t)VMXDECK_SECURE_ROLE_HOST);

    uint8_t shared[2U * VMXDECK_SECURE_KEY_SIZE];
    crypto_x25519(shared, pChannel->ephemeralSecret, pPeerEphemeral);
    if (bHost)
    {
        crypto_x25519(
            &shared[VMXDECK_SECURE_KEY_SIZE], pChannel->hostSecret,
            pPeerEphemeral
        );
    }
    else
    {
        crypto_x25519(
            &shared[VMXDECK_SECURE_KEY_SIZE], pChannel->ephemeralSecret,
            pChannel->hostPublic
        );
    }
    // A key of small order gives an all-zero result: refuse it.
    const bool bWeak =
        (crypto_verify32(shared, zero) == 0) ||
        (crypto_verify32(&shared[VMXDECK_SECURE_KEY_SIZE], zero) == 0);

    uint8_t            transcript[VMXDECK_SECURE_TRANSCRIPT_SIZE];
    crypto_blake2b_ctx ctx;
    crypto_blake2b_init(&ctx, sizeof(transcript));
    crypto_blake2b_update(
        &ctx, (const uint8_t *)protocolName, sizeof(protocolName) - 1U
    );
    crypto_blake2b_update(&ctx, pClientHello, VMXDECK_SECURE_CLIENT_HELLO_SIZE);
    crypto_blake2b_update(&ctx, pHostHello, VMXDECK_SECURE_HOST_HELLO_SIZE);
    crypto_blake2b_final(&ctx, transcript);

    uint8_t keys[2U * VMXDECK_SECURE_KEY_SIZE];
    // The transcript is the key, the shared secrets the message.
    // NOLINTNEXTLINE(readability-suspicious-call-argument)
    crypto_blake2b_keyed(
        keys, sizeof(keys), transcript, sizeof(transcript), shared,
        sizeof(shared)
    );
    const uint8_t *pClientToHost = keys;
    const uint8_t *pHostToClient = &keys[VMXDECK_SECURE_KEY_SIZE];
    memcpy(
        pChannel->txKey, bHost ? pHostToClient : pClientToHost,
        VMXDECK_SECURE_KEY_SIZE
    );
    memcpy(
        pChannel->rxKey, bHost ? pClientToHost : pHostToClient,
        VMXDECK_SECURE_KEY_SIZE
    );
    crypto_wipe(shared, sizeof(shared));
    crypto_wipe(keys, sizeof(keys));
    crypto_wipe(pChannel->ephemeralSecret, VMXDECK_SECURE_KEY_SIZE);
    if (bWeak)
    {
        return false;
    }
    pChannel->state = (uint8_t)VMXDECK_SECURE_ESTABLISHED;
    return true;
}

/** @brief A record's nonce: its counter, little-endian, then zeros. */
static void
s_nonce
(
    uint64_t counter,
    uint8_t *pNonce
)
{
    memset(pNonce, 0, VMXDECK_SECURE_NONCE_SIZE);
    for (size_t i = 0U; i < 8U; i++)
    {
        pNonce[i] = (uint8_t)((counter >> (8U * i)) & 0xFFU);
    }
}

/** @brief Fails the channel for good, erasing its keys. */
static vmxDeckSecureState_t
s_fail
(
    vmxDeckSecureChannel_t *pChannel
)
{
    crypto_wipe(pChannel->txKey, VMXDECK_SECURE_KEY_SIZE);
    crypto_wipe(pChannel->rxKey, VMXDECK_SECURE_KEY_SIZE);
    pChannel->state = (uint8_t)VMXDECK_SECURE_FAILED;
    pChannel->inLen = 0U;
    return VMXDECK_SECURE_FAILED;
}
