/**
 * @file client_proto.h
 * @brief Embedded client protocol session state machine, heartbeat, and volume
 *        coalescer.
 *
 * @defgroup vmxdeck_client_proto Client Protocol Engine
 * @ingroup vmxdeck_client_core
 * @brief Streaming COBS/CRC-16 frame client, handshake/reconnect FSM, keepalive
 *        PING/PONG RTT tracking, optimistic local echo, and 40 ms volume
 *        command coalescing.
 * @{
 */
#pragma once

/* ==== Library Includes ==================================================== */

#include <vmxdeck/client_core/client_state.h>
#include <vmxdeck/client_core/cpu_stats.h>
#include <vmxdeck/client_core/perf_stats.h>
#include <vmxdeck/wire_protocol/frame.h>

/* ==== Standard Library Includes =========================================== */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Defines ============================================================= */

/**
 * @name Protocol Timing Constants
 * Tuning constants for handshake, heartbeat, and volume rate limiting.
 * @{
 */
#define VMXDECK_CLIENT_HELLO_RETRY_MS   (500U)
#define VMXDECK_CLIENT_PING_INTERVAL_MS (500U)
#define VMXDECK_CLIENT_LINK_TIMEOUT_MS  (1800U)
/** @brief How long a snapshot may take before the deck says hello again. */
#define VMXDECK_CLIENT_SYNC_RETRY_MS (1000U)
/** @brief How often in a row a snapshot with items missing is asked for again. */
#define VMXDECK_CLIENT_SNAPSHOT_RETRIES (3U)
/** @brief Max ~25 Hz volume TX rate. */
#define VMXDECK_CLIENT_VOL_COALESCE_MS (40U)
/**
 * @brief How long after the last local volume change the host's volume
 *        updates for that target are held off (see vmxDeckClientProto_t::volHold).
 */
#define VMXDECK_CLIENT_VOL_HOLD_MS (500U)
/** @brief Default 20 Hz peak stream. */
#define VMXDECK_CLIENT_DEFAULT_PEAK_MS (50U)
/** @} */

/* ==== Types =============================================================== */

/** @brief Client protocol link synchronization phase. */
typedef enum vmxDeckClientLinkState
{
    /** @brief No live host; retrying CLIENT_HELLO periodically. */
    VMXDECK_LINK_DISCONNECTED = 0U,
    /** @brief CLIENT_HELLO sent; awaiting SERVER_HELLO. */
    VMXDECK_LINK_HANDSHAKING = 1U,
    /** @brief SERVER_HELLO received; receiving initial snapshot. */
    VMXDECK_LINK_SYNCING = 2U,
    /** @brief Fully synced with live host mixer. */
    VMXDECK_LINK_READY = 3U,
} vmxDeckClientLinkState_t;

/**
 * @brief Where the client is in authenticating to a host that requires it
 *        (network hosts; serial hosts never ask).
 */
typedef enum vmxDeckClientAuthState
{
    /** @brief Nothing sent, and the host has not asked. */
    VMXDECK_AUTH_NONE = 0U,
    /** @brief `VMXDECK_MSG_AUTH` or `VMXDECK_MSG_PAIR` sent; awaiting
     *         `VMXDECK_MSG_AUTH_RESULT`. CLIENT_HELLO retries pause. */
    VMXDECK_AUTH_PENDING = 1U,
    /** @brief The host accepted the token or pairing code. */
    VMXDECK_AUTH_OK = 2U,
    /** @brief The host requires pairing: it refused the token or code, or
     *         answered with `VMXDECK_STATUS_ERR_UNAUTHORIZED`. CLIENT_HELLO
     *         retries pause until the next AUTH or PAIR. */
    VMXDECK_AUTH_REQUIRED = 3U,
} vmxDeckClientAuthState_t;

/** @brief Wire frame transmit callback invoked by `vmxDeckClientProto_t`. */
typedef bool (*vmxDeckClientTxFn_t)(
    const uint8_t *pFrame,
    size_t         frameLen,
    void          *pUserData
);

