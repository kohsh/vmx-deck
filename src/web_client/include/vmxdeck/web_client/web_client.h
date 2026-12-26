/**
 * @file web_client.h
 * @brief A VMX Deck wire client for the browser: `vmxdeck::client_core` behind a
 *        small C API that JavaScript drives across the WebAssembly boundary.
 *
 * @defgroup vmxdeck_web_client Web Client Glue (C11)
 * @brief `vmxDeckWebClient_t`: the browser mixer's protocol engine. JavaScript
 *        does only the WebSocket I/O and the page; this runs the real
 *        `client_proto` handshake, snapshot, heartbeat and volume
 *        coalescing, and keeps the mixer model in `client_state`.
 *
 * The page's loop:
 * - copy each received WebSocket message into `vmxDeckWebClientRxBuffer()`
 *   (in chunks of at most `vmxDeckWebClientRxCapacity()`) and call
 *   `vmxDeckWebClientFeed()`;
 * - call `vmxDeckWebClientTick()` every frame;
 * - after any call, send `vmxDeckWebClientTxData()` / `vmxDeckWebClientTxSize()`
 *   if non-empty, then `vmxDeckWebClientTxClear()`;
 * - redraw when `vmxDeckWebClientRevision()` changes.
 *
 * Every time is a millisecond clock (`performance.now()`); volumes and
 * peaks are 0.0 to 1.0. Indices run over the current devices or sessions;
 * handles name them on the wire.
 * @{
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Types =============================================================== */

/** @brief One browser client (opaque). */
typedef struct vmxDeckWebClient vmxDeckWebClient_t;

/* ==== Public Function Declarations ======================================== */

/** @brief Allocates and initialises a client; NULL if out of memory. */
vmxDeckWebClient_t *vmxDeckWebClientCreate(void);
/** @brief Frees a client from `vmxDeckWebClientCreate()`. */
void vmxDeckWebClientDestroy(vmxDeckWebClient_t *pClient);

/** @brief The socket opened: say CLIENT_HELLO now. */
void vmxDeckWebClientLinkUp(vmxDeckWebClient_t *pClient, uint32_t nowMs);
/** @brief The socket closed: forget the mixer and wait for the next link. */
void vmxDeckWebClientLinkDown(vmxDeckWebClient_t *pClient, uint32_t nowMs);

/** @brief The secure channel, as `vmxDeckWebClientSecureState()` reports it. */
typedef enum vmxDeckWebSecureState
{
    VMXDECK_WEB_SECURE_OFF         = 0U, /**< Plain (no `SecureStart()`). */
    VMXDECK_WEB_SECURE_HANDSHAKING = 1U, /**< Frames wait for the host. */
    VMXDECK_WEB_SECURE_ESTABLISHED = 2U, /**< Encrypted. */
    VMXDECK_WEB_SECURE_FAILED      = 3U, /**< A bad record: close. */
    /** The host's key is not the pinned one: close, send nothing. */
    VMXDECK_WEB_SECURE_WRONG_HOST = 4U,
} vmxDeckWebSecureState_t;

/** @brief Where JavaScript writes 32 random bytes before `SecureStart()`. */
uint8_t *vmxDeckWebClientRandomBuffer(vmxDeckWebClient_t *pClient);
/**
 * @brief The host key's `EMBR_LINK_CHANNEL_FINGERPRINT_SIZE`-byte fingerprint:
 *        JavaScript writes the expected one here before a pinned
 *        `SecureStart()`; once established it holds the host's.
 */
uint8_t *vmxDeckWebClientHostKeyBuffer(vmxDeckWebClient_t *pClient);
/**
 * @brief Opens the secure channel on a new socket, before `LinkUp()`,
 *        `Authenticate()` or `Pair()`: queues the client's hello, and holds
 *        later frames until the host answers. With @p bPinned, a host whose
 *        key does not match the host key buffer gets nothing.
 */
