/**
 * @file web_client.c
 * @ingroup vmxdeck_web_client
 * @brief A VMX Deck wire client for the browser, over `vmxdeck::client_core`.
 */

/* ==== Application Includes ================================================ */
#include <vmxdeck/secure_identity/secure_identity.h>
#include <vmxdeck/web_client/web_client.h>

/* ==== Library Includes ==================================================== */
#include <embr/link/channel/channel.h>
#include <vmxdeck/client_core/client_proto.h>
#include <vmxdeck/client_core/client_state.h>
#include <vmxdeck/wire_protocol/vmx_serial_if.h>

/* ==== Standard Library Includes =========================================== */
#include <stdlib.h>
#include <string.h>

/* ==== Macros ============================================================== */

/** @brief Receive chunk size: one WebSocket message is usually smaller. */
#define VMXDECK_WEB_RX_CAPACITY (4096U)
/** @brief Outgoing bytes held between JavaScript drains. */
#define VMXDECK_WEB_TX_CAPACITY (8192U)
/** @brief Frames held while the secure channel's handshake runs. */
#define VMXDECK_WEB_PENDING_CAPACITY (2048U)
/** @brief Peak-hold decay runs at most this far behind, per tick. */
#define VMXDECK_WEB_MAX_PEAK_DT_MS (250U)

/* ==== Types =============================================================== */

struct vmxDeckWebClient
{
    vmxDeckClientState_t state;
    vmxDeckClientProto_t proto;
    uint8_t              rx[VMXDECK_WEB_RX_CAPACITY];
    uint8_t              tx[VMXDECK_WEB_TX_CAPACITY];
    uint32_t             txSize;
    uint32_t             lastTickMs;
    bool                 bTicked;
    uint8_t              credential[VMXDECK_TOKEN_SIZE];
    char                 name[VMXDECK_MAX_NAME_LEN + 1U];
    embrLinkChannel_t    secure;
    uint8_t              secureState; /**< `vmxDeckWebSecureState_t`. */
    bool                 bPinned;     /**< `hostKey` holds the expected
                                             fingerprint. */
    bool                 bFeedChanged;
    uint8_t              random[EMBR_LINK_CHANNEL_KEY_SIZE];
    uint8_t              hostKey[EMBR_LINK_CHANNEL_FINGERPRINT_SIZE];
    uint8_t              pending[VMXDECK_WEB_PENDING_CAPACITY];
    uint32_t             pendingSize;
};

/* ==== Forward Declarations ================================================ */

static bool s_queueTx(const uint8_t *pFrame, size_t frameLen, void *pUserData);
static bool
s_appendTx(vmxDeckWebClient_t *pClient, const uint8_t *pData, size_t len);
static bool
s_sealTx(vmxDeckWebClient_t *pClient, const uint8_t *pFrame, size_t frameLen);
static void  s_onPlain(const uint8_t *pData, size_t len, void *pUserData);
static void  s_onEstablished(vmxDeckWebClient_t *pClient);
static float s_unit(vmxDeckUq115_t value);
static const vmxDeckClientDevice_t *
s_deviceAt(const vmxDeckWebClient_t *pClient, uint32_t index);
static const vmxDeckClientSession_t *s_sessionAt(
    const vmxDeckWebClient_t *pClient,
    uint32_t                  index
); /* ==== Public Function Implementations ===================================== */
vmxDeckWebClient_t *
vmxDeckWebClientCreate
(
    void
)
{
    vmxDeckWebClient_t *pClient =
        (vmxDeckWebClient_t *)calloc(1U, sizeof(*pClient));
    if (pClient != NULL)
    {
        vmxDeckClientStateInit(&pClient->state);
        vmxDeckClientProtoInit(
            &pClient->proto, &pClient->state, s_queueTx, pClient
        );
    }
    return pClient;
}

void
vmxDeckWebClientDestroy
(
    vmxDeckWebClient_t *pClient
)
{
    free(pClient);
}

void
vmxDeckWebClientLinkUp
(
    vmxDeckWebClient_t *pClient,
    uint32_t            nowMs
)
{
    (void)vmxDeckClientProtoRequestHelloNow(&pClient->proto, nowMs);
}

void
vmxDeckWebClientLinkDown
(
    vmxDeckWebClient_t *pClient,
    uint32_t            nowMs
)
{
    (void)vmxDeckClientProtoNotifyLinkDown(&pClient->proto, nowMs);
    pClient->txSize = 0U; // Nothing queued for the old link is worth sending.
    pClient->pendingSize = 0U;
    embrLinkChannelWipe(&pClient->secure);
    pClient->secureState = (uint8_t)VMXDECK_WEB_SECURE_OFF;
}