/** @brief Protocol & RTOS telemetry snapshot displayed in Diagnostics mode. */
typedef struct vmxDeckClientDiag
{
    vmxDeckClientLinkState_t linkState;
    uint32_t                 sessionEpoch;
    uint16_t                 activePeakPeriodMs;
    uint32_t                 lastRttMs;
    uint32_t                 rxFrames;
    uint32_t                 txFrames;
    uint32_t                 rxCrcErrors;
    uint32_t                 rxCobsErrors;
    uint32_t                 rxLengthErrors;
    uint32_t                 rxOverflowErrors;
    uint32_t                 rxDecodeErrors;
    uint32_t                 acksOk;
    uint32_t                 nacks;
    uint32_t                 reconnects;

    /*
     * Populated by embedded RTOS runtime (0 / NULL when running in host
     * tests).
     */
    /** The heap's free bytes, now and at the least; both 0 where nothing has used it. */
    uint32_t rtosFreeHeapBytes;
    uint32_t rtosMinHeapBytes;
    /** The least stack that each task has had left, in bytes. */
    uint32_t    rtosProtoStackLeftBytes;
    uint32_t    rtosInputStackLeftBytes;
    uint32_t    rtosDisplayStackLeftBytes;
    uint32_t    rtosHealthStackLeftBytes;
    const char *pBoardName;
    /** The tasks' shares of the processor; NULL where nobody measures them. */
    const vmxDeckCpuStats_t *pCpu;
    /** How quick the deck is; NULL where nobody measures it. */
    const vmxDeckPerfStats_t *pPerf;

    /*
     * The bootloader contract, from the firmware (0 / false / NULL when not
     * running under a bootloader or in host tests).
     */
    /** @brief Bootloader version (major << 24 | minor << 16 | patch). */
    uint32_t bootloaderVersion;
    /** @brief True once the running image is confirmed (off trial). */
    bool bImageConfirmed;
    /** @brief The last reset's cause, as text. */
    const char *pResetCause;
} vmxDeckClientDiag_t;

/** @brief Embedded client protocol session engine (zero dynamic allocation). */
typedef struct vmxDeckClientProto
{
    vmxDeckFrameDecoder_t decoder;
    vmxDeckClientState_t *pState;
    vmxDeckClientTxFn_t   pTxFn;
    void                 *pTxUserData;

    vmxDeckClientLinkState_t linkState;
    uint8_t                  txSeq;
    uint16_t                 requestedPeakPeriodMs;
    /** @brief `VMXDECK_CLIENT_CAP_*` bits sent in `CLIENT_HELLO`, besides
     *         `VMXDECK_CLIENT_CAP_VOLUME_ABOVE_ONE`, which always is. */
    uint32_t capabilities;
    /** @brief Firmware version sent in `CLIENT_INFO` (0 = unknown). */
    uint32_t firmwareVersion;
    /** @brief Bootloader version sent in `CLIENT_INFO` (0 = none). */
    uint32_t bootloaderVersion;
    /** @brief Board ID sent in `CLIENT_INFO`'s long form (0 = unknown). */
    uint32_t boardId;
    /** @brief `VMXDECK_SERVER_CAP_*` bits of the last `SERVER_HELLO`. */
    uint32_t serverCapabilities;

    uint32_t lastHelloTxMs;
    uint32_t lastPingTxMs;
    uint32_t lastRxMs;
    bool     bRxSeen;
    /** @brief While syncing: when the hello was answered, or the snapshot began. */
    uint32_t syncSinceMs;
    /** @brief The items the current snapshot announced. */
    uint16_t snapshotDevices;
    uint16_t snapshotSessions;
    /** @brief The last snapshot came with items missing: ask for another. */
    bool bSnapshotShort;
    /** @brief Snapshots asked for in a row because items were missing. */
    uint8_t snapshotRetries;

    /*
     * Coalesced pending volume command to avoid flooding UART on fast spins.
     */
    bool           bVolPending;
    bool           bVolPendingIsDevice;
    uint16_t       volPendingHandle;
    vmxDeckUq115_t volPendingValue;
    uint32_t       lastVolTxMs;

    /*
     * While the user is changing a volume, the host's echoes of earlier
     * values lag behind. Holding the local value against them keeps the
     * control from jumping back mid-gesture (and the next encoder detent
     * from building on a stale value). The hold ends when the host echoes
     * the held value, or VMXDECK_CLIENT_VOL_HOLD_MS after the last change; the
     * host's latest value then wins.
     */
    bool           bVolHeld;
    bool           bVolHeldIsDevice;
    uint16_t       volHeldHandle;
    vmxDeckUq115_t volHeldValue;
    uint32_t       volHeldSinceMs;
    bool           bVolHeldHostSeen;
    vmxDeckUq115_t volHeldHostValue;

    /* Scratch TX buffer (avoids large stack frames in RTOS tasks). */
    uint8_t txFrameBuf[VMXDECK_MAX_ENCODED_FRAME_SIZE];

    /** @brief `vmxDeckClientAuthState_t`; reset when the link drops. */
    uint8_t authState;
    /** @brief True once a pairing issued `issuedToken`, until the caller
     *         clears it after saving the token. */
    bool bTokenIssued;
    /** @brief The token a successful `VMXDECK_MSG_PAIR` issued. */
    uint8_t issuedToken[VMXDECK_TOKEN_SIZE];

    vmxDeckClientDiag_t diag;
    bool                bStateDirty;
} vmxDeckClientProto_t;

