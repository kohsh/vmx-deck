/**
 * @file df14_convergence.cpp
 * @brief DF-14 fuzzer: real `ServerSession` + `VmxBridge` against real
 *        `vmxDeckClientProto_t` + `vmxDeckClientApp_t` with link drops,
 *        delays, chunking, mixer mutations, and knob input, checking exact
 *        state convergence once the link is quiet.
 */

/* ==== Application Includes ================================================ */
#include "MixerFuzzSupport.h"
#include "WireFuzzSupport.h"

/* ==== Library Includes ==================================================== */
#include <embr/link/transport/InMemoryTransport.h>
#include <fuzzer/FuzzedDataProvider.h>
#include <vmx/mock/FakeVolumeMixer.h>
#include <vmxdeck/client_core/client_app.h>
#include <vmxdeck/client_core/client_proto.h>
#include <vmxdeck/client_core/client_state.h>
#include <vmxdeck/server/ServerSession.h>
#include <vmxdeck/server/VmxBridge.h>
#include <vmxdeck/wire_protocol/codec.h>
#include <vmxdeck/wire_protocol/vmx_serial_if.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace
{

using namespace std::chrono_literals;
using embr::link::InMemoryTransport;
using embr::link::TransportCallbacks;
using vmx::mock::FakeAudioDevice;
using vmx::mock::FakeAudioSession;
using vmx::mock::FakeVolumeMixer;
using vmxdeck::fuzz::DispatcherFence;
using vmxdeck::server::ServerSession;
using vmxdeck::server::ServerSessionConfig;
using vmxdeck::server::VmxBridge;

struct World
{
    std::shared_ptr<FakeVolumeMixer>                         pMixer;
    std::map<std::string, std::shared_ptr<FakeAudioDevice>>  devs;
    std::map<std::string, std::shared_ptr<FakeAudioSession>> sess;
    std::map<std::string, std::string>                       sessOwner;
    uint32_t                                                 nextId = 0U;

    std::string addDevice(
        const std::string &tag,
        bool               bDefault,
        float              vol,
        bool               bMuted
    )
    {
        if (devs.size() >= VMXDECK_CLIENT_MAX_DEVICES)
        {
            return {};
        }
        const std::string id   = "d" + std::to_string(++nextId);
        const std::string name = id + "_" + tag;
        const auto        pDev = std::make_shared<FakeAudioDevice>(
            name, bDefault, vol, bMuted, 2.0F
        );
        devs[id] = pDev;
        pMixer->addFakeDevice(id, pDev);
        return id;
    }

    void addSession(
        const std::string                   &devId,
        const std::string                   &tag,
        float                                vol,
        bool                                 bMuted,
        vmx::AudioSession::ControlCapability cap
    )
    {
        if (sess.size() >= VMXDECK_CLIENT_MAX_SESSIONS)
        {
            return;
        }
        const uint32_t    pid   = ++nextId;
        const std::string sid   = "s" + std::to_string(pid);
        const std::string name  = sid + "_" + tag;
        const auto        pSess = std::make_shared<FakeAudioSession>(
            name, pid, vol, bMuted, cap, 2.0F
        );
        sess[sid]      = pSess;
        sessOwner[sid] = devId;
        devs.at(devId)->addFakeSession(sid, pSess);
    }

    void removeDevice(
        const std::string &devId
    )
    {
        for (auto it = sessOwner.begin(); it != sessOwner.end();)
        {
            if (it->second == devId)
            {
                sess.erase(it->first);
                it = sessOwner.erase(it);
            }
            else
            {
                ++it;
            }
        }
        pMixer->removeFakeDevice(devId);
        devs.erase(devId);
    }

    void removeSession(
        const std::string &sid
    )
    {
        const std::string devId = sessOwner.at(sid);
        devs.at(devId)->removeFakeSession(sid);
        sessOwner.erase(sid);
        sess.erase(sid);
    }
};

struct LinkQueues
{
    std::mutex           mtx;
    std::vector<uint8_t> srvToCli;
    std::vector<uint8_t> cliToSrv;
};

std::string
normalizeWireName
(
    const std::string &raw
)
{
    std::array<char, VMXDECK_MAX_NAME_LEN + 1U> buf{};
    uint8_t                                     len = 0U;
    vmxDeckCopyName(buf.data(), &len, raw.data(), raw.size());
    return {buf.data(), len};
}

std::vector<uint8_t>
popChunk
(
    std::vector<uint8_t> &queue,
    size_t                maxBytes
)
{
    if (queue.empty() || (maxBytes == 0U))
    {
        return {};
    }
    const size_t         take = std::min(maxBytes, queue.size());
    std::vector<uint8_t> out(
        queue.begin(), queue.begin() + static_cast<std::ptrdiff_t>(take)
    );
    queue.erase(
        queue.begin(), queue.begin() + static_cast<std::ptrdiff_t>(take)
    );
    return out;
}

void
mutateMixer
(
    FuzzedDataProvider &fdp,
    World              &w
)
{
    const auto op = fdp.ConsumeIntegralInRange<uint8_t>(0U, 7U);
    if (op == 0U)
    {
        const float vol =
            static_cast<float>(fdp.ConsumeIntegralInRange<uint16_t>(0U, 190U)) /
            100.0F;
        (void)w.addDevice(
            fdp.ConsumeRandomLengthString(24U), fdp.ConsumeBool(), vol,
            fdp.ConsumeBool()
        );
    }
    else if ((op == 1U) && !w.devs.empty())
    {
        const auto idx =
            fdp.ConsumeIntegralInRange<size_t>(0U, w.devs.size() - 1U);
        const auto it =
            std::next(w.devs.begin(), static_cast<std::ptrdiff_t>(idx));
        w.removeDevice(it->first);
    }
    else if ((op == 2U) && !w.devs.empty())
    {
        const auto idx =
            fdp.ConsumeIntegralInRange<size_t>(0U, w.devs.size() - 1U);
        const auto it =
            std::next(w.devs.begin(), static_cast<std::ptrdiff_t>(idx));
        const float vol =
            static_cast<float>(fdp.ConsumeIntegralInRange<uint16_t>(0U, 190U)) /
            100.0F;
        const auto cap =
            fdp.ConsumeBool()
                ? vmx::AudioSession::ControlCapability::Full
                : vmx::AudioSession::ControlCapability::Unsupported;
        w.addSession(
            it->first, fdp.ConsumeRandomLengthString(24U), vol,
            fdp.ConsumeBool(), cap
        );
    }
    else if ((op == 3U) && !w.sess.empty())
    {
        const auto idx =
            fdp.ConsumeIntegralInRange<size_t>(0U, w.sess.size() - 1U);
        const auto it =
            std::next(w.sess.begin(), static_cast<std::ptrdiff_t>(idx));
        w.removeSession(it->first);
    }
    else if ((op == 4U) && !w.devs.empty())
    {
        const auto idx =
            fdp.ConsumeIntegralInRange<size_t>(0U, w.devs.size() - 1U);
        const auto it =
            std::next(w.devs.begin(), static_cast<std::ptrdiff_t>(idx));
        const float vol =
            static_cast<float>(fdp.ConsumeIntegralInRange<uint16_t>(0U, 190U)) /
            100.0F;
        it->second->emitVolume(vol);
        it->second->emitMute(fdp.ConsumeBool());
        it->second->emitDefault(fdp.ConsumeBool());
        it->second->emitPeak(vol);
    }
    else if ((op == 5U) && !w.sess.empty())
    {
        const auto idx =
            fdp.ConsumeIntegralInRange<size_t>(0U, w.sess.size() - 1U);
        const auto it =
            std::next(w.sess.begin(), static_cast<std::ptrdiff_t>(idx));
        const float vol =
            static_cast<float>(fdp.ConsumeIntegralInRange<uint16_t>(0U, 190U)) /
            100.0F;
        it->second->emitVolume(vol);
        it->second->emitMute(fdp.ConsumeBool());
        it->second->emitPeak(vol);
    }
    else if ((op == 6U) && !w.devs.empty())
    {
        // Overflow one Mixer List page / Fader Bank page with a session burst.
        const std::string devId = w.devs.begin()->first;
        for (size_t k = 0U; k < 6U; ++k)
        {
            w.addSession(
                devId, "burst", 0.5F, false,
                vmx::AudioSession::ControlCapability::Full
            );
        }
    }
    else if (!w.devs.empty())
    {
        const auto idx =
            fdp.ConsumeIntegralInRange<size_t>(0U, w.devs.size() - 1U);
        const auto it =
            std::next(w.devs.begin(), static_cast<std::ptrdiff_t>(idx));
        it->second->emitName(
            it->first + "_" + fdp.ConsumeRandomLengthString(20U)
        );
    }
}

const vmxDeckClientDevice_t *
findDeviceByName
(
    const vmxDeckClientState_t &state,
    const std::string          &expectedName
)
{
    const vmxDeckClientDevice_t *pMatch = nullptr;
    for (uint8_t i = 0U; i < state.deviceCount; ++i)
    {
        const auto &cd = state.devices[i];
        if (std::string(cd.name, cd.nameLen) == expectedName)
        {
            if (pMatch != nullptr)
            {
                std::abort();
            }
            pMatch = &cd;
        }
    }
    return pMatch;
}

const vmxDeckClientSession_t *
findSessionByPid
(
    const vmxDeckClientState_t &state,
    uint32_t                    pid
)
{
    const vmxDeckClientSession_t *pMatch = nullptr;
    for (uint8_t i = 0U; i < state.sessionCount; ++i)
    {
        const auto &cs = state.sessions[i];
        if (cs.processId == pid)
        {
            if (pMatch != nullptr)
            {
                std::abort();
            }
            pMatch = &cs;
        }
    }
    return pMatch;
}

void
assertDeckMatchesMixer
(
    const World                &w,
    const vmxDeckClientState_t &state,
    const vmxDeckClientProto_t &proto,
    const ServerSession        &session
)
{
    if (!session.isSessionConnected() ||
        (proto.linkState != VMXDECK_LINK_READY) ||
        (state.deviceCount != w.devs.size()) ||
        (state.sessionCount != w.sess.size()) ||
        (state.itemCount != (state.deviceCount + state.sessionCount)))
    {
        std::abort();
    }

    std::map<uint16_t, std::string> handleToDevId;
    for (const auto &[devId, pDev] : w.devs)
    {
        const auto *pCd =
            findDeviceByName(state, normalizeWireName(pDev->getName()));
        if (pCd == nullptr)
        {
            std::abort();
        }
        handleToDevId[pCd->handle] = devId;

        const uint16_t expectedVol = vmxDeckVolumeFromFloat(pDev->getVolume());
        const int32_t  diff        = static_cast<int32_t>(pCd->volume) -
                                     static_cast<int32_t>(expectedVol);
        if ((pCd->bIsDefault != (pDev->isDefault() ? 1U : 0U)) ||
            (pCd->bIsMuted != (pDev->isMuted() ? 1U : 0U)) || (diff < -4) ||
            (diff > 4))
        {
            std::abort();
        }
    }

    for (const auto &[sid, pSess] : w.sess)
    {
        const auto *pCs = findSessionByPid(state, pSess->getProcessId());
        if (pCs == nullptr)
        {
            std::abort();
        }
        const auto expectedCap = static_cast<uint8_t>(
            (pSess->getControlCapability() ==
             vmx::AudioSession::ControlCapability::Full)
                ? VMXDECK_CONTROL_FULL
                : VMXDECK_CONTROL_UNSUPPORTED
        );
        const auto     devIt  = handleToDevId.find(pCs->deviceHandle);
        const uint16_t expVol = vmxDeckVolumeFromFloat(pSess->getVolume());
        const int32_t  diff =
            static_cast<int32_t>(pCs->volume) - static_cast<int32_t>(expVol);
        if ((devIt == handleToDevId.end()) ||
            (devIt->second != w.sessOwner.at(sid)) ||
            (std::string(pCs->name, pCs->nameLen) !=
             normalizeWireName(pSess->getName())) ||
            (pCs->bIsMuted != (pSess->isMuted() ? 1U : 0U)) ||
            (pCs->controlCapability != expectedCap) || (diff < -4) ||
            (diff > 4))
        {
            std::abort();
        }
    }
}

struct ConvergenceCtx
{
    World                                 &w;
    DispatcherFence                       &fence;
    std::shared_ptr<InMemoryTransport>     pCliTransport;
    ServerSession                         &session;
    LinkQueues                            &queues;
    vmxDeckClientState_t                  &state;
    vmxDeckClientProto_t                  &proto;
    vmxDeckClientApp_t                    &app;
    std::chrono::steady_clock::time_point &steadyNow;
    uint32_t                              &clientNowMs;
};

void
stepConvergenceOp
(
    FuzzedDataProvider &fdp,
    ConvergenceCtx     &ctx
)
{
    const auto op = fdp.ConsumeIntegralInRange<uint8_t>(0U, 5U);
    if (op == 0U)
    {
        const auto cMax   = fdp.ConsumeIntegralInRange<size_t>(1U, 64U);
        const auto sMax   = fdp.ConsumeIntegralInRange<size_t>(1U, 64U);
        const auto cChunk = popChunk(ctx.queues.cliToSrv, cMax);
        if (!cChunk.empty() && ctx.pCliTransport->isConnected())
        {
            (void)ctx.pCliTransport->send(cChunk);
        }
        std::vector<uint8_t> sChunk;
        {
            const std::scoped_lock lock(ctx.queues.mtx);
            sChunk = popChunk(ctx.queues.srvToCli, sMax);
        }
        if (!sChunk.empty())
        {
            (void)vmxDeckClientProtoFeedBytes(
                &ctx.proto, sChunk.data(), sChunk.size(), ctx.clientNowMs
            );
        }
        return;
    }
    if (op == 1U)
    {
        const auto dt    = fdp.ConsumeIntegralInRange<uint32_t>(0U, 3500U);
        ctx.steadyNow   += std::chrono::milliseconds(dt);
        ctx.clientNowMs += dt;
        ctx.session.runHousekeeping();
        (void)vmxDeckClientProtoTick(&ctx.proto, ctx.clientNowMs);
        (void)vmxDeckClientStateTickPeaks(&ctx.state, dt);
        return;
    }
    if (op == 2U)
    {
        if (ctx.pCliTransport->isConnected())
        {
            ctx.pCliTransport->disconnect("fuzz drop");
            {
                const std::scoped_lock lock(ctx.queues.mtx);
                ctx.queues.srvToCli.clear();
            }
            ctx.queues.cliToSrv.clear();
            if (fdp.ConsumeBool())
            {
                (void)vmxDeckClientProtoNotifyLinkDown(
                    &ctx.proto, ctx.clientNowMs
                );
            }
        }
        else
        {
            ctx.pCliTransport->connect();
            if (fdp.ConsumeBool())
            {
                (void)vmxDeckClientProtoRequestHelloNow(
                    &ctx.proto, ctx.clientNowMs
                );
            }
        }
        return;
    }
    if (op == 3U)
    {
        mutateMixer(fdp, ctx.w);
        ctx.fence.flush();
        return;
    }
    if (op == 4U)
    {
        const vmxDeckInputEvent_t ev{
            .kind = static_cast<vmxDeckInputEventKind_t>(
                fdp.ConsumeIntegralInRange<uint8_t>(
                    1U, static_cast<uint8_t>(VMXDECK_INPUT_MODE_LONG_PRESS)
                )
            ),
            .delta = fdp.ConsumeIntegralInRange<int16_t>(-4, 4),
        };
        (void)vmxDeckClientAppHandleInput(
            &ctx.app, &ctx.proto, &ev, ctx.clientNowMs
        );
        return;
    }
    (void)vmxDeckClientProtoNotifyLinkDown(&ctx.proto, ctx.clientNowMs);
    (void)vmxDeckClientProtoRequestHelloNow(&ctx.proto, ctx.clientNowMs);
}

/** @brief The message types in one frame, delimiter included. */
std::vector<uint8_t>
messageTypes
(
    std::span<const uint8_t> frame
)
{
    vmxDeckFrameDecoder_t decoder{};
    vmxDeckFrameDecoderInit(&decoder);
    std::vector<uint8_t> types;
    vmxDeckFrameDecoderFeed(
        &decoder, frame.data(), frame.size(),
        [](const uint8_t *pPacket, size_t packetLen, void *pUserData)
        {
            vmxDeckMessage_t msg{};
            if (vmxDeckDecodePacket(pPacket, packetLen, &msg) ==
                VMXDECK_STATUS_OK)
            {
                static_cast<std::vector<uint8_t> *>(pUserData)->push_back(
                    msg.header.msgType
                );
            }
        },
        &types
    );
    return types;
}

/** @brief Takes the @p pick-th item out of the first snapshot in @p bytes, as a
 *         full receive buffer would. False if there is none. */
bool
loseSnapshotItem
(
    std::vector<uint8_t> &bytes,
    size_t                pick
)
{
    std::vector<std::pair<size_t, size_t>> items;
    bool                                   bInside = false;
    size_t                                 begin   = 0U;
    for (size_t i = 0U; i < bytes.size(); ++i)
    {
        if (bytes[i] != 0U)
        {
            continue;
        }
        const size_t len = (i + 1U) - begin;
        for (const uint8_t type :
             messageTypes(std::span(bytes).subspan(begin, len)))
        {
            if (type == VMXDECK_MSG_SNAPSHOT_BEGIN)
            {
                bInside = true;
            }
            else if (type == VMXDECK_MSG_SNAPSHOT_END)
            {
                bInside = false;
            }
            else if (bInside && ((type == VMXDECK_MSG_DEVICE_ADDED) ||
                                 (type == VMXDECK_MSG_SESSION_ADDED)))
            {
                items.emplace_back(begin, len);
            }
        }
        begin = i + 1U;
    }
    if (items.empty())
    {
        return false;
    }
    const auto [at, len] = items[pick % items.size()];
    const auto first     = bytes.begin() + static_cast<std::ptrdiff_t>(at);
    bytes.erase(first, first + static_cast<std::ptrdiff_t>(len));
    return true;
}

/** @brief Runs both ends until nothing is under way. Loses an item from each of
 *         the next @p losses snapshots. */
void
drainToQuiet
(
    ConvergenceCtx &ctx,
    size_t          losses,
    size_t          pick
)
{
    if (!ctx.pCliTransport->isConnected())
    {
        ctx.pCliTransport->connect();
    }
    ctx.fence.flush();

    for (size_t step = 0U; step < 50U; ++step)
    {
        ctx.steadyNow   += 100ms;
        ctx.clientNowMs += 100U;
        (void)vmxDeckClientProtoTick(&ctx.proto, ctx.clientNowMs);
        if (!ctx.queues.cliToSrv.empty())
        {
            std::vector<uint8_t> out;
            out.swap(ctx.queues.cliToSrv);
            (void)ctx.pCliTransport->send(out);
        }
        ctx.fence.flush();
        ctx.session.runHousekeeping();
        std::vector<uint8_t> in;
        {
            const std::scoped_lock lock(ctx.queues.mtx);
            in.swap(ctx.queues.srvToCli);
        }
        if ((losses > 0U) && loseSnapshotItem(in, pick))
        {
            --losses;
        }
        if (!in.empty())
        {
            (void)vmxDeckClientProtoFeedBytes(
                &ctx.proto, in.data(), in.size(), ctx.clientNowMs
            );
        }
        bool bSrvEmpty = false;
        {
            const std::scoped_lock lock(ctx.queues.mtx);
            bSrvEmpty = ctx.queues.srvToCli.empty();
        }
        if (ctx.queues.cliToSrv.empty() && bSrvEmpty &&
            !ctx.proto.bVolPending && !ctx.proto.bVolHeld &&
            !ctx.proto.bSnapshotShort &&
            (ctx.proto.linkState == VMXDECK_LINK_READY) &&
            ctx.session.isSessionConnected())
        {
            break;
        }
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

    World w;
    w.pMixer             = std::make_shared<FakeVolumeMixer>(1.5F);
    const std::string d1 = w.addDevice("Speakers", true, 0.70F, false);
    w.addSession(
        d1, "DAW", 0.50F, false, vmx::AudioSession::ControlCapability::Full
    );
    fence.flush();

    std::chrono::steady_clock::time_point steadyNow(1000s);
    uint32_t                              clientNowMs = 100U;

    auto [pSrvTransport, pCliTransport] = InMemoryTransport::createPair();
    LinkQueues queues;
    pCliTransport->setCallbacks(
        TransportCallbacks{
            .onConnected    = [] {},
            .onDisconnected = [](const std::string &) {},
            .onBytesReceived =
                [&queues](std::span<const uint8_t> data)
            {
                const std::scoped_lock lock(queues.mtx);
                queues.srvToCli.insert(
                    queues.srvToCli.end(), data.begin(), data.end()
                );
            },
        }
    );

    ServerSessionConfig srvCfg;
    srvCfg.defaultPeakPeriod   = 50ms;
    srvCfg.heartbeatTimeout    = 3000ms;
    srvCfg.maxVolume           = 1.5F;
    srvCfg.bRequireAuth        = false;
    srvCfg.bManualHousekeeping = true;
    srvCfg.clock               = [&steadyNow]
    {
        return steadyNow;
    };

    ServerSession session(
        pSrvTransport, std::make_shared<VmxBridge>(w.pMixer), srvCfg
    );

    vmxDeckClientState_t state{};
    vmxDeckClientStateInit(&state);
    vmxDeckClientProto_t proto{};
    const auto txFn = [](const uint8_t *pFrame, size_t len, void *pUd) -> bool
    {
        auto *pQ = static_cast<LinkQueues *>(pUd);
        pQ->cliToSrv.insert(pQ->cliToSrv.end(), pFrame, pFrame + len);
        return true;
    };
    vmxDeckClientProtoInit(&proto, &state, txFn, &queues);

    vmxDeckClientApp_t app{};
    vmxDeckClientAppInit(&app);

    if (!session.start() || !pCliTransport->start())
    {
        std::abort();
    }

    ConvergenceCtx ctx{
        .w             = w,
        .fence         = fence,
        .pCliTransport = pCliTransport,
        .session       = session,
        .queues        = queues,
        .state         = state,
        .proto         = proto,
        .app           = app,
        .steadyNow     = steadyNow,
        .clientNowMs   = clientNowMs,
    };

    const auto ops = fdp.ConsumeIntegralInRange<size_t>(1U, 28U);
    for (size_t i = 0U; (i < ops) && (fdp.remaining_bytes() > 0U); ++i)
    {
        stepConvergenceOp(fdp, ctx);
    }

    drainToQuiet(ctx, 0U, 0U);
    assertDeckMatchesMixer(w, state, proto, session);

    // Then the deck asks for a snapshot, and items get lost on the way.
    const auto losses = fdp.ConsumeIntegralInRange<size_t>(0U, 2U);
    const auto pick   = fdp.ConsumeIntegral<uint8_t>();
    (void)vmxDeckClientProtoSendSnapshotRequest(&proto);
    drainToQuiet(ctx, losses, pick);
    assertDeckMatchesMixer(w, state, proto, session);

    pCliTransport->stop();
    session.stop();
    return 0;
}