uint8_t *
vmxDeckWebClientRandomBuffer
(
    vmxDeckWebClient_t *pClient
)
{
    return pClient->random;
}

uint8_t *
vmxDeckWebClientHostKeyBuffer
(
    vmxDeckWebClient_t *pClient
)
{
    return pClient->hostKey;
}

void
vmxDeckWebClientSecureStart
(
    vmxDeckWebClient_t *pClient,
    bool                bPinned
)
{
    embrLinkChannelInitClient(
        &pClient->secure, &vmxDeckSecureIdentity, pClient->random
    );
    memset(pClient->random, 0, sizeof(pClient->random));
    pClient->bPinned     = bPinned;
    pClient->pendingSize = 0U;
    pClient->secureState = (uint8_t)VMXDECK_WEB_SECURE_HANDSHAKING;
    uint8_t hello[EMBR_LINK_CHANNEL_CLIENT_HELLO_SIZE];
    embrLinkChannelClientHello(&pClient->secure, hello);
    (void)s_appendTx(pClient, hello, sizeof(hello));
}

uint32_t
vmxDeckWebClientSecureState
(
    const vmxDeckWebClient_t *pClient
)
{
    return pClient->secureState;
}

uint8_t *
vmxDeckWebClientCredentialBuffer
(
    vmxDeckWebClient_t *pClient
)
{
    return pClient->credential;
}

bool
vmxDeckWebClientAuthenticate
(
    vmxDeckWebClient_t *pClient,
    uint32_t            nowMs
)
{
    return vmxDeckClientProtoSendAuth(
        &pClient->proto, pClient->credential, nowMs
    );
}

char *
vmxDeckWebClientNameBuffer
(
    vmxDeckWebClient_t *pClient
)
{
    return pClient->name;
}

uint32_t
vmxDeckWebClientNameCapacity
(
    void
)
{
    return (uint32_t)VMXDECK_MAX_NAME_LEN;
}

bool
vmxDeckWebClientPair
(
    vmxDeckWebClient_t *pClient,
    uint32_t            code,
    uint32_t            nameLen,
    uint32_t            nowMs
)
{
    const size_t len = (nameLen > (uint32_t)VMXDECK_MAX_NAME_LEN)
                           ? VMXDECK_MAX_NAME_LEN
                           : (size_t)nameLen;
    return vmxDeckClientProtoSendPair(
        &pClient->proto, code, pClient->name, len, nowMs
    );
}

bool
vmxDeckWebClientRequestPairing
(
    vmxDeckWebClient_t *pClient,
    uint32_t            nameLen
)
{
    const size_t len = (nameLen > (uint32_t)VMXDECK_MAX_NAME_LEN)
                           ? VMXDECK_MAX_NAME_LEN
                           : (size_t)nameLen;
    return vmxDeckClientProtoSendPairRequest(
        &pClient->proto, pClient->name, len
    );
}

uint32_t
vmxDeckWebClientAuthState
(
    const vmxDeckWebClient_t *pClient
)
{
    return (uint32_t)pClient->proto.authState;
}

bool
vmxDeckWebClientTakeIssuedToken
(
    vmxDeckWebClient_t *pClient
)
{
    if (!pClient->proto.bTokenIssued)
    {
        return false;
    }
    pClient->proto.bTokenIssued = false;
    memcpy(pClient->credential, pClient->proto.issuedToken, VMXDECK_TOKEN_SIZE);
    return true;
}

uint8_t *
vmxDeckWebClientRxBuffer
(
    vmxDeckWebClient_t *pClient
)
{
    return pClient->rx;
}

uint32_t
vmxDeckWebClientRxCapacity
(
    void
)
{
    return VMXDECK_WEB_RX_CAPACITY;
}