/* ==== Public Function Declarations ======================================== */

/**
 * @brief Initializes a client protocol session attached to @p pState and
 *        @p pTxFn.
 */
void vmxDeckClientProtoInit(
    vmxDeckClientProto_t *pProto,
    vmxDeckClientState_t *pState,
    vmxDeckClientTxFn_t   pTxFn,
    void                 *pTxUserData
);

/**
 * @brief Feeds raw received serial bytes into the streaming decoder and updates
 *        state.
 * @return true if link state or audio mirror changed.
 */
bool vmxDeckClientProtoFeedBytes(
    vmxDeckClientProto_t *pProto,
    const uint8_t        *pData,
    size_t                len,
    uint32_t              nowMs
);

/**
 * @brief Drives periodic handshake retries, keepalive PINGs, timeouts, and
 *        volume flush.
 * @return true if link state changed.
 */
bool vmxDeckClientProtoTick(vmxDeckClientProto_t *pProto, uint32_t nowMs);

/**
 * @brief Immediately marks the session disconnected (e.g. on USB DTR drop or
 *        host goodbye).
 *
 * Clears the local audio mirror, resets the streaming decoder, increments
 * reconnect count when transitioning out of an active session, and primes the
 * next `CLIENT_HELLO`.
 *
 * @return true if the link state transitioned to `VMXDECK_LINK_DISCONNECTED`.
 */
bool
vmxDeckClientProtoNotifyLinkDown(vmxDeckClientProto_t *pProto, uint32_t nowMs);

/**
 * @brief Immediately transmits a `CLIENT_HELLO` if currently disconnected or
 *        handshaking (e.g. right when USB DTR transitions HIGH after host port
 *        open).
 * @return true if a hello frame was transmitted or link state changed.
 */
bool
vmxDeckClientProtoRequestHelloNow(vmxDeckClientProto_t *pProto, uint32_t nowMs);

/**
 * @brief The highest volume the server lets this client set: 100 %, or
 *        `VMXDECK_VOLUME_LIMIT_ABOVE_ONE` if it offers
 *        `VMXDECK_SERVER_CAP_VOLUME_ABOVE_ONE`.
 *
 * What the server reports can be higher, when another program set it.
 */
vmxDeckUq115_t
vmxDeckClientProtoVolumeLimit(const vmxDeckClientProto_t *pProto);

/**
 * @brief Queues a coalesced volume update, at most
 *        `vmxDeckClientProtoVolumeLimit()`, and applies it optimistically to
 *        local state.
 */
