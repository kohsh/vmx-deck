/**
 * @file df05_session_open.cpp
 * @brief DF-05 fuzzer: paired `ServerSession` + `VmxBridge` on
 *        `vmx::mock::FakeVolumeMixer` with a model of mixer state and replies.
 */

/* ==== Application Includes ================================================ */
#include "MixerFuzzSupport.h"
#include "WireFuzzSupport.h"

/* ==== Library Includes ==================================================== */
#include <embr/link/pairing/PairingStore.h>
#include <embr/link/transport/InMemoryTransport.h>
#include <fuzzer/FuzzedDataProvider.h>
#include <vmx/mock/FakeVolumeMixer.h>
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
#include <map>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace
{

using namespace std::chrono_literals;
using embr::link::InMemoryTransport;
using embr::link::PairingStore;
using vmx::mock::FakeAudioDevice;
using vmx::mock::FakeAudioSession;
using vmx::mock::FakeVolumeMixer;
using vmxdeck::fuzz::DispatcherFence;
using vmxdeck::server::ServerSession;
using vmxdeck::server::ServerSessionConfig;
using vmxdeck::server::VmxBridge;

struct ClientRx
{
    vmxDeckFrameDecoder_t         decoder{};
    std::vector<vmxDeckMessage_t> messages;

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
                pSelf->messages.push_back(msg);
            },
            this
        );
    }
};

struct MixerState
{
    struct Val
    {
        float vol    = 0.0F;
        bool  bMuted = false;
    };

    std::map<std::string, Val> devs;
    std::map<std::string, Val> sess;
};

/** @brief What the fakes accept: more than any client may ask for. */
constexpr float kLoudest = 2.0F;

struct World
{
    /** @brief What clients may set, as the session is configured. */
    vmxDeckUq115_t volumeLimit = VMXDECK_UQ1_15_ONE;
    /** @brief The client's last hello said it takes volumes above 100 %. */
    bool bTakesLoudVolumes = false;

    std::shared_ptr<FakeVolumeMixer>                         pMixer;
    std::map<std::string, std::shared_ptr<FakeAudioDevice>>  devs;
    std::map<std::string, std::shared_ptr<FakeAudioSession>> sess;
    std::map<std::string, std::string>                       sessOwner;
    std::vector<uint16_t>                                    liveDevHandles;
    std::vector<uint16_t>                                    liveSessHandles;
    std::vector<uint16_t>                                    staleHandles;

    [[nodiscard]] MixerState capture() const
    {
        MixerState st;
        for (const auto &[id, pDev] : devs)
        {
            st.devs[id] = {.vol = pDev->getVolume(), .bMuted = pDev->isMuted()};
        }
        for (const auto &[id, pSess] : sess)
        {
            st.sess[id] = {
                .vol    = pSess->getVolume(),
                .bMuted = pSess->isMuted(),
            };
        }
        return st;
    }

    void checkAllVolumesInRange() const
    {
        for (const auto &[id, pDev] : devs)
        {
            const float v = pDev->getVolume();
            if (!(v >= 0.0F) || !(v <= kLoudest))
            {
                std::abort();
            }
        }
        for (const auto &[id, pSess] : sess)
        {
            const float v = pSess->getVolume();
            if (!(v >= 0.0F) || !(v <= kLoudest))
            {
                std::abort();
            }
        }
    }

    /** @brief A client that didn't say so never gets more than 100 %, and the
     *         server offers more exactly when it is configured to. */
    void checkVolumeForClient(
        const vmxDeckMessage_t &m
    ) const
    {
        uint16_t volume = 0U;
        switch (m.header.msgType)
        {
            case VMXDECK_MSG_DEVICE_ADDED:
                volume = m.body.deviceAdded.volume;
                break;
            case VMXDECK_MSG_DEVICE_UPDATED:
                volume = m.body.deviceUpdated.volume;
                break;
            case VMXDECK_MSG_SESSION_ADDED:
                volume = m.body.sessionAdded.volume;
                break;
            case VMXDECK_MSG_SESSION_UPDATED:
                volume = m.body.sessionUpdated.volume;
                break;
            case VMXDECK_MSG_SERVER_HELLO:
                if (((m.body.serverHello.capabilities &
                      VMXDECK_SERVER_CAP_VOLUME_ABOVE_ONE) != 0U) !=
                    (volumeLimit > VMXDECK_UQ1_15_ONE))
                {
                    std::abort();
                }
                break;
            default: break;
        }
        if (!bTakesLoudVolumes && (volume > VMXDECK_UQ1_15_ONE))
        {
            std::abort();
        }
    }