bool
vmxDeckWebClientFeed
(
    vmxDeckWebClient_t *pClient,
    uint32_t            len,
    uint32_t            nowMs
)
{
    if (len > VMXDECK_WEB_RX_CAPACITY)
    {
        len = VMXDECK_WEB_RX_CAPACITY;
    }
    if (pClient->secureState == (uint8_t)VMXDECK_WEB_SECURE_OFF)
    {
        return vmxDeckClientProtoFeedBytes(
            &pClient->proto, pClient->rx, len, nowMs
        );
    }
    if (pClient->secureState != (uint8_t)VMXDECK_WEB_SECURE_HANDSHAKING &&
        pClient->secureState != (uint8_t)VMXDECK_WEB_SECURE_ESTABLISHED)
    {
        return false; // Failed: JavaScript closes the socket.
    }
    pClient->bFeedChanged              = false;
    pClient->lastTickMs                = nowMs;
    const embrLinkChannelState_t state = embrLinkChannelFeed(
        &pClient->secure, pClient->rx, len, s_onPlain, NULL, pClient
    );
    if (state == EMBR_LINK_CHANNEL_FAILED)
    {
        pClient->secureState = (uint8_t)VMXDECK_WEB_SECURE_FAILED;
    }
    else if ((state == EMBR_LINK_CHANNEL_ESTABLISHED) &&
             (pClient->secureState == (uint8_t)VMXDECK_WEB_SECURE_HANDSHAKING))
    {
        s_onEstablished(pClient);
    }
    return pClient->bFeedChanged;
}

bool
vmxDeckWebClientTick
(
    vmxDeckWebClient_t *pClient,
    uint32_t            nowMs
)
{
    bool bChanged = vmxDeckClientProtoTick(&pClient->proto, nowMs);
    if (pClient->bTicked)
    {
        uint32_t dtMs = nowMs - pClient->lastTickMs;
        if (dtMs > VMXDECK_WEB_MAX_PEAK_DT_MS)
        {
            dtMs = VMXDECK_WEB_MAX_PEAK_DT_MS;
        }
        bChanged =
            vmxDeckClientStateTickPeaks(&pClient->state, dtMs) || bChanged;
    }
    pClient->lastTickMs = nowMs;
    pClient->bTicked    = true;
    return bChanged;
}

const uint8_t *
vmxDeckWebClientTxData
(
    const vmxDeckWebClient_t *pClient
)
{
    return pClient->tx;
}

uint32_t
vmxDeckWebClientTxSize
(
    const vmxDeckWebClient_t *pClient
)
{
    return pClient->txSize;
}

void
vmxDeckWebClientTxClear
(
    vmxDeckWebClient_t *pClient
)
{
    pClient->txSize = 0U;
}

uint32_t
vmxDeckWebClientRevision
(
    const vmxDeckWebClient_t *pClient
)
{
    return pClient->state.revision;
}

uint32_t
vmxDeckWebClientLinkState
(
    const vmxDeckWebClient_t *pClient
)
{
    return (uint32_t)pClient->proto.linkState;
}

uint32_t
vmxDeckWebClientEpoch
(
    const vmxDeckWebClient_t *pClient
)
{
    return pClient->proto.diag.sessionEpoch;
}

uint32_t
vmxDeckWebClientDeviceCount
(
    const vmxDeckWebClient_t *pClient
)
{
    return pClient->state.deviceCount;
}

uint32_t
vmxDeckWebClientDeviceHandle
(
    const vmxDeckWebClient_t *pClient,
    uint32_t                  index
)
{
    const vmxDeckClientDevice_t *pDev = s_deviceAt(pClient, index);
    return (pDev != NULL) ? pDev->handle : 0U;
}

const char *
vmxDeckWebClientDeviceName
(
    const vmxDeckWebClient_t *pClient,
    uint32_t                  index
)
{
    const vmxDeckClientDevice_t *pDev = s_deviceAt(pClient, index);
    return (pDev != NULL) ? pDev->name : "";
}

float
vmxDeckWebClientDeviceVolume
(
    const vmxDeckWebClient_t *pClient,
    uint32_t                  index
)
{
    const vmxDeckClientDevice_t *pDev = s_deviceAt(pClient, index);
    return (pDev != NULL) ? s_unit(pDev->volume) : 0.0F;
}

float
vmxDeckWebClientDevicePeak
(
    const vmxDeckWebClient_t *pClient,
    uint32_t                  index
)
{
    const vmxDeckClientDevice_t *pDev = s_deviceAt(pClient, index);
    return (pDev != NULL) ? s_unit(pDev->peakHold) : 0.0F;
}

bool
vmxDeckWebClientDeviceMuted
(
    const vmxDeckWebClient_t *pClient,
    uint32_t                  index
)
{
    const vmxDeckClientDevice_t *pDev = s_deviceAt(pClient, index);
    return (pDev != NULL) && (pDev->bIsMuted != 0U);
}

bool
vmxDeckWebClientDeviceIsDefault
(
    const vmxDeckWebClient_t *pClient,
    uint32_t                  index
)
{
    const vmxDeckClientDevice_t *pDev = s_deviceAt(pClient, index);
    return (pDev != NULL) && (pDev->bIsDefault != 0U);
}

