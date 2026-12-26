/**
 * @file ServerSession.cpp
 * @brief Implementation of `vmxdeck::server::ServerSession` state machine and live
 *        client logging.
 */

/* ==== Application Includes ================================================ */
#include <vmxdeck/server/ServerSession.h>

/* ==== Library Includes ==================================================== */
#include <embr/link/pairing/PairingStore.h>
#include <vmxdeck/wire_protocol/codec.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <array>
#include <cstdio>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace vmxdeck::server
{

// The wire protocol carries Embr Link Pairing's tokens, codes and names.
static_assert(VMXDECK_TOKEN_SIZE == embr::link::kAccessTokenSize);
static_assert(VMXDECK_PAIRING_CODE_DIGITS == embr::link::kPairingCodeDigits);
static_assert(VMXDECK_MAX_NAME_LEN == embr::link::kMaxDeviceNameLength);

/* ==== Forward Declarations ================================================ */

namespace
{

const char *statusToString(vmxDeckStatus_t status);
const char *msgTypeToString(uint8_t msgType);
std::string formatCommandDetail(const vmxDeckMessage_t &msg);
std::string formatHex32(uint32_t value);
/** @brief Lowers a volume in @p msg to 100 %, for clients that take no more. */
void limitVolumes(vmxDeckMessage_t &msg);

} // namespace

/* ==== Public Function Implementations ===================================== */

ServerSession::ServerSession
(
    std::shared_ptr<embr::link::ITransport> pTransport,
    std::shared_ptr<VmxBridge>              pBridge,
    ServerSessionConfig                     config
)
: m_pTransport(std::move(pTransport)), m_pBridge(std::move(pBridge)),
  m_config(std::move(config)), m_activePeakPeriod(m_config.defaultPeakPeriod)
{
    vmxDeckFrameDecoderInit(&m_decoder);
    if (m_pBridge)
    {
        const float limit = std::min(
            {
                m_config.maxVolume,
                m_pBridge->maxVolume(),
                vmxDeckVolumeToFloat(VMXDECK_VOLUME_LIMIT_ABOVE_ONE),
            }
        );
        m_volumeLimit =
            std::max(vmxDeckVolumeFromFloat(limit), VMXDECK_UQ1_15_ONE);
    }
}

ServerSession::~ServerSession()
{
    try
    {
        stop();
    }
    catch (...) // NOLINT(bugprone-empty-catch)
    {
        // Destructor must never propagate exceptions.
    }
}

bool
ServerSession::start()
{
    if (!m_pTransport || !m_pBridge)
    {
        return false;
    }

    if (m_bRunning.exchange(true, std::memory_order_acq_rel))
    {
        return true;
    }

    m_bStopping.store(false, std::memory_order_release);
    m_state.store(SessionState::Disconnected, std::memory_order_release);

    {
        const std::scoped_lock lock(m_rxMutex);
        vmxDeckFrameDecoderInit(&m_decoder);
    }

    m_pBridge->setEventCallback([this](const vmxDeckMessage_t &msg)
                                { onBridgeEvent(msg); });
    m_pBridge->start();
    m_pBridge->setActivePeakSamplingPeriod(std::chrono::milliseconds(0));

    m_pTransport->setCallbacks(
        embr::link::TransportCallbacks{
            .onConnected    = [this] { onTransportConnected(); },
            .onDisconnected = [this](const std::string &reason)
            { onTransportDisconnected(reason); },
            .onBytesReceived = [this](std::span<const uint8_t> data)
            { onTransportBytes(data); },
        }
    );

    if (!m_pTransport->start())
    {
        m_pBridge->setEventCallback(nullptr);
        m_pBridge->stop();
        m_bRunning.store(false, std::memory_order_release);
        return false;
    }

    if (!m_config.bManualHousekeeping)
    {
        m_housekeepingThread = std::thread([this] { housekeepingLoop(); });
    }
    return true;
}

void
ServerSession::runHousekeeping()
{
    if (!m_bRunning.load(std::memory_order_acquire) ||
        m_bStopping.load(std::memory_order_acquire))
    {
        return;
    }
    std::unique_lock<std::mutex> lock(m_stateMutex);
    if (m_bStopping.load(std::memory_order_acquire))
    {
        return;
    }
    housekeepingStep(lock);
}

void
ServerSession::stop()
{
    if (!m_bRunning.exchange(false, std::memory_order_acq_rel))
    {
        return;
    }

    m_bStopping.store(true, std::memory_order_release);
    m_housekeepingCv.notify_all();

    if (m_pBridge)
    {
        m_pBridge->setEventCallback(nullptr);
        m_pBridge->setActivePeakSamplingPeriod(std::chrono::milliseconds(0));
    }

    if (m_housekeepingThread.joinable())
    {
        m_housekeepingThread.join();
    }

    if (m_pTransport)
    {
        if (isSessionConnected() && m_pTransport->isConnected())
        {
            vmxDeckMessage_t bye{};
            bye.header.msgType = VMXDECK_MSG_SERVER_GOODBYE;
            if (sendMessage(bye))
            {
                log("TX SERVER_GOODBYE (orderly shutdown)");
                m_pTransport->flush(std::chrono::milliseconds(150));
            }
        }
        m_pTransport->stop();
    }

    if (m_pBridge)
    {
        m_pBridge->stop();
    }

    m_state.store(SessionState::Disconnected, std::memory_order_release);
}

SessionState
ServerSession::state() const
{
    return m_state.load(std::memory_order_acquire);
}

bool
ServerSession::isSessionConnected() const
{
    return state() == SessionState::Connected;
}

uint32_t
ServerSession::sessionEpoch() const
{
    return m_sessionEpoch.load(std::memory_order_acquire);
}

ServerSessionStats
ServerSession::stats() const
{
    ServerSessionStats out{};
    {
        const std::scoped_lock lock(m_rxMutex);
        out.framesRx   = m_decoder.frame.framesOk;
        out.crcErrors  = m_decoder.frame.crcErrors;
        out.cobsErrors = m_decoder.frame.cobsErrors;
    }
    {
        const std::scoped_lock lock(m_txMutex);
        out.framesTx = m_framesTx;
    }
    {
        const std::scoped_lock lock(m_stateMutex);
        out.snapshotsSent   = m_snapshotsSent;
        out.commandsHandled = m_commandsHandled;
    }
    return out;
}

/* ==== Private Function Implementations ==================================== */

void
ServerSession::onTransportConnected()
{
    {
        const std::scoped_lock lock(m_rxMutex);
        vmxDeckFrameDecoderReset(&m_decoder);
    }
    {
        const std::scoped_lock lock(m_stateMutex);
        m_bLinkUp        = true;
        m_linkUpAt       = now();
        m_bAuthenticated = false;
        m_bRejected      = false;
        m_authFailures   = 0U;
        m_deviceId.clear();
        m_deviceName.clear();
        m_bPairRequested = false;
        m_requestedName.clear();
    }
    log("Transport link up (" + m_pTransport->endpointDescription() +
        (m_config.bRequireAuth ? "), awaiting AUTH or PAIR"
                               : "), awaiting CLIENT_HELLO"));
    reportStatus(SessionStatusKind::LinkUp, 0U, {});
}

void
ServerSession::onTransportDisconnected
(
    const std::string &reason
)
{
    {
        const std::scoped_lock lock(m_rxMutex);
        vmxDeckFrameDecoderReset(&m_decoder);
    }
    {
        const std::scoped_lock lock(m_stateMutex);
        m_bLinkUp        = false;
        m_bAuthenticated = false;
    }
    transitionToDisconnected("transport disconnected: " + reason);
    reportStatus(SessionStatusKind::LinkDown, 0U, reason);
}

void
ServerSession::onTransportBytes
(
    std::span<const uint8_t> data
)
{
    if (m_bStopping.load(std::memory_order_acquire) || data.empty())
    {
        return;
    }

    // Collect decoded packets under m_rxMutex, then dispatch without holding
    // m_rxMutex.
    struct DecodedBuf
    {
        std::array<uint8_t, VMXDECK_HEADER_SIZE + VMXDECK_MAX_PAYLOAD_SIZE>
               bytes{};
        size_t len = 0U;
    };
    std::vector<DecodedBuf> packets;

    {
        const std::scoped_lock lock(m_rxMutex);
        vmxDeckFrameDecoderFeed(
            &m_decoder, data.data(), data.size(),
            [](const uint8_t *pPkt, size_t pktLen, void *pUserData)
            {
                auto *pList = static_cast<std::vector<DecodedBuf> *>(pUserData);
                if (pktLen <= (VMXDECK_HEADER_SIZE + VMXDECK_MAX_PAYLOAD_SIZE))
                {
                    DecodedBuf entry{};
                    std::copy_n(pPkt, pktLen, entry.bytes.data());
                    entry.len = pktLen;
                    pList->push_back(entry);
                }
            },
            &packets
        );
    }

    for (const auto &pkt : packets)
    {
        if (m_bStopping.load(std::memory_order_acquire))
        {
            break;
        }
        onFrameDecoded(pkt.bytes.data(), pkt.len);
    }
}

void
ServerSession::onFrameDecoded
(
    const uint8_t *pPacket,
    size_t         packetLen
)
{
    vmxDeckMessage_t      msg{};
    const vmxDeckStatus_t decodeStatus =
        vmxDeckDecodePacket(pPacket, packetLen, &msg);
    if (decodeStatus != VMXDECK_STATUS_OK)
    {
        const uint8_t refMsgType = (packetLen >= 2U) ? pPacket[1] : 0U;
        const uint8_t refSeq     = (packetLen >= 4U) ? pPacket[3] : 0U;
        log(std::string("RX decode error (seq=") + std::to_string(refSeq) +
            ", msg=" + msgTypeToString(refMsgType) + ") -> NACK(" +
            statusToString(decodeStatus) + ")");
        sendAckOrNack(refSeq, refMsgType, decodeStatus);
        return;
    }

    const auto current = now();
    {
        const std::scoped_lock lock(m_stateMutex);
        m_lastClientActivity = current;
    }

    if ((msg.header.msgType == VMXDECK_MSG_AUTH) ||
        (msg.header.msgType == VMXDECK_MSG_PAIR))
    {
        handleAuth(msg);
        return;
    }
    if (msg.header.msgType == VMXDECK_MSG_PAIR_REQUEST)
    {
        handlePairRequest(msg);
        return;
    }

    if (!isAuthorized())
    {
        log(std::string("RX ") + msgTypeToString(msg.header.msgType) +
            " before AUTH -> NACK(ERR_UNAUTHORIZED)");
        sendAckOrNack(
            msg.header.seq, msg.header.msgType, VMXDECK_STATUS_ERR_UNAUTHORIZED
        );
        return;
    }

    if (msg.header.msgType == VMXDECK_MSG_CLIENT_HELLO)
    {
        handleClientHello(msg);
        return;
    }

    if (!isSessionConnected())
    {
        log(std::string("RX ") + msgTypeToString(msg.header.msgType) +
            " while disconnected -> NACK(ERR_INVALID_STATE)");
        sendAckOrNack(
            msg.header.seq, msg.header.msgType, VMXDECK_STATUS_ERR_INVALID_STATE
        );
        if (msg.header.msgType == VMXDECK_MSG_PING)
        {
            // A heartbeat: the client still thinks it has a session, which
            // this host dropped (it timed out, e.g. while the computer
            // slept). Every reply counts as life to the client, so without
            // this it would never say hello again.
            log("TX SERVER_GOODBYE (no session: say hello again)");
            vmxDeckMessage_t bye{};
            bye.header.msgType = VMXDECK_MSG_SERVER_GOODBYE;
            (void)sendMessage(bye);
        }
        return;
    }

    switch (msg.header.msgType)
    {
        case VMXDECK_MSG_PING:
        {
            vmxDeckMessage_t pong{};
            pong.header.msgType            = VMXDECK_MSG_PONG;
            pong.body.pingPong.timestampMs = msg.body.pingPong.timestampMs;
            sendMessage(pong);
            break;
        }

        case VMXDECK_MSG_PONG: break;

        case VMXDECK_MSG_CLIENT_INFO:
        {
            const auto &info = msg.body.clientInfo;
            {
                const std::scoped_lock lock(m_stateMutex);
                m_clientFirmwareVersion   = info.firmwareVersion;
                m_clientBootloaderVersion = info.bootloaderVersion;
                m_clientCapabilities      = info.capabilities;
                if (info.bHasBoardInfo)
                {
                    m_clientBoardId = info.boardId;
                }
            }
            log("RX CLIENT_INFO (firmware=0x" +
                formatHex32(info.firmwareVersion) + ", bootloader=0x" +
                formatHex32(info.bootloaderVersion) + ", caps=0x" +
                formatHex32(info.capabilities) +
                (info.bHasBoardInfo ? ", board=0x" + formatHex32(info.boardId)
                                    : std::string()) +
                ")");
            reportStatus(SessionStatusKind::ClientInfoReceived, 0U, {});
            break;
        }

        case VMXDECK_MSG_REQUEST_SNAPSHOT:
        {
            uint32_t snapshotId = 0U;
            {
                const std::scoped_lock lock(m_stateMutex);
                snapshotId = ++m_nextSnapshotId;
            }
            log("RX REQUEST_SNAPSHOT -> resyncing snapshot #" +
                std::to_string(snapshotId));
            sendSnapshot(snapshotId);
            break;
        }

        case VMXDECK_MSG_SET_DEVICE_VOLUME:
        case VMXDECK_MSG_SET_DEVICE_MUTE:
        case VMXDECK_MSG_SET_SESSION_VOLUME:
        case VMXDECK_MSG_SET_SESSION_MUTE:
        case VMXDECK_MSG_SET_PEAK_PERIOD:
        {
            if ((msg.header.msgType == VMXDECK_MSG_SET_DEVICE_VOLUME) ||
                (msg.header.msgType == VMXDECK_MSG_SET_SESSION_VOLUME))
            {
                msg.body.setVolume.volume =
                    std::min(msg.body.setVolume.volume, m_volumeLimit);
            }
            const vmxDeckStatus_t cmdStatus = m_pBridge->executeCommand(msg);
            {
                const std::scoped_lock lock(m_stateMutex);
                m_commandsHandled++;
                if ((msg.header.msgType == VMXDECK_MSG_SET_PEAK_PERIOD) &&
                    (cmdStatus == VMXDECK_STATUS_OK))
                {
                    m_activePeakPeriod = std::chrono::milliseconds(
                        msg.body.setPeakPeriod.periodMs
                    );
                }
            }
            log(std::string("RX ") + msgTypeToString(msg.header.msgType) +
                " (" + formatCommandDetail(msg) + ") -> " +
                (cmdStatus == VMXDECK_STATUS_OK
                     ? "ACK(OK)"
                     : std::string("NACK(") + statusToString(cmdStatus) + ")"));
            sendAckOrNack(msg.header.seq, msg.header.msgType, cmdStatus);
            break;
        }

        default:
            log(std::string("RX unknown message type 0x") +
                std::to_string(msg.header.msgType) +
                " -> NACK(ERR_UNKNOWN_MSG)");
            sendAckOrNack(
                msg.header.seq, msg.header.msgType,
                VMXDECK_STATUS_ERR_UNKNOWN_MSG
            );
            break;
    }
}

void
ServerSession::handleClientHello
(
    const vmxDeckMessage_t &msg
)
{
    const auto current       = now();
    const bool bWasConnected = isSessionConnected();

    std::chrono::milliseconds activePeriod = m_config.defaultPeakPeriod;
    if (msg.body.clientHello.requestedPeakPeriodMs > 0U)
    {
        activePeriod = std::chrono::milliseconds(
            msg.body.clientHello.requestedPeakPeriodMs
        );
    }

    uint32_t epoch = 0U;
    if (m_config.epochSource)
    {
        epoch = m_config.epochSource();
        m_sessionEpoch.store(epoch, std::memory_order_release);
    }
    else
    {
        epoch = m_sessionEpoch.fetch_add(1U, std::memory_order_acq_rel) + 1U;
    }
    uint32_t snapshotId = 0U;

    {
        const std::scoped_lock lock(m_stateMutex);
        m_lastClientActivity = current;
        m_lastPeakFlush      = current;
        m_activePeakPeriod   = activePeriod;
        snapshotId           = ++m_nextSnapshotId;
    }

    m_state.store(SessionState::Connected, std::memory_order_release);
    m_pBridge->setActivePeakSamplingPeriod(activePeriod);

    vmxDeckMessage_t hello{};
    hello.header.msgType = VMXDECK_MSG_SERVER_HELLO;
    hello.body.serverHello.maxFrameSize =
        static_cast<uint16_t>(VMXDECK_MAX_ENCODED_FRAME_SIZE);
    hello.body.serverHello.activePeakPeriodMs = static_cast<uint16_t>(
        std::min<long long>(activePeriod.count(), 65535LL)
    );
    hello.body.serverHello.sessionEpoch = epoch;
    hello.body.serverHello.capabilities =
        VMXDECK_SERVER_CAP_CLIENT_INFO | VMXDECK_SERVER_CAP_CLIENT_BOARD |
        ((m_volumeLimit > VMXDECK_UQ1_15_ONE)
             ? VMXDECK_SERVER_CAP_VOLUME_ABOVE_ONE
             : 0U);
    m_bClientTakesLoudVolumes.store(
        (msg.body.clientHello.capabilities &
         VMXDECK_CLIENT_CAP_VOLUME_ABOVE_ONE) != 0U,
        std::memory_order_release
    );
    {
        const std::scoped_lock lock(m_stateMutex);
        m_clientCapabilities = msg.body.clientHello.capabilities;
    }
    sendMessage(hello);

    log(std::string(
            bWasConnected ? "RX unsolicited CLIENT_HELLO (client "
                            "rebooted/resyncing)"
                          : "RX CLIENT_HELLO"
        ) +
        " -> TX SERVER_HELLO (epoch=" + std::to_string(epoch) +
        ", peakPeriod=" + std::to_string(activePeriod.count()) + "ms)");

    sendSnapshot(snapshotId);
    reportStatus(SessionStatusKind::SessionOpened, epoch, {});
}

void
ServerSession::sendSnapshot
(
    uint32_t snapshotId
)
{
    std::vector<vmxDeckMessage_t> messages;
    uint16_t                      devCount  = 0U;
    uint16_t                      sessCount = 0U;

    {
        // Hold m_txMutex across buildSnapshot() and sending all frames so a
        // concurrent bridge delta cannot slip out before SNAPSHOT_BEGIN and be
        // overwritten by a snapshot taken before the delta.
        const std::scoped_lock lock(m_txMutex);
        messages = m_pBridge->buildSnapshot(snapshotId);
        if (!messages.empty() &&
            (messages.front().header.msgType == VMXDECK_MSG_SNAPSHOT_BEGIN))
        {
            devCount  = messages.front().body.snapshotBegin.deviceCount;
            sessCount = messages.front().body.snapshotBegin.sessionCount;
        }

        for (const auto &msg : messages)
        {
            if (!sendMessageLocked(msg))
            {
                break;
            }
        }
    }

    {
        const std::scoped_lock lock(m_stateMutex);
        m_snapshotsSent++;
    }

    log("TX SNAPSHOT #" + std::to_string(snapshotId) + " (" +
        std::to_string(devCount) + " devices, " + std::to_string(sessCount) +
        " sessions)");
}

void
ServerSession::sendAckOrNack
(
    uint8_t         refSeq,
    uint8_t         refMsgType,
    vmxDeckStatus_t status
)
{
    vmxDeckMessage_t reply{};
    reply.header.msgType      = (status == VMXDECK_STATUS_OK)
                                    ? static_cast<uint8_t>(VMXDECK_MSG_ACK)
                                    : static_cast<uint8_t>(VMXDECK_MSG_NACK);
    reply.body.ack.refSeq     = refSeq;
    reply.body.ack.refMsgType = refMsgType;
    reply.body.ack.status     = static_cast<uint8_t>(status);
    sendMessage(reply);
}

void
ServerSession::onBridgeEvent
(
    const vmxDeckMessage_t &msg
)
{
    if (m_bStopping.load(std::memory_order_acquire) || !isSessionConnected())
    {
        return;
    }
    if (sendMessage(msg))
    {
        log(std::string("TX ") + msgTypeToString(msg.header.msgType));
    }
}

bool
ServerSession::sendMessage
(
    vmxDeckMessage_t msg
)
{
    if (!m_pTransport || !m_pTransport->isConnected())
    {
        return false;
    }

    const std::scoped_lock lock(m_txMutex);
    return sendMessageLocked(msg);
}

bool
ServerSession::sendMessageLocked
(
    vmxDeckMessage_t msg
)
{
    if (!m_pTransport || !m_pTransport->isConnected())
    {
        return false;
    }

    std::array<uint8_t, VMXDECK_MAX_ENCODED_FRAME_SIZE> frame{};
    size_t                                              frameLen = 0U;

    if (!m_bClientTakesLoudVolumes.load(std::memory_order_acquire))
    {
        limitVolumes(msg);
    }

    msg.header.version = VMXDECK_PROTOCOL_VERSION;
    msg.header.seq     = m_txSeq++;

    if (vmxDeckEncodeMessage(&msg, frame.data(), frame.size(), &frameLen) !=
        VMXDECK_STATUS_OK)
    {
        return false;
    }

    if (!m_pTransport->send(std::span<const uint8_t>(frame.data(), frameLen)))
    {
        return false;
    }

    m_framesTx++;
    return true;
}

void
ServerSession::handleAuth
(
    const vmxDeckMessage_t &msg
)
{
    const bool bPair = (msg.header.msgType == VMXDECK_MSG_PAIR);
    if (!m_config.pPairing)
    {
        log(std::string("RX ") + msgTypeToString(msg.header.msgType) +
            " but this host has no pairing -> ERR_UNAUTHORIZED");
        sendAuthResult(msg, VMXDECK_STATUS_ERR_UNAUTHORIZED, nullptr);
        return;
    }

    std::optional<embr::link::PairedDevice> device;
    std::optional<embr::link::Pairing>      pairing;
    if (bPair)
    {
        pairing = m_config.pPairing->pair(
            msg.body.pair.code,
            std::string_view(msg.body.pair.name, msg.body.pair.nameLen)
        );
        if (pairing)
        {
            device = pairing->device;
        }
    }
    else
    {
        device = m_config.pPairing->authenticate(msg.body.auth.token);
    }

    if (!device)
    {
        bool bTooMany = false;
        {
            const std::scoped_lock lock(m_stateMutex);
            bTooMany = (++m_authFailures >= m_config.maxAuthFailures);
        }
        log(std::string("RX ") +
            (bPair ? "PAIR with a wrong or expired code"
                   : "AUTH with an unknown token") +
            " -> ERR_UNAUTHORIZED");
        sendAuthResult(msg, VMXDECK_STATUS_ERR_UNAUTHORIZED, nullptr);
        if (bTooMany && m_config.bRequireAuth)
        {
            reject("too many failed authentication attempts");
        }
        return;
    }

    {
        const std::scoped_lock lock(m_stateMutex);
        m_bAuthenticated = true;
        m_authFailures   = 0U;
        m_deviceId       = device->id;
        m_deviceName     = device->name;
    }
    log(std::string(bPair ? "Paired" : "Authenticated") + " \"" + device->name +
        "\" (" + m_pTransport->endpointDescription() + ")");
    sendAuthResult(
        msg, VMXDECK_STATUS_OK, pairing ? pairing->token.data() : nullptr
    );
    reportStatus(SessionStatusKind::Authenticated, 0U, {});
}

void
ServerSession::handlePairRequest
(
    const vmxDeckMessage_t &msg
)
{
    const std::string name(msg.body.pair.name, msg.body.pair.nameLen);
    if (!m_config.pPairing || isAuthorized())
    {
        log("RX PAIR_REQUEST \"" + name + "\" (nothing to approve)");
        return;
    }
    {
        const std::scoped_lock lock(m_stateMutex);
        m_bPairRequested = true;
        m_requestedName  = name;
    }
    log("RX PAIR_REQUEST \"" + name + "\" (" +
        m_pTransport->endpointDescription() + "): waiting for approval");
    reportStatus(SessionStatusKind::PairingRequested, 0U, {});
}

bool
ServerSession::approvePairing()
{
    std::string name;
    {
        const std::scoped_lock lock(m_stateMutex);
        if (!m_config.pPairing || !m_bPairRequested || m_bAuthenticated ||
            m_bRejected)
        {
            return false;
        }
        name = m_requestedName;
    }
    const auto pairing = m_config.pPairing->approve(name);
    if (!pairing)
    {
        return false;
    }
    {
        const std::scoped_lock lock(m_stateMutex);
        m_bAuthenticated = true;
        m_bPairRequested = false;
        m_authFailures   = 0U;
        m_deviceId       = pairing->device.id;
        m_deviceName     = pairing->device.name;
    }
    log("Approved \"" + pairing->device.name + "\" (" +
        m_pTransport->endpointDescription() + ")");
    vmxDeckMessage_t request{}; // unsolicited: no request to answer
    request.header.msgType = VMXDECK_MSG_PAIR_REQUEST;
    sendAuthResult(request, VMXDECK_STATUS_OK, pairing->token.data());
    reportStatus(SessionStatusKind::Authenticated, 0U, {});
    return true;
}

void
ServerSession::sendAuthResult
(
    const vmxDeckMessage_t &request,
    vmxDeckStatus_t         status,
    const uint8_t          *pToken
)
{
    vmxDeckMessage_t reply{};
    reply.header.msgType         = VMXDECK_MSG_AUTH_RESULT;
    reply.header.seq             = request.header.seq;
    reply.body.authResult.status = static_cast<uint8_t>(status);
    if (pToken != nullptr)
    {
        std::copy_n(pToken, VMXDECK_TOKEN_SIZE, reply.body.authResult.token);
    }
    sendMessage(reply);
}

bool
ServerSession::isAuthorized() const
{
    if (!m_config.bRequireAuth)
    {
        return true;
    }
    const std::scoped_lock lock(m_stateMutex);
    return m_bAuthenticated;
}

void
ServerSession::reject
(
    const std::string &reason
)
{
    {
        const std::scoped_lock lock(m_stateMutex);
        if (m_bRejected)
        {
            return;
        }
        m_bRejected = true;
    }
    log("Rejecting " + m_pTransport->endpointDescription() + ": " + reason);
    transitionToDisconnected(reason);
    reportStatus(SessionStatusKind::Rejected, 0U, reason);
}

void
ServerSession::transitionToDisconnected
(
    const std::string &reason
)
{
    const auto prev =
        m_state.exchange(SessionState::Disconnected, std::memory_order_acq_rel);
    if (prev == SessionState::Connected)
    {
        m_pBridge->setActivePeakSamplingPeriod(std::chrono::milliseconds(0));
        // Clear any stale dirty peaks so the next client starts clean.
        (void)m_pBridge->drainPeakBatches();
        const auto st = stats();
        log("Client session closed (" + reason + "; tx=" +
            std::to_string(st.framesTx) + " rx=" + std::to_string(st.framesRx) +
            " cmds=" + std::to_string(st.commandsHandled) + " crcErr=" +
            std::to_string(st.crcErrors) + ") — waiting for next client");
        reportStatus(SessionStatusKind::SessionClosed, 0U, reason);
    }
}

void
ServerSession::housekeepingStep
(
    std::unique_lock<std::mutex> &lock
)
{
    const auto current = now();
    if (m_config.bRequireAuth && m_bLinkUp && !m_bAuthenticated &&
        !m_bRejected && (m_config.authTimeout.count() > 0) &&
        ((current - m_linkUpAt) > m_config.authTimeout))
    {
        lock.unlock();
        reject("did not authenticate in time");
        lock.lock();
        return;
    }

    if (!isSessionConnected())
    {
        return;
    }

    // Check heartbeat timeout (detects silent UART unplug / MCU hang).
    if ((m_config.heartbeatTimeout.count() > 0) &&
        ((current - m_lastClientActivity) > m_config.heartbeatTimeout))
    {
        lock.unlock();
        transitionToDisconnected("heartbeat timeout");
        lock.lock();
        return;
    }

    // Flush coalesced PEAK_BATCH frames at activePeakPeriod.
    if ((m_activePeakPeriod.count() > 0) &&
        ((current - m_lastPeakFlush) >= m_activePeakPeriod))
    {
        m_lastPeakFlush = current;
        lock.unlock();
        const auto batches = m_pBridge->drainPeakBatches();
        for (const auto &batch : batches)
        {
            if (!isSessionConnected() ||
                m_bStopping.load(std::memory_order_acquire))
            {
                break;
            }
            sendMessage(batch);
        }
        lock.lock();
    }
}

void
ServerSession::housekeepingLoop()
{
    std::unique_lock<std::mutex> lock(m_stateMutex);
    while (!m_bStopping.load(std::memory_order_acquire))
    {
        (void)m_housekeepingCv.wait_for(
            lock, m_config.housekeepingTick,
            [this] { return m_bStopping.load(std::memory_order_acquire); }
        );

        if (m_bStopping.load(std::memory_order_acquire))
        {
            break;
        }

        housekeepingStep(lock);
    }
}

std::chrono::steady_clock::time_point
ServerSession::now() const
{
    return m_config.clock ? m_config.clock() : std::chrono::steady_clock::now();
}

void
ServerSession::log
(
    const std::string &line
) const
{
    if (m_config.logCallback)
    {
        m_config.logCallback(line);
    }
}

void
ServerSession::reportStatus
(
    SessionStatusKind  kind,
    uint32_t           epoch,
    const std::string &reason
) const
{
    if (!m_config.statusCallback || m_bStopping.load(std::memory_order_acquire))
    {
        return;
    }
    ServerSessionStatus status{
        .kind          = kind,
        .endpoint      = m_pTransport->endpointDescription(),
        .epoch         = epoch,
        .reason        = reason,
        .deviceId      = {},
        .deviceName    = {},
        .requestedName = {},
    };
    {
        const std::scoped_lock lock(m_stateMutex);
        status.deviceId           = m_deviceId;
        status.deviceName         = m_deviceName;
        status.clientCapabilities = m_clientCapabilities;
        status.firmwareVersion    = m_clientFirmwareVersion;
        status.bootloaderVersion  = m_clientBootloaderVersion;
        status.boardId            = m_clientBoardId;
        if (m_bPairRequested)
        {
            status.requestedName = m_requestedName;
        }
    }
    m_config.statusCallback(status);
}

/* ==== Static Function Implementations ===================================== */

namespace
{

const char *
statusToString
(
    vmxDeckStatus_t status
)
{
    switch (status)
    {
        case VMXDECK_STATUS_OK: return "OK";
        case VMXDECK_STATUS_ERR_UNKNOWN_MSG: return "ERR_UNKNOWN_MSG";
        case VMXDECK_STATUS_ERR_BAD_PAYLOAD: return "ERR_BAD_PAYLOAD";
        case VMXDECK_STATUS_ERR_NOT_FOUND: return "ERR_NOT_FOUND";
        case VMXDECK_STATUS_ERR_UNSUPPORTED: return "ERR_UNSUPPORTED";
        case VMXDECK_STATUS_ERR_BACKEND_FAILED: return "ERR_BACKEND_FAILED";
        case VMXDECK_STATUS_ERR_INVALID_STATE: return "ERR_INVALID_STATE";
        case VMXDECK_STATUS_ERR_VERSION_MISMATCH: return "ERR_VERSION_MISMATCH";
        case VMXDECK_STATUS_ERR_UNAUTHORIZED: return "ERR_UNAUTHORIZED";
        default: return "ERR_UNKNOWN";
    }
}

const char *
msgTypeToString
(
    uint8_t msgType
)
{
    switch (msgType)
    {
        case VMXDECK_MSG_CLIENT_HELLO: return "CLIENT_HELLO";
        case VMXDECK_MSG_SERVER_HELLO: return "SERVER_HELLO";
        case VMXDECK_MSG_PING: return "PING";
        case VMXDECK_MSG_PONG: return "PONG";
        case VMXDECK_MSG_REQUEST_SNAPSHOT: return "REQUEST_SNAPSHOT";
        case VMXDECK_MSG_SNAPSHOT_BEGIN: return "SNAPSHOT_BEGIN";
        case VMXDECK_MSG_SNAPSHOT_END: return "SNAPSHOT_END";
        case VMXDECK_MSG_ACK: return "ACK";
        case VMXDECK_MSG_NACK: return "NACK";
        case VMXDECK_MSG_SERVER_GOODBYE: return "SERVER_GOODBYE";
        case VMXDECK_MSG_AUTH: return "AUTH";
        case VMXDECK_MSG_PAIR: return "PAIR";
        case VMXDECK_MSG_PAIR_REQUEST: return "PAIR_REQUEST";
        case VMXDECK_MSG_CLIENT_INFO: return "CLIENT_INFO";
        case VMXDECK_MSG_AUTH_RESULT: return "AUTH_RESULT";
        case VMXDECK_MSG_DEVICE_ADDED: return "DEVICE_ADDED";
        case VMXDECK_MSG_DEVICE_REMOVED: return "DEVICE_REMOVED";
        case VMXDECK_MSG_DEVICE_UPDATED: return "DEVICE_UPDATED";
        case VMXDECK_MSG_SESSION_ADDED: return "SESSION_ADDED";
        case VMXDECK_MSG_SESSION_REMOVED: return "SESSION_REMOVED";
        case VMXDECK_MSG_SESSION_UPDATED: return "SESSION_UPDATED";
        case VMXDECK_MSG_PEAK_BATCH: return "PEAK_BATCH";
        case VMXDECK_MSG_SET_DEVICE_VOLUME: return "SET_DEVICE_VOLUME";
        case VMXDECK_MSG_SET_DEVICE_MUTE: return "SET_DEVICE_MUTE";
        case VMXDECK_MSG_SET_SESSION_VOLUME: return "SET_SESSION_VOLUME";
        case VMXDECK_MSG_SET_SESSION_MUTE: return "SET_SESSION_MUTE";
        case VMXDECK_MSG_SET_PEAK_PERIOD: return "SET_PEAK_PERIOD";
        default: return "UNKNOWN";
    }
}

std::string
formatHex32
(
    uint32_t value
)
{
    std::array<char, 9> text{};
    (void)std::snprintf(text.data(), text.size(), "%08X", value);
    return {text.data()};
}

std::string
formatCommandDetail
(
    const vmxDeckMessage_t &msg
)
{
    char buf[128]{};
    switch (msg.header.msgType)
    {
        case VMXDECK_MSG_SET_DEVICE_VOLUME:
        case VMXDECK_MSG_SET_SESSION_VOLUME:
        {
            const float pct =
                vmxDeckVolumeToFloat(msg.body.setVolume.volume) * 100.0F;
            (void)std::snprintf(
                buf, sizeof(buf), "handle=%u volume=%.1f%% (uq1.15=%u)",
                msg.body.setVolume.handle, static_cast<double>(pct),
                msg.body.setVolume.volume
            );
            return buf;
        }
        case VMXDECK_MSG_SET_DEVICE_MUTE:
        case VMXDECK_MSG_SET_SESSION_MUTE:
            (void)std::snprintf(
                buf, sizeof(buf), "handle=%u muted=%s", msg.body.setMute.handle,
                (msg.body.setMute.bIsMuted != 0U) ? "true" : "false"
            );
            return buf;
        case VMXDECK_MSG_SET_PEAK_PERIOD:
            (void)std::snprintf(
                buf, sizeof(buf), "period=%ums", msg.body.setPeakPeriod.periodMs
            );
            return buf;
        default: return "";
    }
}

void
limitVolumes
(
    vmxDeckMessage_t &msg
)
{
    switch (msg.header.msgType)
    {
        case VMXDECK_MSG_DEVICE_ADDED:
            msg.body.deviceAdded.volume =
                vmxDeckUq115Clamp(msg.body.deviceAdded.volume);
            break;
        case VMXDECK_MSG_DEVICE_UPDATED:
            msg.body.deviceUpdated.volume =
                vmxDeckUq115Clamp(msg.body.deviceUpdated.volume);
            break;
        case VMXDECK_MSG_SESSION_ADDED:
            msg.body.sessionAdded.volume =
                vmxDeckUq115Clamp(msg.body.sessionAdded.volume);
            break;
        case VMXDECK_MSG_SESSION_UPDATED:
            msg.body.sessionUpdated.volume =
                vmxDeckUq115Clamp(msg.body.sessionUpdated.volume);
            break;
        default: break;
    }
}

} // namespace

} // namespace vmxdeck::server