    void ingestHandles(
        const std::vector<vmxDeckMessage_t> &msgs
    )
    {
        for (const auto &m : msgs)
        {
            checkVolumeForClient(m);
            if (m.header.msgType == VMXDECK_MSG_SNAPSHOT_BEGIN)
            {
                liveDevHandles.clear();
                liveSessHandles.clear();
            }
            else if (m.header.msgType == VMXDECK_MSG_DEVICE_ADDED)
            {
                liveDevHandles.push_back(m.body.deviceAdded.deviceHandle);
            }
            else if (m.header.msgType == VMXDECK_MSG_DEVICE_REMOVED)
            {
                staleHandles.push_back(m.body.deviceRemoved.deviceHandle);
                std::erase(liveDevHandles, m.body.deviceRemoved.deviceHandle);
            }
            else if (m.header.msgType == VMXDECK_MSG_SESSION_ADDED)
            {
                liveSessHandles.push_back(m.body.sessionAdded.sessionHandle);
            }
            else if (m.header.msgType == VMXDECK_MSG_SESSION_REMOVED)
            {
                staleHandles.push_back(m.body.sessionRemoved.sessionHandle);
                std::erase(
                    liveSessHandles, m.body.sessionRemoved.sessionHandle
                );
            }
        }
    }
};

void
sendFrame
(
    InMemoryTransport      &tx,
    const vmxDeckMessage_t &msg
)
{
    std::array<uint8_t, VMXDECK_MAX_ENCODED_FRAME_SIZE> frame{};
    size_t                                              frameLen = 0U;
    if (vmxDeckEncodeMessage(&msg, frame.data(), frame.size(), &frameLen) !=
        VMXDECK_STATUS_OK)
    {
        std::abort();
    }
    (void)tx.send(std::span<const uint8_t>(frame.data(), frameLen));
}

uint16_t
pickHandle
(
    FuzzedDataProvider &fdp,
    const World        &w,
    bool                bPreferDev
)
{
    const auto mode = fdp.ConsumeIntegralInRange<uint8_t>(0U, 2U);
    if (mode == 0U)
    {
        const auto &vec = bPreferDev ? w.liveDevHandles : w.liveSessHandles;
        if (!vec.empty())
        {
            return vec[fdp.ConsumeIntegralInRange<size_t>(0U, vec.size() - 1U)];
        }
    }
    else if ((mode == 1U) && !w.staleHandles.empty())
    {
        return w.staleHandles[fdp.ConsumeIntegralInRange<size_t>(
            0U, w.staleHandles.size() - 1U
        )];
    }
    return fdp.ConsumeIntegral<uint16_t>();
}

/** @brief True if @p val is what @p cmd asked for. VMX leaves a volume alone
 *         that is within 0.0001 of the new one: 4 steps on the wire. */
bool
hasCommandedValue
(
    const vmxDeckMessage_t &cmd,
    const MixerState::Val  &val
)
{
    const bool bMuteCmd = (cmd.header.msgType == VMXDECK_MSG_SET_DEVICE_MUTE) ||
                          (cmd.header.msgType == VMXDECK_MSG_SET_SESSION_MUTE);
    if (bMuteCmd)
    {
        return val.bMuted == (cmd.body.setMute.bIsMuted != 0U);
    }
    const int step = static_cast<int>(vmxDeckVolumeFromFloat(val.vol)) -
                     static_cast<int>(cmd.body.setVolume.volume);
    return (step >= -4) && (step <= 4);
}

/** @brief The devices, or the sessions, must hold what an accepted @p cmd
 *         asked for; a refused one must change nothing. */