uint32_t
vmxDeckWebClientSessionCount
(
    const vmxDeckWebClient_t *pClient
)
{
    return pClient->state.sessionCount;
}

uint32_t
vmxDeckWebClientSessionHandle
(
    const vmxDeckWebClient_t *pClient,
    uint32_t                  index
)
{
    const vmxDeckClientSession_t *pSess = s_sessionAt(pClient, index);
    return (pSess != NULL) ? pSess->handle : 0U;
}

uint32_t
vmxDeckWebClientSessionDevice
(
    const vmxDeckWebClient_t *pClient,
    uint32_t                  index
)
{
    const vmxDeckClientSession_t *pSess = s_sessionAt(pClient, index);
    return (pSess != NULL) ? pSess->deviceHandle : 0U;
}

const char *
vmxDeckWebClientSessionName
(
    const vmxDeckWebClient_t *pClient,
    uint32_t                  index
)
{
    const vmxDeckClientSession_t *pSess = s_sessionAt(pClient, index);
    return (pSess != NULL) ? pSess->name : "";
}

float
vmxDeckWebClientSessionVolume
(
    const vmxDeckWebClient_t *pClient,
    uint32_t                  index
)
{
    const vmxDeckClientSession_t *pSess = s_sessionAt(pClient, index);
    return (pSess != NULL) ? s_unit(pSess->volume) : 0.0F;
}

float
vmxDeckWebClientSessionPeak
(
    const vmxDeckWebClient_t *pClient,
    uint32_t                  index
)
{
    const vmxDeckClientSession_t *pSess = s_sessionAt(pClient, index);
    return (pSess != NULL) ? s_unit(pSess->peakHold) : 0.0F;
}

bool
vmxDeckWebClientSessionMuted
(
    const vmxDeckWebClient_t *pClient,
    uint32_t                  index
)
{
    const vmxDeckClientSession_t *pSess = s_sessionAt(pClient, index);
    return (pSess != NULL) && (pSess->bIsMuted != 0U);
}

bool
vmxDeckWebClientSessionControllable
(
    const vmxDeckWebClient_t *pClient,
    uint32_t                  index
)
{
    const vmxDeckClientSession_t *pSess = s_sessionAt(pClient, index);
    return (pSess != NULL) &&
           (pSess->controlCapability == VMXDECK_CONTROL_FULL);
}

bool
vmxDeckWebClientSessionIsSystemSounds
(
    const vmxDeckWebClient_t *pClient,
    uint32_t                  index
)
{
    const vmxDeckClientSession_t *pSess = s_sessionAt(pClient, index);
    return (pSess != NULL) && (pSess->bIsSystemSounds != 0U);
}

void
vmxDeckWebClientSetVolume
(
    vmxDeckWebClient_t *pClient,
    bool                bIsDevice,
    uint32_t            handle,
    float               volume,
    uint32_t            nowMs
)
{
    if (!(volume >= 0.0F)) // also catches NaN
    {
        volume = 0.0F;
    }
    if (volume > 1.0F)
    {
        volume = 1.0F;
    }
    const vmxDeckUq115_t value =
        (vmxDeckUq115_t)((volume * (float)VMXDECK_UQ1_15_ONE) + 0.5F);
    vmxDeckClientProtoRequestVolume(
        &pClient->proto, bIsDevice, (uint16_t)handle, value, nowMs
    );
}

bool
vmxDeckWebClientSetMute
(
    vmxDeckWebClient_t *pClient,
    bool                bIsDevice,
    uint32_t            handle,
    bool                bMuted
)
{
    return vmxDeckClientProtoSendMute(
        &pClient->proto, bIsDevice, (uint16_t)handle, bMuted
    );
}

bool
vmxDeckWebClientSetPeakPeriod
(
    vmxDeckWebClient_t *pClient,
    uint32_t            periodMs
)
{
    if (periodMs > UINT16_MAX)
    {
        periodMs = UINT16_MAX;
    }
    return vmxDeckClientProtoSendPeakPeriod(
        &pClient->proto, (uint16_t)periodMs
    );
}

/* ==== Static Function Implementations ===================================== */