void vmxDeckClientProtoRequestVolume(
    vmxDeckClientProto_t *pProto,
    bool                  bIsDevice,
    uint16_t              handle,
    vmxDeckUq115_t        volume,
    uint32_t              nowMs
);

/**
 * @brief Sends an immediate mute command and applies it optimistically to local
 *        state.
 */
bool vmxDeckClientProtoSendMute(
    vmxDeckClientProto_t *pProto,
    bool                  bIsDevice,
    uint16_t              handle,
    bool                  bIsMuted
);

/** @brief Sends `VMXDECK_MSG_SET_PEAK_PERIOD` (0 disables peak streaming). */
bool vmxDeckClientProtoSendPeakPeriod(
    vmxDeckClientProto_t *pProto,
    uint16_t              periodMs
);

/**
 * @brief Sets the `VMXDECK_CLIENT_CAP_*` bits the next `CLIENT_HELLO`
 *        carries (0 after init).
 */
void vmxDeckClientProtoSetCapabilities(
    vmxDeckClientProto_t *pProto,
    uint32_t              capabilities
);

/**
 * @brief Sets the versions `CLIENT_INFO` reports (package format: major << 24
 *        | minor << 16 | patch). It is sent, with the capabilities, after a
 *        `SERVER_HELLO` that has `VMXDECK_SERVER_CAP_CLIENT_INFO`.
 */
void vmxDeckClientProtoSetVersions(
    vmxDeckClientProto_t *pProto,
    uint32_t              firmwareVersion,
    uint32_t              bootloaderVersion
);

/**
 * @brief Sets the board ID `CLIENT_INFO` reports to a server with
 *        `VMXDECK_SERVER_CAP_CLIENT_BOARD` (from the bootloader's info block).
 */
void vmxDeckClientProtoSetBoard(vmxDeckClientProto_t *pProto, uint32_t boardId);

/** @brief Sends `VMXDECK_MSG_REQUEST_SNAPSHOT` to force a full host resync. */
bool vmxDeckClientProtoSendSnapshotRequest(vmxDeckClientProto_t *pProto);

/**
 * @brief Presents @p pToken (`VMXDECK_TOKEN_SIZE` bytes) with
 *        `VMXDECK_MSG_AUTH`; CLIENT_HELLO follows when the host accepts it.
 */
bool vmxDeckClientProtoSendAuth(
    vmxDeckClientProto_t *pProto,
    const uint8_t        *pToken,
    uint32_t              nowMs
);

/**
 * @brief Pairs with the host's @p code, naming this client @p pName
 *        (@p nameLen bytes of UTF-8); on success the host's token lands in
 *        `issuedToken` (`bTokenIssued`) and CLIENT_HELLO follows.
 */
bool vmxDeckClientProtoSendPair(
    vmxDeckClientProto_t *pProto,
    uint32_t              code,
    const char           *pName,
    size_t                nameLen,
    uint32_t              nowMs
);

/**
 * @brief Asks the host to pair without a code, naming this client @p pName
 *        (@p nameLen bytes of UTF-8). The auth state is unchanged: if
 *        someone approves it on the host, `VMXDECK_MSG_AUTH_RESULT` brings a
 *        token (`bTokenIssued`) and CLIENT_HELLO follows, as after a pairing.
 */
bool vmxDeckClientProtoSendPairRequest(
    vmxDeckClientProto_t *pProto,
    const char           *pName,
    size_t                nameLen
);

/** @brief Sends an explicit `VMXDECK_MSG_PING` stamped with @p nowMs. */
bool vmxDeckClientProtoSendPing(vmxDeckClientProto_t *pProto, uint32_t nowMs);

/**
 * @brief Refreshes decoder error counters in `pProto->diag` and copies it to
 *        @p pOutDiag.
 */
void vmxDeckClientProtoGetDiag(
    const vmxDeckClientProto_t *pProto,
    vmxDeckClientDiag_t        *pOutDiag
);

#ifdef __cplusplus
}
#endif

/** @} */ /* end of vmxdeck_client_proto */