void
verifyCommandedValue
(
    const vmxDeckMessage_t                       &cmd,
    bool                                          bAccepted,
    const std::map<std::string, MixerState::Val> &before,
    const std::map<std::string, MixerState::Val> &after
)
{
    const bool bMuteCmd = (cmd.header.msgType == VMXDECK_MSG_SET_DEVICE_MUTE) ||
                          (cmd.header.msgType == VMXDECK_MSG_SET_SESSION_MUTE);
    bool       bHeldByAny = false;
    for (const auto &[id, now] : after)
    {
        const auto &was = before.at(id);
        bHeldByAny      = bHeldByAny || hasCommandedValue(cmd, now);
        if ((now.vol == was.vol) && (now.bMuted == was.bMuted))
        {
            continue;
        }
        const bool bOtherChanged =
            bMuteCmd ? (now.vol != was.vol) : (now.bMuted != was.bMuted);
        if (!bAccepted || bOtherChanged || !hasCommandedValue(cmd, now))
        {
            std::abort();
        }
    }
    if (bAccepted && !bHeldByAny)
    {
        std::abort();
    }
}

/** @brief True if the session accepted @p cmd. It must answer it exactly once. */
bool
wasAccepted
(
    const vmxDeckMessage_t &cmd,
    const ClientRx         &rx
)
{
    size_t answers   = 0U;
    bool   bAccepted = false;
    for (const auto &m : rx.messages)
    {
        if ((m.header.msgType != VMXDECK_MSG_ACK) &&
            (m.header.msgType != VMXDECK_MSG_NACK))
        {
            continue;
        }
        if ((m.body.ack.refSeq != cmd.header.seq) ||
            (m.body.ack.refMsgType != cmd.header.msgType))
        {
            std::abort();
        }
        bAccepted = m.header.msgType == VMXDECK_MSG_ACK;
        ++answers;
    }
    if (answers != 1U)
    {
        std::abort();
    }
    return bAccepted;
}

void
verifyCommandDelta
(
    const vmxDeckMessage_t &cmd,
    bool                    bWasSessionOpen,
    const ClientRx         &rx,
    const MixerState       &before,
    const MixerState       &after
)
{
    const bool bAccepted = bWasSessionOpen && wasAccepted(cmd, rx);

    size_t changedDevs = 0U;
    size_t changedSess = 0U;
    for (const auto &[id, val] : before.devs)
    {
        const auto &a = after.devs.at(id);
        if ((a.vol != val.vol) || (a.bMuted != val.bMuted))
        {
            ++changedDevs;
        }
    }
    for (const auto &[id, val] : before.sess)
    {
        const auto &a = after.sess.at(id);
        if ((a.vol != val.vol) || (a.bMuted != val.bMuted))
        {
            ++changedSess;
        }
    }
    if ((changedDevs + changedSess) > 1U)
    {
        std::abort();
    }
    if ((cmd.header.msgType == VMXDECK_MSG_SET_PEAK_PERIOD) &&
        ((changedDevs + changedSess) != 0U))
    {
        std::abort();
    }
    if (((cmd.header.msgType == VMXDECK_MSG_SET_DEVICE_VOLUME) ||
         (cmd.header.msgType == VMXDECK_MSG_SET_DEVICE_MUTE)) &&
        (changedSess != 0U))
    {
        std::abort();
    }
    if (((cmd.header.msgType == VMXDECK_MSG_SET_SESSION_VOLUME) ||
         (cmd.header.msgType == VMXDECK_MSG_SET_SESSION_MUTE)) &&
        (changedDevs != 0U))
    {
        std::abort();
    }
    if (cmd.header.msgType != VMXDECK_MSG_SET_PEAK_PERIOD)
    {
        const bool bDevice =
            (cmd.header.msgType == VMXDECK_MSG_SET_DEVICE_VOLUME) ||
            (cmd.header.msgType == VMXDECK_MSG_SET_DEVICE_MUTE);
        verifyCommandedValue(
            cmd, bAccepted, bDevice ? before.devs : before.sess,
            bDevice ? after.devs : after.sess
        );
    }
}

