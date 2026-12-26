/**
 * @file ServerSession.h
 * @ingroup vmxdeck_server
 * @brief Protocol session state machine linking a
 *        `embr::link::ITransport` to `vmxdeck::server::VmxBridge`.
 */
#pragma once

/* ==== Application Includes ================================================ */
#include <vmxdeck/server/ServerSessionStats.h>
#include <vmxdeck/server/VmxBridge.h>

/* ==== Library Includes ==================================================== */
#include <embr/link/transport/ITransport.h>
#include <vmxdeck/wire_protocol/frame.h>
#include <vmxdeck/wire_protocol/vmx_serial_if.h>

/* ==== Standard Library Includes =========================================== */
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <thread>

namespace embr::link
{
class PairingStore;
} // namespace embr::link

namespace vmxdeck::server
{

/** @brief High-level protocol session state from the server's perspective. */
enum class SessionState : uint8_t
{
    /** @brief No active handshaked client; peak sampling is paused. */
    Disconnected,
    /**
     * @brief Client completed `VMXDECK_MSG_CLIENT_HELLO` handshake and receives
     *        live deltas/peaks.
     */
    Connected,
};

/** @brief What changed in a `vmxdeck::server::ServerSessionStatus` report. */
enum class SessionStatusKind : uint8_t
{
    /** @brief The transport link came up (port opened or client accepted);
     *         no handshake yet. */
    LinkUp,
    /** @brief A `VMXDECK_MSG_CLIENT_HELLO` handshake completed (also on a
     *         re-handshake, with the new epoch). */
    SessionOpened,
    /** @brief A handshaked session ended (link drop or heartbeat timeout). */
    SessionClosed,
    /** @brief The transport link went down. */
    LinkDown,
    /** @brief The client authenticated (`VMXDECK_MSG_AUTH`) or paired
     *         (`VMXDECK_MSG_PAIR`); `ServerSessionStatus::deviceId` says as
     *         which paired device. */
    Authenticated,
    /** @brief The client failed to authenticate too often, or did not in
     *         time; the host should drop the link. */
    Rejected,
    /** @brief An unauthenticated client asked to pair without a code
     *         (`VMXDECK_MSG_PAIR_REQUEST`), as
     *         `ServerSessionStatus::requestedName`; `approvePairing()`
     *         lets it in. */
    PairingRequested,
    /** @brief The client said what it runs (`VMXDECK_MSG_CLIENT_INFO`):
     *         `ServerSessionStatus::firmwareVersion` and
     *         `ServerSessionStatus::bootloaderVersion`. */
    ClientInfoReceived,
};

/**
 * @brief One status change reported through
 *        `vmxdeck::server::ServerSessionConfig::statusCallback`.
 */
struct ServerSessionStatus
{
    SessionStatusKind kind = SessionStatusKind::LinkUp; /**< What changed. */
    std::string       endpoint;   /**< The transport's endpoint description. */
    uint32_t          epoch = 0U; /**< Session epoch (`SessionOpened`). */
    std::string       reason;     /**< Why (`SessionClosed`, `LinkDown`,
                                       `Rejected`). */
    std::string       deviceId;   /**< The paired device, once authenticated. */
    std::string       deviceName; /**< Its name, once authenticated. */
    std::string       requestedName; /**< The name a client waiting for approval
                                    gave (`PairingRequested`). */
    /** @brief `VMXDECK_CLIENT_CAP_*` bits from the last `CLIENT_HELLO`. */
    uint32_t clientCapabilities = 0U;
    /** @brief The client's firmware version from `CLIENT_INFO` (major << 24
     *         | minor << 16 | patch); 0 until it says. */
    uint32_t firmwareVersion = 0U;
    /** @brief Its bootloader's version from `CLIENT_INFO`; 0 without one. */
    uint32_t bootloaderVersion = 0U;
    /** @brief Its board ID from `CLIENT_INFO`'s long form; 0 until (or
     *         unless) it says. */
    uint32_t boardId = 0U;
};

/** @brief Tuning and diagnostic callback options for ServerSession. */
struct ServerSessionConfig
{
    /** @brief Supplies monotonic time; empty uses `std::chrono::steady_clock`. */
    using Clock = std::function<std::chrono::steady_clock::time_point()>;