void vmxDeckWebClientSecureStart(vmxDeckWebClient_t *pClient, bool bPinned);
/** @brief `vmxDeckWebSecureState_t`. */
uint32_t vmxDeckWebClientSecureState(const vmxDeckWebClient_t *pClient);

/**
 * @brief The `VMXDECK_TOKEN_SIZE`-byte token buffer: JavaScript writes the
 *        saved token here before `Authenticate()`, and reads a new one here
 *        after `TakeIssuedToken()`.
 */
uint8_t *vmxDeckWebClientCredentialBuffer(vmxDeckWebClient_t *pClient);
/** @brief Presents the token in the credential buffer (`VMXDECK_MSG_AUTH`);
 *         the handshake follows once the host accepts it. */
bool vmxDeckWebClientAuthenticate(vmxDeckWebClient_t *pClient, uint32_t nowMs);
/** @brief Where JavaScript writes this client's UTF-8 name for `Pair()`. */
char *vmxDeckWebClientNameBuffer(vmxDeckWebClient_t *pClient);
/** @brief Most name bytes `Pair()` sends. */
uint32_t vmxDeckWebClientNameCapacity(void);
/** @brief Pairs with the host's @p code, sending the first @p nameLen bytes
 *         of the name buffer (`VMXDECK_MSG_PAIR`). */
bool vmxDeckWebClientPair(
    vmxDeckWebClient_t *pClient,
    uint32_t            code,
    uint32_t            nameLen,
    uint32_t            nowMs
);
/**
 * @brief Asks the host to list this client for approval, named by the name
 *        buffer's first @p nameLen bytes (`VMXDECK_MSG_PAIR_REQUEST`). An
 *        approval arrives like a pairing: `TakeIssuedToken()` then gives
 *        the token.
 */
bool
vmxDeckWebClientRequestPairing(vmxDeckWebClient_t *pClient, uint32_t nameLen);
/** @brief `vmxDeckClientAuthState_t`: 0 none, 1 pending, 2 accepted,
 *         3 pairing required. */
uint32_t vmxDeckWebClientAuthState(const vmxDeckWebClient_t *pClient);
/**
 * @brief If a pairing just issued a token, copies it to the credential
 *        buffer (for JavaScript to save) and returns true, once.
 */
bool vmxDeckWebClientTakeIssuedToken(vmxDeckWebClient_t *pClient);

/** @brief Where JavaScript copies received bytes before `Feed()`. */
uint8_t *vmxDeckWebClientRxBuffer(vmxDeckWebClient_t *pClient);
/** @brief Size of the receive buffer, in bytes. */
uint32_t vmxDeckWebClientRxCapacity(void);
/**
 * @brief Decodes @p len bytes from the receive buffer.
 * @return True if the mixer model changed.
 */
bool
vmxDeckWebClientFeed(vmxDeckWebClient_t *pClient, uint32_t len, uint32_t nowMs);
/**
 * @brief Runs timers: hello retries, pings, link timeout, coalesced
 *        volume, peak-hold decay.
 * @return True if the mixer model changed.
 */
bool vmxDeckWebClientTick(vmxDeckWebClient_t *pClient, uint32_t nowMs);

/** @brief Bytes waiting to be sent (whole frames). */
const uint8_t *vmxDeckWebClientTxData(const vmxDeckWebClient_t *pClient);
/** @brief How many bytes `vmxDeckWebClientTxData()` holds. */
uint32_t vmxDeckWebClientTxSize(const vmxDeckWebClient_t *pClient);
/** @brief Marks the pending bytes as sent. */
void vmxDeckWebClientTxClear(vmxDeckWebClient_t *pClient);

/** @brief Bumped on every change to the mixer model. */
uint32_t vmxDeckWebClientRevision(const vmxDeckWebClient_t *pClient);
/** @brief `vmxDeckClientLinkState_t`: 0 disconnected ... 3 ready. */
uint32_t vmxDeckWebClientLinkState(const vmxDeckWebClient_t *pClient);
/** @brief The server's session epoch from the last handshake. */
uint32_t vmxDeckWebClientEpoch(const vmxDeckWebClient_t *pClient);