void
sendCommandAndCheck
(
    FuzzedDataProvider &fdp,
    InMemoryTransport  &tx,
    ServerSession      &session,
    ClientRx           &rx,
    World              &w,
    DispatcherFence    &fence,
    uint8_t            &seq
)
{
    const std::array<uint8_t, 5U> cmdTypes = {
        VMXDECK_MSG_SET_DEVICE_VOLUME,  VMXDECK_MSG_SET_DEVICE_MUTE,
        VMXDECK_MSG_SET_SESSION_VOLUME, VMXDECK_MSG_SET_SESSION_MUTE,
        VMXDECK_MSG_SET_PEAK_PERIOD,
    };
    vmxDeckMessage_t cmd{};
    cmd.header.version = VMXDECK_PROTOCOL_VERSION;
    cmd.header.msgType = cmdTypes[fdp.ConsumeIntegralInRange<size_t>(0U, 4U)];
    cmd.header.seq     = seq++;

    const bool bDevCmd =
        (cmd.header.msgType == VMXDECK_MSG_SET_DEVICE_VOLUME) ||
        (cmd.header.msgType == VMXDECK_MSG_SET_DEVICE_MUTE);
    if ((cmd.header.msgType == VMXDECK_MSG_SET_DEVICE_VOLUME) ||
        (cmd.header.msgType == VMXDECK_MSG_SET_SESSION_VOLUME))
    {
        cmd.body.setVolume.handle = pickHandle(fdp, w, bDevCmd);
        cmd.body.setVolume.volume =
            fdp.ConsumeBool()
                ? fdp.ConsumeIntegral<uint16_t>()
                : fdp.ConsumeIntegralInRange<uint16_t>(0U, VMXDECK_UQ1_15_ONE);
    }
    else if ((cmd.header.msgType == VMXDECK_MSG_SET_DEVICE_MUTE) ||
             (cmd.header.msgType == VMXDECK_MSG_SET_SESSION_MUTE))
    {
        cmd.body.setMute.handle   = pickHandle(fdp, w, bDevCmd);
        cmd.body.setMute.bIsMuted = fdp.ConsumeBool() ? 1U : 0U;
    }
    else
    {
        cmd.body.setPeakPeriod.periodMs = fdp.ConsumeIntegral<uint16_t>();
    }

    const bool bWasSessionOpen =
        tx.isConnected() && session.isSessionConnected();
    const MixerState before = w.capture();
    rx.messages.clear();

    sendFrame(tx, cmd);
    fence.flush();
    w.ingestHandles(rx.messages);

    const MixerState after = w.capture();
    w.checkAllVolumesInRange();
    if ((cmd.header.msgType == VMXDECK_MSG_SET_DEVICE_VOLUME) ||
        (cmd.header.msgType == VMXDECK_MSG_SET_SESSION_VOLUME))
    {
        cmd.body.setVolume.volume = // What the server must have made of it
            std::min(cmd.body.setVolume.volume, w.volumeLimit);
    }
    verifyCommandDelta(cmd, bWasSessionOpen, rx, before, after);
}

