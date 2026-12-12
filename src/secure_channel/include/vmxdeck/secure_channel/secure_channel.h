/**
 * @file secure_channel.h
 * @brief The encrypted channel between the host and its network clients.
 *
 * @defgroup vmxdeck_secure_channel Secure Channel (C11)
 * @brief An encrypted, authenticated byte stream under the wire protocol,
 *        for TCP clients and the web mixer.
 *
 * The client opens with a hello (`vmxDeckSecureMagic` and an ephemeral
 * X25519 key); the host answers with its own ephemeral key and its
 * long-term (static) key. Each side then derives one key per direction from
 * both Diffie-Hellman results and the transcript (keyed BLAKE2b), so only
 * the holder of the host's static secret can read what the client sends,
 * and a past session stays secret even if that key leaks later. Everything
 * after the hellos travels in records:
 *
 * | Bytes | Field |
 * | :-- | :-- |
 * | 2 | plaintext length, little-endian (at most `VMXDECK_SECURE_MAX_PLAIN`) |
 * | 16 | Poly1305 tag (over the length too) |
 * | n | XChaCha20 ciphertext |
 *
 * Nonces count up from zero in each direction, so a record that is
 * altered, replayed, dropped or reordered fails, and the channel with it.
 * The wire protocol's frames run unchanged inside the records.
 *
 * Nothing here allocates or reads a clock or random generator: callers pass
 * 32 random bytes in. Primitives are from Monocypher.
 * @{
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Macros & Constants ================================================== */

/** @brief An X25519 key, secret or public. */
#define VMXDECK_SECURE_KEY_SIZE (32U)
/** @brief `vmxDeckSecureMagic`'s length. */
#define VMXDECK_SECURE_MAGIC_SIZE (8U)
/** @brief The client's hello: the magic and its ephemeral public key. */
#define VMXDECK_SECURE_CLIENT_HELLO_SIZE                                       \
    (VMXDECK_SECURE_MAGIC_SIZE + VMXDECK_SECURE_KEY_SIZE)
/** @brief The host's hello: the magic, its ephemeral and static keys. */
#define VMXDECK_SECURE_HOST_HELLO_SIZE                                         \
    (VMXDECK_SECURE_MAGIC_SIZE + (2U * VMXDECK_SECURE_KEY_SIZE))
/** @brief Most plaintext bytes in one record. */
#define VMXDECK_SECURE_MAX_PLAIN (1024U)
/** @brief A record's bytes beyond its plaintext: length and tag. */
#define VMXDECK_SECURE_RECORD_OVERHEAD (2U + 16U)
/** @brief The largest record. */
#define VMXDECK_SECURE_MAX_RECORD                                              \
    (VMXDECK_SECURE_MAX_PLAIN + VMXDECK_SECURE_RECORD_OVERHEAD)
/** @brief A key fingerprint's length in bytes. */
#define VMXDECK_SECURE_FINGERPRINT_SIZE (16U)

/**
 * @brief The first bytes a secure client sends: two zero bytes (never the
 *        start of a plain wire frame) and `"VXSC01"`.
 */
extern const uint8_t vmxDeckSecureMagic[VMXDECK_SECURE_MAGIC_SIZE];

/* ==== Types =============================================================== */

/** @brief Which end of the channel. */
typedef enum vmxDeckSecureRole
{
    VMXDECK_SECURE_ROLE_CLIENT = 0U, /**< Sends the first hello. */
    VMXDECK_SECURE_ROLE_HOST   = 1U, /**< Answers with its static key. */
} vmxDeckSecureRole_t;

/** @brief The channel's state. */
typedef enum vmxDeckSecureState
{
    VMXDECK_SECURE_HANDSHAKING = 0U, /**< Waiting for the peer's hello. */
    VMXDECK_SECURE_ESTABLISHED = 1U, /**< Records flow both ways. */
    VMXDECK_SECURE_FAILED      = 2U, /**< A bad hello or record: close. */
} vmxDeckSecureState_t;

/** @brief Receives bytes from `vmxDeckSecureFeed()` (valid during the call). */
typedef void (*vmxDeckSecureSink_t)(
    const uint8_t *pData,
    size_t         len,
    void          *pUserData
);