/** @brief Number of devices. */
uint32_t vmxDeckWebClientDeviceCount(const vmxDeckWebClient_t *pClient);
/** @brief Device @p index's wire handle (0 if out of range). */
uint32_t
vmxDeckWebClientDeviceHandle(const vmxDeckWebClient_t *pClient, uint32_t index);
/** @brief Device @p index's NUL-terminated name ("" if out of range). */
const char *
vmxDeckWebClientDeviceName(const vmxDeckWebClient_t *pClient, uint32_t index);
/** @brief Device @p index's volume; 1.0 is 100 %, and Linux hosts can have more. */
float
vmxDeckWebClientDeviceVolume(const vmxDeckWebClient_t *pClient, uint32_t index);
/** @brief Device @p index's current peak, 0.0 to 1.0. */
float
vmxDeckWebClientDevicePeak(const vmxDeckWebClient_t *pClient, uint32_t index);
/** @brief True if device @p index is muted. */
bool
vmxDeckWebClientDeviceMuted(const vmxDeckWebClient_t *pClient, uint32_t index);
/** @brief True if device @p index is the default output. */
bool vmxDeckWebClientDeviceIsDefault(
    const vmxDeckWebClient_t *pClient,
    uint32_t                  index
);

/** @brief Number of sessions. */
uint32_t vmxDeckWebClientSessionCount(const vmxDeckWebClient_t *pClient);
/** @brief Session @p index's wire handle (0 if out of range). */
uint32_t vmxDeckWebClientSessionHandle(
    const vmxDeckWebClient_t *pClient,
    uint32_t                  index
);
/** @brief The handle of the device session @p index plays on. */
uint32_t vmxDeckWebClientSessionDevice(
    const vmxDeckWebClient_t *pClient,
    uint32_t                  index
);
/** @brief Session @p index's NUL-terminated name ("" if out of range). */
const char *
vmxDeckWebClientSessionName(const vmxDeckWebClient_t *pClient, uint32_t index);
/** @brief Session @p index's volume; 1.0 is 100 %, and Linux hosts can have more. */
float vmxDeckWebClientSessionVolume(
    const vmxDeckWebClient_t *pClient,
    uint32_t                  index
);
/** @brief Session @p index's current peak, 0.0 to 1.0. */
float
vmxDeckWebClientSessionPeak(const vmxDeckWebClient_t *pClient, uint32_t index);
/** @brief True if session @p index is muted. */
bool
vmxDeckWebClientSessionMuted(const vmxDeckWebClient_t *pClient, uint32_t index);
/** @brief True if the host lets clients change session @p index. */
bool vmxDeckWebClientSessionControllable(
    const vmxDeckWebClient_t *pClient,
    uint32_t                  index
);
/** @brief True for the OS system sounds session. */
bool vmxDeckWebClientSessionIsSystemSounds(
    const vmxDeckWebClient_t *pClient,
    uint32_t                  index
);

/**
 * @brief Sets a device's (@p bIsDevice) or session's volume, 0.0 to 1.0.
 *        Updates the model at once; rapid changes are coalesced on the wire.
 */
void vmxDeckWebClientSetVolume(
    vmxDeckWebClient_t *pClient,
    bool                bIsDevice,
    uint32_t            handle,
    float               volume,
    uint32_t            nowMs
);
/** @brief Mutes or unmutes a device or session. @return True if sent. */
bool vmxDeckWebClientSetMute(
    vmxDeckWebClient_t *pClient,
    bool                bIsDevice,
    uint32_t            handle,
    bool                bMuted
);
/** @brief Asks for peaks every @p periodMs (0 stops). @return True if sent. */
bool
vmxDeckWebClientSetPeakPeriod(vmxDeckWebClient_t *pClient, uint32_t periodMs);

#ifdef __cplusplus
}
#endif

/** @} */