void
mutateMixer
(
    FuzzedDataProvider &fdp,
    World              &w,
    uint32_t           &nextId
)
{
    const auto op = fdp.ConsumeIntegralInRange<uint8_t>(0U, 5U);
    if ((op == 0U) && (w.devs.size() < 4U))
    {
        const std::string id = "d" + std::to_string(++nextId);
        const float       vol =
            static_cast<float>(fdp.ConsumeIntegralInRange<uint16_t>(0U, 190U)) /
            100.0F;
        const auto pDev = std::make_shared<FakeAudioDevice>(
            id, fdp.ConsumeBool(), vol, fdp.ConsumeBool(), kLoudest
        );
        w.devs[id] = pDev;
        w.pMixer->addFakeDevice(id, pDev);
    }
    else if ((op == 1U) && !w.devs.empty())
    {
        const auto idx =
            fdp.ConsumeIntegralInRange<size_t>(0U, w.devs.size() - 1U);
        const auto it =
            std::next(w.devs.begin(), static_cast<std::ptrdiff_t>(idx));
        const std::string devId = it->first;
        for (auto sit = w.sessOwner.begin(); sit != w.sessOwner.end();)
        {
            if (sit->second == devId)
            {
                w.sess.erase(sit->first);
                sit = w.sessOwner.erase(sit);
            }
            else
            {
                ++sit;
            }
        }
        w.pMixer->removeFakeDevice(devId);
        w.devs.erase(it);
    }
    else if ((op == 2U) && !w.devs.empty() && (w.sess.size() < 6U))
    {
        const auto idx =
            fdp.ConsumeIntegralInRange<size_t>(0U, w.devs.size() - 1U);
        const auto it =
            std::next(w.devs.begin(), static_cast<std::ptrdiff_t>(idx));
        const std::string sid = "s" + std::to_string(++nextId);
        const auto        cap =
            fdp.ConsumeBool()
                ? vmx::AudioSession::ControlCapability::Full
                : vmx::AudioSession::ControlCapability::Unsupported;
        const auto pSess = std::make_shared<FakeAudioSession>(
            sid, nextId, 0.5F, false, cap, kLoudest
        );
        w.sess[sid]      = pSess;
        w.sessOwner[sid] = it->first;
        it->second->addFakeSession(sid, pSess);
    }
    else if ((op == 3U) && !w.sess.empty())
    {
        const auto idx =
            fdp.ConsumeIntegralInRange<size_t>(0U, w.sess.size() - 1U);
        const auto it =
            std::next(w.sess.begin(), static_cast<std::ptrdiff_t>(idx));
        const std::string sid   = it->first;
        const std::string devId = w.sessOwner.at(sid);
        w.devs.at(devId)->removeFakeSession(sid);
        w.sessOwner.erase(sid);
        w.sess.erase(it);
    }
    else if ((op == 4U) && !w.devs.empty())
    {
        const auto idx =
            fdp.ConsumeIntegralInRange<size_t>(0U, w.devs.size() - 1U);
        const auto it =
            std::next(w.devs.begin(), static_cast<std::ptrdiff_t>(idx));
        it->second->setFailBackend(fdp.ConsumeBool());
        it->second->emitPeak(0.4F);
    }
    else if (!w.sess.empty())
    {
        const auto idx =
            fdp.ConsumeIntegralInRange<size_t>(0U, w.sess.size() - 1U);
        const auto it =
            std::next(w.sess.begin(), static_cast<std::ptrdiff_t>(idx));
        it->second->setFailBackend(fdp.ConsumeBool());
        it->second->emitPeak(0.6F);
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput // NOLINT(readability-identifier-naming)
    (
        const uint8_t *pData,
        size_t         size
    )
{
    FuzzedDataProvider fdp(pData, size);
    DispatcherFence    fence;

    World      w;
    const bool bLoudMixer = fdp.ConsumeBool();
    const bool bLoudHost  = fdp.ConsumeBool();
    w.pMixer      = std::make_shared<FakeVolumeMixer>(bLoudMixer ? 1.5F : 1.0F);
    w.volumeLimit = (bLoudMixer && bLoudHost) ? VMXDECK_VOLUME_LIMIT_ABOVE_ONE
                                              : VMXDECK_UQ1_15_ONE;
    w.bTakesLoudVolumes = fdp.ConsumeBool();
    const auto pDev1    = std::make_shared<FakeAudioDevice>(
        "Speakers", true, 0.5F, false, kLoudest
    );
    const auto pS1 = std::make_shared<FakeAudioSession>(
        "Music", 100U, 0.5F, false, vmx::AudioSession::ControlCapability::Full,
        kLoudest
    );
    pDev1->addFakeSession("s1", pS1);
    w.pMixer->addFakeDevice("d1", pDev1);
    w.devs["d1"]      = pDev1;
    w.sess["s1"]      = pS1;
    w.sessOwner["s1"] = "d1";
    fence.flush();

    std::chrono::steady_clock::time_point now(1000s);
    const auto pStore = std::make_shared<PairingStore>("vmxdeck-fuzz-df05");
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
    cfg.defaultPeakPeriod = 50ms;
    cfg.heartbeatTimeout  = 3000ms;
    cfg.maxVolume         = bLoudHost ? 1.5F : 1.0F;
    cfg.bRequireAuth      = true;
    cfg.pPairing          = pStore;
    cfg.clock             = [&now]
    {
        return now;
    };
    cfg.bManualHousekeeping = true;

    ServerSession session(
        pServerTransport, std::make_shared<VmxBridge>(w.pMixer), cfg
    );
    if (!session.start() || !pClientTransport->start())
    {
        std::abort();
    }

    // Pair and open the session.
    uint8_t    seq  = 1U;
    const auto code = pStore->beginPairing();
    if (!code)
    {
        std::abort();
    }
    {
        vmxDeckMessage_t pair{};
        pair.header.version = VMXDECK_PROTOCOL_VERSION;
        pair.header.msgType = VMXDECK_MSG_PAIR;
        pair.header.seq     = seq++;
        pair.body.pair.code = code->code;
        vmxDeckCopyName(
            pair.body.pair.name, &pair.body.pair.nameLen, "Deck", 4U
        );
        sendFrame(*pClientTransport, pair);
    }
    {
        vmxDeckMessage_t hello{};
        hello.header.version                = VMXDECK_PROTOCOL_VERSION;
        hello.header.msgType                = VMXDECK_MSG_CLIENT_HELLO;
        hello.header.seq                    = seq++;
        hello.body.clientHello.maxFrameSize = VMXDECK_MAX_ENCODED_FRAME_SIZE;
        hello.body.clientHello.capabilities =
            w.bTakesLoudVolumes ? VMXDECK_CLIENT_CAP_VOLUME_ABOVE_ONE : 0U;
        sendFrame(*pClientTransport, hello);
    }
    fence.flush();
    w.ingestHandles(rx.messages);
    rx.messages.clear();

    uint32_t   nextId = 1U;
    const auto ops    = fdp.ConsumeIntegralInRange<size_t>(1U, 30U);
    for (size_t i = 0U; (i < ops) && (fdp.remaining_bytes() > 0U); ++i)
    {
        const auto op = fdp.ConsumeIntegralInRange<uint8_t>(0U, 5U);
        if (op <= 1U)
        {
            sendCommandAndCheck(
                fdp, *pClientTransport, session, rx, w, fence, seq
            );
            rx.messages.clear();
        }
        else if (op == 2U)
        {
            vmxDeckMessage_t msg{};
            msg.header.version = VMXDECK_PROTOCOL_VERSION;
            msg.header.seq     = seq++;
            if (fdp.ConsumeBool())
            {
                msg.header.msgType = VMXDECK_MSG_CLIENT_HELLO;
                msg.body.clientHello.maxFrameSize =
                    VMXDECK_MAX_ENCODED_FRAME_SIZE;
                msg.body.clientHello.requestedPeakPeriodMs =
                    fdp.ConsumeIntegral<uint16_t>();
                w.bTakesLoudVolumes = fdp.ConsumeBool();
                msg.body.clientHello.capabilities =
                    w.bTakesLoudVolumes ? VMXDECK_CLIENT_CAP_VOLUME_ABOVE_ONE
                                        : 0U;
            }
            else
            {
                msg.header.msgType = VMXDECK_MSG_REQUEST_SNAPSHOT;
            }
            sendFrame(*pClientTransport, msg);
            fence.flush();
            w.ingestHandles(rx.messages);
            rx.messages.clear();
        }
        else if (op == 3U)
        {
            mutateMixer(fdp, w, nextId);
            fence.flush();
            w.ingestHandles(rx.messages);
            rx.messages.clear();
        }
        else if (op == 4U)
        {
            now += std::chrono::milliseconds(
                fdp.ConsumeIntegralInRange<uint32_t>(0U, 4000U)
            );
            session.runHousekeeping();
            w.ingestHandles(rx.messages);
            rx.messages.clear();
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
                const auto reCode = pStore->beginPairing();
                if (reCode)
                {
                    vmxDeckMessage_t pair{};
                    pair.header.version = VMXDECK_PROTOCOL_VERSION;
                    pair.header.msgType = VMXDECK_MSG_PAIR;
                    pair.header.seq     = seq++;
                    pair.body.pair.code = reCode->code;
                    vmxDeckCopyName(
                        pair.body.pair.name, &pair.body.pair.nameLen, "Deck", 4U
                    );
                    sendFrame(*pClientTransport, pair);
                }
            }
            rx.messages.clear();
        }
    }

    session.stop();
    pClientTransport->stop();
    return 0;
}
