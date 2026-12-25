/**
 * @file df04_session_locked.cpp
 * @brief DF-04 fuzzer: locked `ServerSession` (`bRequireAuth`) over
 *        `InMemoryTransport` with fake clock and manual housekeeping.
 */

/* ==== Application Includes ================================================ */
#include "WireFuzzSupport.h"

/* ==== Library Includes ==================================================== */
#include <embr/link/pairing/PairingStore.h>
#include <embr/link/transport/InMemoryTransport.h>
#include <fuzzer/FuzzedDataProvider.h>
#include <vmx/AudioDevice.h>
#include <vmx/AudioSession.h>
#include <vmx/VolumeMixer.h>
#include <vmxdeck/server/ServerSession.h>
#include <vmxdeck/server/VmxBridge.h>
#include <vmxdeck/wire_protocol/codec.h>
#include <vmxdeck/wire_protocol/frame.h>
#include <vmxdeck/wire_protocol/vmx_serial_if.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace
{

using namespace std::chrono_literals;
using embr::link::AccessToken;
using embr::link::InMemoryTransport;
using embr::link::PairingStore;
using vmxdeck::server::ServerSession;
using vmxdeck::server::ServerSessionConfig;
using vmxdeck::server::ServerSessionStatus;
using vmxdeck::server::SessionStatusKind;
using vmxdeck::server::VmxBridge;

/** @brief Session spy that aborts if any command ever reaches it. */
class SpyAudioSession final : public vmx::AudioSession
{
  public:
    SpyAudioSession()
    {
        updateName("Music");
        updateProcessId(100U);
        updateState(State::Active);
        updateVolume(0.5F);
        updateMute(false);
        updateControlCapability(ControlCapability::Full);
    }

    bool changeVolume(
        float /*volume*/
    ) override
    {
        std::abort();
    }

    bool changeMute(
        bool /*bMuted*/
    ) override
    {
        std::abort();
    }
};

/** @brief Device spy that aborts if any command ever reaches it. */
class SpyAudioDevice final : public vmx::AudioDevice
{
  public:
    SpyAudioDevice()
    {
        updateName("Speakers");
        updateState(State::Active);
        updateDefault(true);
        updateVolume(0.5F);
        updateMute(false);
        addSession("s1", std::make_shared<SpyAudioSession>());
    }

    bool changeVolume(
        float /*volume*/
    ) override
    {
        std::abort();
    }

    bool changeMute(
        bool /*bMuted*/
    ) override
    {
        std::abort();
    }
};

/** @brief Mixer spy that aborts if non-zero peak sampling is ever requested. */
class SpyVolumeMixer final : public vmx::VolumeMixer
{
  public:
    void seed()
    {
        addDevice("d1", std::make_shared<SpyAudioDevice>());
    }

  protected:
    void setPeakSamplingPeriod(
        std::chrono::milliseconds period
    ) override
    {
        if (period.count() != 0)
        {
            std::abort();
        }
    }
};

struct ClientRx
{
    vmxDeckFrameDecoder_t         decoder{};
    std::vector<vmxDeckMessage_t> replies;

    ClientRx()
    {
        vmxDeckFrameDecoderInit(&decoder);
    }

    void onBytes(
        std::span<const uint8_t> data
    )
    {
        vmxDeckFrameDecoderFeed(
            &decoder, data.data(), data.size(),
            [](const uint8_t *pPkt, size_t pktLen, void *pUser)
            {
                auto            *pSelf = static_cast<ClientRx *>(pUser);
                vmxDeckMessage_t msg{};
                if (vmxDeckDecodePacket(pPkt, pktLen, &msg) !=
                    VMXDECK_STATUS_OK)
                {
                    std::abort();
                }
                pSelf->replies.push_back(msg);
            },
            this
        );
    }
};

struct LockedOracle
{
    uint32_t                              maxAuthFailures = 1U;
    std::chrono::seconds                  authTimeout{0};
    bool                                  bLinkUp        = false;
    bool                                  bTimedOut      = false;
    bool                                  bDecoderClean  = true;
    uint32_t                              failuresOnLink = 0U;
    std::chrono::steady_clock::time_point linkUpAt;
    uint32_t                              rejectedOnLink = 0U;

    void onStatus(
        const ServerSessionStatus            &status,
        std::chrono::steady_clock::time_point current
    )
    {
        switch (status.kind)
        {
            case SessionStatusKind::LinkUp:
                bLinkUp        = true;
                bTimedOut      = false;
                bDecoderClean  = true;
                failuresOnLink = 0U;
                linkUpAt       = current;
                rejectedOnLink = 0U;
                break;
            case SessionStatusKind::LinkDown:
                bLinkUp       = false;
                bDecoderClean = true;
                break;
            case SessionStatusKind::Rejected: ++rejectedOnLink; break;
            case SessionStatusKind::Authenticated:
            case SessionStatusKind::SessionOpened: std::abort();
            default: break;
        }
    }

    void checkRejection() const
    {
        const bool bShouldReject =
            (failuresOnLink >= maxAuthFailures) || bTimedOut;
        if (rejectedOnLink != (bShouldReject ? 1U : 0U))
        {
            std::abort();
        }
    }
};

void
verifyLockedReplies
(
    std::vector<vmxDeckMessage_t> &replies,
    bool                           bExpectExact,
    uint8_t                        sentType,
    uint8_t                        sentSeq
)
{
    for (const auto &r : replies)
    {
        if (r.header.msgType == VMXDECK_MSG_AUTH_RESULT)
        {
            if (r.body.authResult.status != VMXDECK_STATUS_ERR_UNAUTHORIZED)
            {
                std::abort();
            }
            for (const uint8_t b : r.body.authResult.token)
            {
                if (b != 0U)
                {
                    std::abort();
                }
            }
        }
        else if (r.header.msgType != VMXDECK_MSG_NACK)
        {
            std::abort();
        }
    }

    if (bExpectExact)
    {
        if ((sentType == VMXDECK_MSG_AUTH) || (sentType == VMXDECK_MSG_PAIR))
        {
            if ((replies.size() != 1U) ||
                (replies[0].header.msgType != VMXDECK_MSG_AUTH_RESULT) ||
                (replies[0].body.authResult.status !=
                 VMXDECK_STATUS_ERR_UNAUTHORIZED))
            {
                std::abort();
            }
        }
        else if (sentType == VMXDECK_MSG_PAIR_REQUEST)
        {
            if (!replies.empty())
            {
                std::abort();
            }
        }
        else
        {
            if ((replies.size() != 1U) ||
                (replies[0].header.msgType != VMXDECK_MSG_NACK) ||
                (replies[0].body.ack.refSeq != sentSeq) ||
                (replies[0].body.ack.refMsgType != sentType) ||
                (replies[0].body.ack.status != VMXDECK_STATUS_ERR_UNAUTHORIZED))
            {
                std::abort();
            }
        }
    }
    replies.clear();
}

void
sendLockedMessage
(
    FuzzedDataProvider  &fdp,
    InMemoryTransport   &clientTransport,
    ClientRx            &rx,
    LockedOracle        &oracle,
    uint8_t             &seq,
    uint32_t             activeCode,
    const AccessToken   &validToken,
    std::chrono::seconds stepSeconds
)
{
    (void)stepSeconds;
    auto msg           = vmxdeck::fuzz::buildFuzzedMessage(fdp, true);
    msg.header.version = VMXDECK_PROTOCOL_VERSION;
    msg.header.seq     = seq++;

    // Never present a valid token or code.
    if ((msg.header.msgType == VMXDECK_MSG_AUTH) &&
        (std::memcmp(
             msg.body.auth.token, validToken.data(), VMXDECK_TOKEN_SIZE
         ) == 0))
    {
        msg.body.auth.token[0] ^= 0x01U;
    }
    if ((msg.header.msgType == VMXDECK_MSG_PAIR) &&
        (msg.body.pair.code == activeCode))
    {
        msg.body.pair.code = (activeCode + 1U) % 1000000U;
    }

    std::array<uint8_t, VMXDECK_MAX_ENCODED_FRAME_SIZE> frame{};
    size_t                                              frameLen = 0U;
    if (vmxDeckEncodeMessage(&msg, frame.data(), frame.size(), &frameLen) !=
        VMXDECK_STATUS_OK)
    {
        return;
    }

    std::vector<uint8_t> wire(
        frame.begin(), frame.begin() + static_cast<std::ptrdiff_t>(frameLen)
    );
    const bool bDamaged =
        (fdp.ConsumeIntegralInRange<uint8_t>(0U, 7U) == 0U) && !wire.empty();
    if (bDamaged)
    {
        const auto idx =
            fdp.ConsumeIntegralInRange<size_t>(0U, wire.size() - 1U);
        wire[idx] ^= fdp.ConsumeIntegralInRange<uint8_t>(1U, 0xFFU);
    }

    const bool bWasConnected = clientTransport.isConnected();
    const bool bExpectExact =
        bWasConnected && !bDamaged && oracle.bDecoderClean;
    if (bExpectExact && oracle.bLinkUp &&
        ((msg.header.msgType == VMXDECK_MSG_AUTH) ||
         (msg.header.msgType == VMXDECK_MSG_PAIR)))
    {
        ++oracle.failuresOnLink;
    }
    (void)clientTransport.send(wire);
    if (!bExpectExact)
    {
        for (const auto &r : rx.replies)
        {
            if (r.header.msgType == VMXDECK_MSG_AUTH_RESULT)
            {
                ++oracle.failuresOnLink;
            }
        }
    }
    oracle.bDecoderClean =
        !wire.empty() && (wire.back() == VMXDECK_FRAME_DELIMITER);
    verifyLockedReplies(
        rx.replies, bExpectExact, msg.header.msgType, msg.header.seq
    );
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput // NOLINT(readability-identifier-naming)
    (
        const uint8_t *pData,
        size_t         size
    )
{
    FuzzedDataProvider fdp(pData, size);

    const auto pMixer = std::make_shared<SpyVolumeMixer>();
    pMixer->seed();

    std::chrono::steady_clock::time_point now(1000s);
    std::chrono::system_clock::time_point sysNow(
        std::chrono::seconds(1700000000)
    );

    const auto pStore = std::make_shared<PairingStore>(
        "vmxdeck-fuzz-df04", std::filesystem::path{},
        [&sysNow] { return sysNow; }
    );
    const auto activePair = pStore->beginPairing();
    const auto validPair  = pStore->approve("Existing");
    if (!activePair || !validPair)
    {
        std::abort();
    }

    LockedOracle oracle;
    oracle.maxAuthFailures = fdp.ConsumeIntegralInRange<uint32_t>(1U, 8U);
    oracle.authTimeout =
        std::chrono::seconds(fdp.ConsumeIntegralInRange<uint32_t>(0U, 240U));

    auto [pServerTransport, pClientTransport] = InMemoryTransport::createPair();
    pServerTransport->setMaxReceiveChunkSize(
        fdp.ConsumeIntegralInRange<size_t>(0U, 32U)
    );

    ClientRx rx;
    pClientTransport->setCallbacks(
        embr::link::TransportCallbacks{
            .onConnected     = [] {},
            .onDisconnected  = [](const std::string &) {},
            .onBytesReceived = [&rx](std::span<const uint8_t> data)
            { rx.onBytes(data); },
        }
    );

    ServerSessionConfig cfg;
    cfg.bRequireAuth    = true;
    cfg.pPairing        = pStore;
    cfg.maxAuthFailures = oracle.maxAuthFailures;
    cfg.authTimeout     = oracle.authTimeout;
    cfg.clock           = [&now]
    {
        return now;
    };
    cfg.bManualHousekeeping = true;
    cfg.statusCallback      = [&oracle, &now](const ServerSessionStatus &st)
    {
        oracle.onStatus(st, now);
    };

    ServerSession session(
        pServerTransport, std::make_shared<VmxBridge>(pMixer), cfg
    );
    if (!session.start() || !pClientTransport->start())
    {
        std::abort();
    }
    oracle.checkRejection();

    uint8_t    seq = 1U;
    const auto ops = fdp.ConsumeIntegralInRange<size_t>(1U, 36U);
    for (size_t i = 0U; (i < ops) && (fdp.remaining_bytes() > 0U); ++i)
    {
        const auto op = fdp.ConsumeIntegralInRange<uint8_t>(0U, 3U);
        if (op <= 1U)
        {
            sendLockedMessage(
                fdp, *pClientTransport, rx, oracle, seq, activePair->code,
                validPair->token, 0s
            );
        }
        else if (op == 2U)
        {
            const auto secs = std::chrono::seconds(
                fdp.ConsumeIntegralInRange<uint32_t>(0U, 60U)
            );
            now    += secs;
            sysNow += secs;
            if (oracle.bLinkUp && (oracle.authTimeout.count() > 0) &&
                ((now - oracle.linkUpAt) > oracle.authTimeout))
            {
                oracle.bTimedOut = true;
            }
            session.runHousekeeping();
            verifyLockedReplies(rx.replies, false, 0U, 0U);
        }
        else
        {
            if (pClientTransport->isConnected())
            {
                pClientTransport->disconnect("fuzz drop");
            }
            else
            {
                pClientTransport->connect();
            }
            verifyLockedReplies(rx.replies, false, 0U, 0U);
        }

        if (session.isSessionConnected() || (session.sessionEpoch() != 0U))
        {
            std::abort();
        }
        oracle.checkRejection();
    }

    session.stop();
    pClientTransport->stop();
    return 0;
}