    std::chrono::milliseconds defaultPeakPeriod =
        std::chrono::milliseconds(125); /**< Default peak sampling interval when
                                             client requests 0. */
    std::chrono::milliseconds heartbeatTimeout =
        std::chrono::milliseconds(3000); /**< Client inactivity timeout in ms
                                              (`0ms` disables timeout). */
    std::chrono::milliseconds housekeepingTick =
        std::chrono::milliseconds(20); /**< Internal poll cadence for peak
                                            flushing and timeout checks. */
    Clock clock; /**< Optional time source; tests replace it for
                      deterministic timeouts and peak ticks. */
    bool  bManualHousekeeping = false; /**< When true, `start()` runs no
                                           housekeeping thread; call
                                           `runHousekeeping()` by hand. */
    std::function<void(const std::string &)>
        logCallback; /**< Optional sink for live server client-impression log
                        lines. */
    std::function<void(const ServerSessionStatus &)>
        statusCallback; /**< Optional sink for link and handshake changes, so
                           a host can show a client's status. Called on the
                           transport's or the session's own thread, with no
                           session lock held; not called for `stop()`. */
    std::function<uint32_t()>
        epochSource; /**< Optional source of session epochs, shared by a
                        host's sessions so epochs stay unique and increasing
                        across its clients. Empty: this session counts its
                        own, from 1. Must be thread-safe. */
    std::shared_ptr<embr::link::PairingStore>
         pPairing; /**< Checks `VMXDECK_MSG_AUTH` tokens and `VMXDECK_MSG_PAIR`
                     codes; null refuses both. */
    bool bRequireAuth = false; /**< Until the client authenticates or pairs,
                                  refuse every other message with
                                  `VMXDECK_STATUS_ERR_UNAUTHORIZED` (network
                                  clients). */
    std::chrono::milliseconds authTimeout = std::chrono::seconds(
        120
    ); /**< With `bRequireAuth`: report `SessionStatusKind::Rejected` if
          the client has not authenticated this long after its link came
          up (time enough to type a pairing code). `0ms` disables it. */
    float maxVolume = 1.0F; /**< The highest volume clients may set, 1.0 to 1.5,
                               if the mixer can (`VolumeMixer::maxVolume()`).
                               Above 1.0, clients hear of it with
                               `VMXDECK_SERVER_CAP_VOLUME_ABOVE_ONE`. */
    uint32_t maxAuthFailures = 5U; /**< Wrong tokens or codes before the
                                      session reports
                                      `SessionStatusKind::Rejected`. */
};

/**
 * @brief Protocol session state machine connecting a
 *        `embr::link::ITransport` to `vmxdeck::server::VmxBridge`.
 *
 * Manages `VMXDECK_MSG_CLIENT_HELLO` / `VMXDECK_MSG_SERVER_HELLO` handshake, atomic
 * snapshot resyncs, heartbeat liveness timeouts, periodic `VMXDECK_MSG_PEAK_BATCH`
 * flushing, and client command dispatch with `VMXDECK_MSG_ACK` / `VMXDECK_MSG_NACK`
 * replies. Survives client disconnects and restarts continuously while keeping
 * the underlying `vmxdeck::server::VmxBridge` warm.
 */
class ServerSession
{
  public:
    /**
     * @brief Constructs a session binding @p pTransport to @p pBridge.
     * @param pTransport Underlying byte transport
     *                   (`embr::link::TcpServerTransport`,
     *                   `embr::link::SerialTransport`, or
     *                   `embr::link::InMemoryTransport`).
     * @param pBridge    Shared `vmxdeck::server::VmxBridge` managing OS audio
     *                   observers.
     * @param config     Peak period, heartbeat timeout, and logging
     *                   configuration.
     */
    ServerSession(
        std::shared_ptr<embr::link::ITransport> pTransport,
        std::shared_ptr<VmxBridge>              pBridge,
        ServerSessionConfig                     config = {}
    );
    ~ServerSession();

    ServerSession(const ServerSession &)            = delete;
    ServerSession &operator=(const ServerSession &) = delete;

    /**
     * @brief Starts the bridge, transport, and background housekeeping thread.
     * @return true if the transport started successfully, false otherwise.
     */
    bool start();

    /**
     * @brief Stops housekeeping, transport, and bridge cleanly. Idempotent.
     */
    void stop();

    /**
     * @brief Runs one housekeeping pass (auth timeout, heartbeat timeout, and
     *        peak flushing) on the caller's thread. Thread-safe.
     */
    void runHousekeeping();

    /** @brief Returns the current protocol session state. Thread-safe. */
    [[nodiscard]] SessionState state() const;

