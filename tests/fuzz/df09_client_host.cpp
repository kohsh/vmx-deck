/**
 * @file df09_client_host.cpp
 * @brief DF-09 fuzzer: `ClientHost` clients joining, leaving, pairing,
 *        being approved and revoked over `InMemoryTransport`.
 */

/* ==== Application Includes ================================================ */
#include "WireFuzzSupport.h"

/* ==== Library Includes ==================================================== */
#include <embr/link/pairing/HostKey.h>
#include <embr/link/pairing/PairingStore.h>
#include <embr/link/secure/SecureClientTransport.h>
#include <embr/link/transport/ITransport.h>
#include <embr/link/transport/InMemoryTransport.h>
#include <fuzzer/FuzzedDataProvider.h>
#include <vmx/mock/FakeVolumeMixer.h>
#include <vmxdeck/host_service/ClientHost.h>
#include <vmxdeck/secure_identity/secure_identity.h>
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
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace
{

using namespace std::chrono_literals;
using embr::link::AccessToken;
using embr::link::HostKey;
using embr::link::InMemoryTransport;
using embr::link::ITransport;
using embr::link::PairingStore;
using embr::link::SecureClientTransport;
using embr::link::TransportCallbacks;
using vmx::mock::FakeAudioDevice;
using vmx::mock::FakeVolumeMixer;
using vmxdeck::host_service::ClientHost;
using vmxdeck::host_service::ClientHostConfig;
using vmxdeck::host_service::TcpSourceConfig;

struct ClientPeer
{
    std::shared_ptr<InMemoryTransport> pMem;
    std::shared_ptr<ITransport>        pClient;
    vmxDeckFrameDecoder_t              decoder{};
    std::vector<vmxDeckMessage_t>      messages;
    std::vector<AccessToken>           tokens;
    uint8_t                            seq = 1U;

    ClientPeer()
    {
        vmxDeckFrameDecoderInit(&decoder);
    }

    void attach()
    {
        pClient->setCallbacks(
            TransportCallbacks{
                .onConnected     = [] {},
                .onDisconnected  = [](const std::string &) {},
                .onBytesReceived = [this](std::span<const uint8_t> data)
                { onBytes(data); },
            }
        );
    }

    void onBytes(
        std::span<const uint8_t> data
    )
    {
        vmxDeckFrameDecoderFeed(
            &decoder, data.data(), data.size(),
            [](const uint8_t *pPkt, size_t pktLen, void *pUser)
            {
                auto            *pSelf = static_cast<ClientPeer *>(pUser);
                vmxDeckMessage_t msg{};
                if (vmxDeckDecodePacket(pPkt, pktLen, &msg) !=
                    VMXDECK_STATUS_OK)
                {
                    return;
                }
                if ((msg.header.msgType == VMXDECK_MSG_AUTH_RESULT) &&
                    (msg.body.authResult.status == VMXDECK_STATUS_OK))
                {
                    AccessToken tok{};
                    std::ranges::copy(msg.body.authResult.token, tok.begin());
                    bool bNonZero = false;
                    for (const uint8_t b : tok)
                    {
                        if (b != 0U)
                        {
                            bNonZero = true;
                            break;
                        }
                    }
                    if (bNonZero)
                    {
                        pSelf->tokens.push_back(tok);
                    }
                }
                pSelf->messages.push_back(msg);
            },
            this
        );
    }

    void sendMsg(
        vmxDeckMessage_t msg
    )
    {
        msg.header.version = VMXDECK_PROTOCOL_VERSION;
        msg.header.seq     = seq++;
        std::array<uint8_t, VMXDECK_MAX_ENCODED_FRAME_SIZE> frame{};
        size_t                                              frameLen = 0U;
        if (vmxDeckEncodeMessage(&msg, frame.data(), frame.size(), &frameLen) ==
            VMXDECK_STATUS_OK)
        {
            (void)pClient->send(
                std::span<const uint8_t>(frame.data(), frameLen)
            );
        }
    }
};

void
checkClientLimit
(
    const ClientHost &host,
    size_t            maxConnections
)
{
    const auto snap = host.snapshot();
    if (snap.clients.size() > maxConnections)
    {
        std::abort();
    }
}

void
sendClientOp
(
    FuzzedDataProvider            &fdp,
    ClientPeer                    &peer,
    const std::optional<uint32_t> &activeCode
)
{
    const auto       which = fdp.ConsumeIntegralInRange<uint8_t>(0U, 5U);
    vmxDeckMessage_t msg{};
    switch (which)
    {
        case 0U:
            msg.header.msgType                = VMXDECK_MSG_CLIENT_HELLO;
            msg.body.clientHello.maxFrameSize = VMXDECK_MAX_ENCODED_FRAME_SIZE;
            break;
        case 1U:
            msg.header.msgType = VMXDECK_MSG_PAIR;
            msg.body.pair.code =
                (activeCode.has_value() && fdp.ConsumeBool())
                    ? *activeCode
                    : fdp.ConsumeIntegralInRange<uint32_t>(0U, 999999U);
            vmxdeck::fuzz::fillName(
                fdp, msg.body.pair.name, &msg.body.pair.nameLen, true
            );
            break;
        case 2U:
            msg.header.msgType = VMXDECK_MSG_PAIR_REQUEST;
            vmxdeck::fuzz::fillName(
                fdp, msg.body.pair.name, &msg.body.pair.nameLen, true
            );
            break;
        case 3U:
            msg.header.msgType = VMXDECK_MSG_AUTH;
            if (!peer.tokens.empty() && fdp.ConsumeBool())
            {
                const auto &tok = peer.tokens.back();
                std::ranges::copy(tok, std::begin(msg.body.auth.token));
            }
            break;
        case 4U:
            msg.header.msgType        = VMXDECK_MSG_SET_DEVICE_VOLUME;
            msg.body.setVolume.handle = 1U;
            msg.body.setVolume.volume = VMXDECK_UQ1_15_ONE / 2U;
            break;
        default:
            msg.header.msgType            = VMXDECK_MSG_PING;
            msg.body.pingPong.timestampMs = 123U;
            break;
    }
    peer.sendMsg(msg);
}

struct HostEnv
{
    ClientHost                                       &host;
    PairingStore                                     &store;
    std::shared_ptr<const HostKey>                    pHostKey;
    std::function<void(std::shared_ptr<ITransport>)> &acceptFn;
    std::chrono::steady_clock::time_point            &steadyNow;
    std::chrono::system_clock::time_point            &sysNow;
    std::vector<std::unique_ptr<ClientPeer>>          peers;
    std::optional<uint32_t>                           activeCode;
    size_t                                            maxConnections = 1U;
    bool                                              bUseHostKey    = false;
};

void
connectClientPeer
(
    HostEnv            &env,
    FuzzedDataProvider &fdp
)
{
    if (env.host.snapshot().clients.size() >= env.maxConnections)
    {
        return; // The listener this stands in for refuses it.
    }
    auto [pSrv, pCli] = InMemoryTransport::createPair();
    auto pPeer        = std::make_unique<ClientPeer>();
    pPeer->pMem       = pCli;
    if (env.bUseHostKey && fdp.ConsumeBool())
    {
        pPeer->pClient = std::make_shared<SecureClientTransport>(
            vmxDeckSecureIdentity, pCli, env.pHostKey->fingerprint()
        );
    }
    else
    {
        pPeer->pClient = pCli;
    }
    pPeer->attach();
    (void)pPeer->pClient->start();
    env.acceptFn(pSrv);
    env.host.runHousekeeping();
    env.peers.push_back(std::move(pPeer));
}

void
revokeRandomDevice
(
    HostEnv            &env,
    FuzzedDataProvider &fdp
)
{
    const auto devs = env.store.devices();
    if (devs.empty())
    {
        return;
    }
    const auto idx = fdp.ConsumeIntegralInRange<size_t>(0U, devs.size() - 1U);
    const std::string devId = devs[idx].id;
    if (!env.host.revokePairedDevice(devId))
    {
        return;
    }
    env.host.runHousekeeping();
    for (const auto &c : env.host.snapshot().clients)
    {
        if (c.pairedDeviceId == devId)
        {
            std::abort();
        }
    }
}

void
reconfigureHost
(
    HostEnv            &env,
    FuzzedDataProvider &fdp
)
{
    env.host.setRequirePairing(fdp.ConsumeBool());
    env.bUseHostKey = fdp.ConsumeBool();
    env.host.setHostKey(env.bUseHostKey ? env.pHostKey : nullptr);
    if (!fdp.ConsumeBool())
    {
        return;
    }
    env.maxConnections = fdp.ConsumeIntegralInRange<size_t>(1U, 5U);
    TcpSourceConfig nextTcp;
    nextTcp.bEnabled       = true;
    nextTcp.maxConnections = env.maxConnections;
    nextTcp.acceptor       = [&env](auto cb)
    {
        env.acceptFn = std::move(cb);
        return true;
    };
    (void)env.host.setTcpSource(std::move(nextTcp));
}

void
stepClientHostOp
(
    FuzzedDataProvider &fdp,
    HostEnv            &env
)
{
    const auto op = fdp.ConsumeIntegralInRange<uint8_t>(0U, 7U);
    if ((op == 0U) && (env.peers.size() < 8U))
    {
        connectClientPeer(env, fdp);
    }
    else if ((op == 1U) && !env.peers.empty())
    {
        const auto idx =
            fdp.ConsumeIntegralInRange<size_t>(0U, env.peers.size() - 1U);
        env.peers[idx]->pClient->stop();
        env.host.runHousekeeping();
        env.peers.erase(env.peers.begin() + static_cast<std::ptrdiff_t>(idx));
    }
    else if ((op == 2U) && !env.peers.empty())
    {
        const auto idx =
            fdp.ConsumeIntegralInRange<size_t>(0U, env.peers.size() - 1U);
        sendClientOp(fdp, *env.peers[idx], env.activeCode);
        env.host.runHousekeeping();
    }
    else if (op == 3U)
    {
        if (fdp.ConsumeBool())
        {
            if (const auto c = env.store.beginPairing())
            {
                env.activeCode = c->code;
            }
        }
        else
        {
            env.store.cancelPairing();
            env.activeCode.reset();
        }
    }
    else if (op == 4U)
    {
        for (const auto &c : env.host.snapshot().clients)
        {
            if (!c.pairingRequestName.empty())
            {
                (void)env.host.approveClient(c.id);
                break;
            }
        }
        env.host.runHousekeeping();
    }
    else if (op == 5U)
    {
        revokeRandomDevice(env, fdp);
    }
    else if (op == 6U)
    {
        reconfigureHost(env, fdp);
    }
    else
    {
        const auto secs = std::chrono::seconds(
            fdp.ConsumeIntegralInRange<uint32_t>(0U, 130U)
        );
        env.steadyNow += secs;
        env.sysNow    += secs;
        env.host.runHousekeeping();
        (void)env.host.takeEvents();
    }
    checkClientLimit(env.host, env.maxConnections);
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput // NOLINT(readability-identifier-naming)
    (
        const uint8_t *pData,
        size_t         size
    )
{
    FuzzedDataProvider fdp(pData, size);

    const auto pMixer = std::make_shared<FakeVolumeMixer>();
    pMixer->addFakeDevice(
        "d1", std::make_shared<FakeAudioDevice>("Speakers", true, 0.5F)
    );

    std::chrono::steady_clock::time_point steadyNow(1000s);
    std::chrono::system_clock::time_point sysNow(
        std::chrono::seconds(1700000000)
    );
    const auto pStore = std::make_shared<PairingStore>(
        "vmxdeck-fuzz-df09", std::filesystem::path{},
        [&sysNow] { return sysNow; }
    );
    const auto pHostKey = HostKey::fromSecret({1U, 2U, 3U, 4U});

    std::function<void(std::shared_ptr<ITransport>)> acceptFn;
    const auto maxConnections = fdp.ConsumeIntegralInRange<size_t>(1U, 5U);
    const bool bUseHostKey    = fdp.ConsumeBool();

    ClientHostConfig cfg;
    cfg.tcp.bEnabled       = true;
    cfg.tcp.maxConnections = maxConnections;
    cfg.tcp.acceptor       = [&acceptFn](auto cb)
    {
        acceptFn = std::move(cb);
        return true;
    };
    cfg.pPairing         = pStore;
    cfg.bRequirePairing  = fdp.ConsumeBool();
    cfg.pHostKey         = bUseHostKey ? pHostKey : nullptr;
    cfg.heartbeatTimeout = 3000ms;
    cfg.clock            = [&steadyNow]
    {
        return steadyNow;
    };
    cfg.bManualHousekeeping = true;

    ClientHost host(pMixer, cfg);
    if (!host.start() || !acceptFn)
    {
        std::abort();
    }

    HostEnv env{
        .host           = host,
        .store          = *pStore,
        .pHostKey       = pHostKey,
        .acceptFn       = acceptFn,
        .steadyNow      = steadyNow,
        .sysNow         = sysNow,
        .maxConnections = maxConnections,
        .bUseHostKey    = bUseHostKey,
    };

    const auto ops = fdp.ConsumeIntegralInRange<size_t>(1U, 30U);
    for (size_t i = 0U; (i < ops) && (fdp.remaining_bytes() > 0U); ++i)
    {
        stepClientHostOp(fdp, env);
    }

    host.stop();
    if (host.isRunning() || !host.snapshot().clients.empty())
    {
        std::abort();
    }
    for (const auto &pPeer : env.peers)
    {
        pPeer->pClient->stop();
    }
    return 0;
}