/** @brief One end of a channel. Treat the fields as private. */
typedef struct vmxDeckSecureChannel
{
    uint8_t  role;  /**< `vmxDeckSecureRole_t`. */
    uint8_t  state; /**< `vmxDeckSecureState_t`. */
    uint8_t  ephemeralSecret[VMXDECK_SECURE_KEY_SIZE];
    uint8_t  ephemeralPublic[VMXDECK_SECURE_KEY_SIZE];
    uint8_t  hostSecret[VMXDECK_SECURE_KEY_SIZE]; /**< Host only. */
    uint8_t  hostPublic[VMXDECK_SECURE_KEY_SIZE]; /**< The host's static key. */
    uint8_t  txKey[VMXDECK_SECURE_KEY_SIZE];
    uint8_t  rxKey[VMXDECK_SECURE_KEY_SIZE];
    uint64_t txCounter;
    uint64_t rxCounter;
    uint8_t  in[VMXDECK_SECURE_MAX_RECORD]; /**< A hello or record so far. */
    size_t   inLen;
} vmxDeckSecureChannel_t;

/* ==== Public Function Declarations ======================================== */

/**
 * @brief Starts a client end; @p pRandom (32 random bytes) becomes its
 *        ephemeral secret. Send `vmxDeckSecureClientHello()` next.
 */
void vmxDeckSecureInitClient(
    vmxDeckSecureChannel_t *pChannel,
    const uint8_t          *pRandom
);

/**
 * @brief Starts a host end with its static secret @p pHostSecret and
 *        32 random bytes @p pRandom for its ephemeral key.
 */
void vmxDeckSecureInitHost(
    vmxDeckSecureChannel_t *pChannel,
    const uint8_t          *pHostSecret,
    const uint8_t          *pRandom
);

/** @brief Writes the client's hello (`VMXDECK_SECURE_CLIENT_HELLO_SIZE`
 *         bytes) to @p pOut. */
void
vmxDeckSecureClientHello(const vmxDeckSecureChannel_t *pChannel, uint8_t *pOut);

/**
 * @brief Consumes bytes from the peer, in any chunks.
 *
 * The host answers a client's hello through @p onWire. Each record's
 * plaintext goes to @p onPlain.
 * @return The state afterwards; `VMXDECK_SECURE_FAILED` (for good) on a
 *         bad hello, a weak key or a record that fails to open.
 */
vmxDeckSecureState_t vmxDeckSecureFeed(
    vmxDeckSecureChannel_t *pChannel,
    const uint8_t          *pData,
    size_t                  len,
    vmxDeckSecureSink_t     onPlain,
    vmxDeckSecureSink_t     onWire,
    void                   *pUserData
);

/**
 * @brief Seals @p len (at most `VMXDECK_SECURE_MAX_PLAIN`) bytes into one
 *        record at @p pOut.
 * @return The record's size, or 0 if the channel is not established, @p len
 *         is too long or @p outCap too small.
 */
size_t vmxDeckSecureSeal(
    vmxDeckSecureChannel_t *pChannel,
    const uint8_t          *pPlain,
    size_t                  len,
    uint8_t                *pOut,
    size_t                  outCap
);

/** @brief The channel's state. */
vmxDeckSecureState_t
vmxDeckSecureGetState(const vmxDeckSecureChannel_t *pChannel);

/** @brief The host's static public key (known to a client once its hello
 *         arrives). */
const uint8_t *vmxDeckSecureHostKey(const vmxDeckSecureChannel_t *pChannel);

/** @brief Erases the channel's keys. */
void vmxDeckSecureWipe(vmxDeckSecureChannel_t *pChannel);

/** @brief The X25519 public key of secret @p pSecret. */
void vmxDeckSecurePublicKey(const uint8_t *pSecret, uint8_t *pPublic);

/**
 * @brief A public key's fingerprint, for people to compare: the first
 *        `VMXDECK_SECURE_FINGERPRINT_SIZE` bytes of its BLAKE2b hash.
 */
void vmxDeckSecureFingerprint(const uint8_t *pPublic, uint8_t *pOut);

#ifdef __cplusplus
}
#endif

/** @} */