    /** @brief Convenience check equivalent to `state() ==
     * SessionState::Connected`. */
    [[nodiscard]] bool isSessionConnected() const;

    /** @brief Returns the monotonic session epoch incremented on each
     * `VMXDECK_MSG_CLIENT_HELLO`. */
    [[nodiscard]] uint32_t sessionEpoch() const;

    /** @brief Returns a thread-safe snapshot of cumulative frame and command
     * counters. */
    [[nodiscard]] ServerSessionStats stats() const;

    /**
     * @brief Pairs the client that asked to (`VMXDECK_MSG_PAIR_REQUEST`)
     *        under the name it gave, sends it a new token and lets it in,
     *        as a code would. For the user's approval on the host.
     *        Thread-safe.
     * @return False if it has not asked, is already in, or there is no
     *         pairing store.
     */
    bool approvePairing();

  private:
    void onTransportConnected();
    void onTransportDisconnected(const std::string &reason);
    void onTransportBytes(std::span<const uint8_t> data);
    void onFrameDecoded(const uint8_t *pPacket, size_t packetLen);
    void onBridgeEvent(const vmxDeckMessage_t &msg);

    void handleClientHello(const vmxDeckMessage_t &msg);
    void handleAuth(const vmxDeckMessage_t &msg);
    void handlePairRequest(const vmxDeckMessage_t &msg);
    void sendAuthResult(
        const vmxDeckMessage_t &request,
        vmxDeckStatus_t         status,
        const uint8_t          *pToken
    );
    [[nodiscard]] bool isAuthorized() const;
    void               reject(const std::string &reason);
    void               sendSnapshot(uint32_t snapshotId);
    void
    sendAckOrNack(uint8_t refSeq, uint8_t refMsgType, vmxDeckStatus_t status);
    bool sendMessage(vmxDeckMessage_t msg);
    bool sendMessageLocked(vmxDeckMessage_t msg);

    void transitionToDisconnected(const std::string &reason);
    void housekeepingStep(std::unique_lock<std::mutex> &lock);
    void housekeepingLoop();
    [[nodiscard]] std::chrono::steady_clock::time_point now() const;
    void log(const std::string &line) const;
    void reportStatus(
        SessionStatusKind  kind,
        uint32_t           epoch,
        const std::string &reason
    ) const;

    std::shared_ptr<embr::link::ITransport> m_pTransport;
    std::shared_ptr<VmxBridge>              m_pBridge;
    ServerSessionConfig                     m_config;

    std::atomic<bool>         m_bRunning{false};
    std::atomic<bool>         m_bStopping{false};
    std::atomic<SessionState> m_state{SessionState::Disconnected};
    std::atomic<uint32_t>     m_sessionEpoch{0U};

    mutable std::mutex                    m_stateMutex;
    std::condition_variable               m_housekeepingCv;
    std::chrono::steady_clock::time_point m_lastClientActivity;
    std::chrono::steady_clock::time_point m_lastPeakFlush;
    std::chrono::milliseconds             m_activePeakPeriod{125};
    uint32_t                              m_nextSnapshotId  = 0U;
    uint32_t                              m_snapshotsSent   = 0U;
    uint32_t                              m_commandsHandled = 0U;
    bool                                  m_bLinkUp         = false;
    std::chrono::steady_clock::time_point m_linkUpAt;
    bool                                  m_bAuthenticated = false;
    bool                                  m_bRejected      = false;
    uint32_t                              m_authFailures   = 0U;
    std::string                           m_deviceId;
    std::string                           m_deviceName;
    std::string                           m_requestedName;
    bool                                  m_bPairRequested     = false;
    uint32_t                              m_clientCapabilities = 0U;
    /** @brief What `SET_*_VOLUME` is limited to. */
    vmxDeckUq115_t m_volumeLimit = VMXDECK_UQ1_15_ONE;
    /** @brief The client takes volumes above 100 %. */
    std::atomic<bool> m_bClientTakesLoudVolumes{false};
    uint32_t          m_clientFirmwareVersion   = 0U;
    uint32_t          m_clientBootloaderVersion = 0U;
    uint32_t          m_clientBoardId           = 0U;

    mutable std::mutex    m_rxMutex;
    vmxDeckFrameDecoder_t m_decoder{};

    mutable std::mutex m_txMutex;
    uint8_t            m_txSeq    = 0U;
    uint32_t           m_framesTx = 0U;

    std::thread m_housekeepingThread;
};

} // namespace vmxdeck::server