/** @brief `client_proto`'s transmit hook: appends a frame for JavaScript. */
static bool
s_queueTx
(
    const uint8_t *pFrame,
    size_t         frameLen,
    void          *pUserData
)
{
    vmxDeckWebClient_t *pClient = (vmxDeckWebClient_t *)pUserData;
    switch ((vmxDeckWebSecureState_t)pClient->secureState)
    {
        case VMXDECK_WEB_SECURE_OFF:
            return s_appendTx(pClient, pFrame, frameLen);
        case VMXDECK_WEB_SECURE_HANDSHAKING:
            // Held until the host proves its key, then sealed.
            if ((size_t)(VMXDECK_WEB_PENDING_CAPACITY - pClient->pendingSize) <
                frameLen)
            {
                return false;
            }
            memcpy(&pClient->pending[pClient->pendingSize], pFrame, frameLen);
            pClient->pendingSize += (uint32_t)frameLen;
            return true;
        case VMXDECK_WEB_SECURE_ESTABLISHED:
            return s_sealTx(pClient, pFrame, frameLen);
        case VMXDECK_WEB_SECURE_FAILED:
        case VMXDECK_WEB_SECURE_WRONG_HOST:
        default: return false;
    }
}

/** @brief Appends raw bytes for JavaScript to send. */
static bool
s_appendTx
(
    vmxDeckWebClient_t *pClient,
    const uint8_t      *pData,
    size_t              len
)
{
    if ((size_t)(VMXDECK_WEB_TX_CAPACITY - pClient->txSize) < len)
    {
        return false; // JavaScript has not drained; the proto retries.
    }
    memcpy(&pClient->tx[pClient->txSize], pData, len);
    pClient->txSize += (uint32_t)len;
    return true;
}

/** @brief Seals frames (in records of at most `EMBR_LINK_CHANNEL_MAX_PLAIN`)
 *         onto the outgoing bytes. */
static bool
s_sealTx
(
    vmxDeckWebClient_t *pClient,
    const uint8_t      *pFrame,
    size_t              frameLen
)
{
    size_t at = 0U;
    while (at < frameLen)
    {
        size_t take = frameLen - at;
        if (take > EMBR_LINK_CHANNEL_MAX_PLAIN)
        {
            take = EMBR_LINK_CHANNEL_MAX_PLAIN;
        }
        const size_t room   = VMXDECK_WEB_TX_CAPACITY - pClient->txSize;
        const size_t sealed = embrLinkChannelSeal(
            &pClient->secure, &pFrame[at], take, &pClient->tx[pClient->txSize],
            room
        );
        if (sealed == 0U)
        {
            return false;
        }
        pClient->txSize += (uint32_t)sealed;
        at              += take;
    }
    return true;
}

/** @brief A record opened: its bytes are wire frames for the client core. */
static void
s_onPlain
(
    const uint8_t *pData,
    size_t         len,
    void          *pUserData
)
{
    vmxDeckWebClient_t *pClient = (vmxDeckWebClient_t *)pUserData;
    if (vmxDeckClientProtoFeedBytes(
            &pClient->proto, pData, len, pClient->lastTickMs
        ))
    {
        pClient->bFeedChanged = true;
    }
}

/**
 * @brief The host answered: check its key against the pinned one, then send
 *        what waited. Nothing (not even a token) leaves for a wrong host.
 */
static void
s_onEstablished
(
    vmxDeckWebClient_t *pClient
)
{
    uint8_t fingerprint[EMBR_LINK_CHANNEL_FINGERPRINT_SIZE];
    embrLinkChannelFingerprint(
        embrLinkChannelHostKey(&pClient->secure), fingerprint
    );
    if (pClient->bPinned &&
        (memcmp(fingerprint, pClient->hostKey, sizeof(fingerprint)) != 0))
    {
        embrLinkChannelWipe(&pClient->secure);
        pClient->pendingSize = 0U;
        pClient->secureState = (uint8_t)VMXDECK_WEB_SECURE_WRONG_HOST;
        return;
    }
    memcpy(pClient->hostKey, fingerprint, sizeof(fingerprint));
    pClient->secureState = (uint8_t)VMXDECK_WEB_SECURE_ESTABLISHED;
    if (pClient->pendingSize > 0U)
    {
        // Whole frames, one record each (a frame fits in a record).
        (void)s_sealTx(pClient, pClient->pending, pClient->pendingSize);
        pClient->pendingSize = 0U;
    }
}

static float
s_unit
(
    vmxDeckUq115_t value
)
{
    return (float)value / (float)VMXDECK_UQ1_15_ONE;
}

static const vmxDeckClientDevice_t *
s_deviceAt
(
    const vmxDeckWebClient_t *pClient,
    uint32_t                  index
)
{
    return (index < pClient->state.deviceCount) ? &pClient->state.devices[index]
                                                : NULL;
}

static const vmxDeckClientSession_t *
s_sessionAt
(
    const vmxDeckWebClient_t *pClient,
    uint32_t                  index
)
{
    return (index < pClient->state.sessionCount)
               ? &pClient->state.sessions[index]
               : NULL;
}
