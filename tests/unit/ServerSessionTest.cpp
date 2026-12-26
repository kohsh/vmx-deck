/**
 * @file ServerSessionTest.cpp
 * @brief Unit tests for `vmxdeck::server::ServerSession` and
 *        `vmxdeck::server::VmxBridge`.
 */

/* ==== Application Includes ================================================ */
#include "MockWireClient.h"
#include <vmx/mock/FakeVolumeMixer.h>

/* ==== Library Includes ==================================================== */
#include <embr/link/pairing/PairingStore.h>
#include <embr/link/transport/InMemoryTransport.h>
#include <gtest/gtest.h>
#include <vmxdeck/secure_identity/secure_identity.h>
#include <vmxdeck/server/ServerSession.h>
#include <vmxdeck/server/VmxBridge.h>
#include <vmxdeck/wire_protocol/codec.h>
#include <vmxdeck/wire_protocol/frame.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace
{

using namespace std::chrono_literals;
using embr::link::InMemoryTransport;
using vmx::mock::FakeAudioDevice;
using vmx::mock::FakeAudioSession;
using vmx::mock::FakeVolumeMixer;
using vmxdeck::server::ServerSession;
using vmxdeck::server::ServerSessionConfig;
using vmxdeck::server::ServerSessionStatus;
using vmxdeck::server::SessionStatusKind;
using vmxdeck::server::VmxBridge;
using vmxdeck::testing::MockWireClient;

/* ==== Internal Types ====================================================== */

struct SnapshotHandles
{
    uint16_t devHandle    = VMXDECK_INVALID_HANDLE;
    uint16_t sessHandle   = VMXDECK_INVALID_HANDLE;
    uint16_t roSessHandle = VMXDECK_INVALID_HANDLE;
};

/** @brief Collects a session's status reports, with a wait. */
class StatusLog
{
  public:
    std::function<void(const ServerSessionStatus &)> callback()
    {
        return [this](const ServerSessionStatus &status)
        {
            {
                const std::scoped_lock lock(m_mutex);
                m_statuses.push_back(status);
            }
            m_cv.notify_all();
        };
    }

    /** @brief Waits for @p count reports, then returns all of them. */
    std::vector<ServerSessionStatus> waitFor(
        size_t                    count,
        std::chrono::milliseconds timeout = 2s
    )
    {
        std::unique_lock lock(m_mutex);
        (void)m_cv.wait_for(
            lock, timeout, [this, count] { return m_statuses.size() >= count; }
        );
        return m_statuses;
    }

  private:
    std::mutex                       m_mutex;
    std::condition_variable          m_cv;
    std::vector<ServerSessionStatus> m_statuses;
};

/** @brief Passes everything on to another transport, and calls a hook when it is
 *         asked whether it is connected, as it is before each frame. */
class HookedTransport final : public embr::link::ITransport
{
  public:
    HookedTransport(
        std::shared_ptr<embr::link::ITransport> pInner,
        std::function<void()>                   onQuery
    )
    : m_pInner(std::move(pInner)), m_onQuery(std::move(onQuery))
    {
    }

    void setCallbacks(
        embr::link::TransportCallbacks callbacks
    ) override
    {
        m_pInner->setCallbacks(std::move(callbacks));
    }

    bool start() override
    {
        return m_pInner->start();
    }

    void stop() override
    {
        m_pInner->stop();
    }

    bool send(
        std::span<const uint8_t> data
    ) override
    {
        ++m_framesSent;
        return m_pInner->send(data);
    }

    [[nodiscard]] bool isConnected() const override
    {
        m_onQuery();
        return m_pInner->isConnected();
    }

    [[nodiscard]] std::string endpointDescription() const override
    {
        return m_pInner->endpointDescription();
    }

    [[nodiscard]] int framesSent() const
    {
        return m_framesSent;
    }

  private:
    std::shared_ptr<embr::link::ITransport> m_pInner;
    std::function<void()>                   m_onQuery;
    std::atomic<int>                        m_framesSent = 0;
};

/* ==== Forward Declarations ================================================ */

bool hasMsgType(const std::vector<vmxDeckMessage_t> &msgs, uint8_t type);
SnapshotHandles
extractSnapshotHandles(const std::vector<vmxDeckMessage_t> &msgs);
void verifySetDeviceVolume(
    MockWireClient                         &client,
    const std::shared_ptr<FakeAudioDevice> &pDev,
    uint16_t                                devHandle
);
void verifySetSessionMute(
    MockWireClient                          &client,
    const std::shared_ptr<FakeAudioSession> &pSess,
    uint16_t                                 sessHandle
);
void verifyUnsupportedSessionVolume(
    MockWireClient                          &client,
    const std::shared_ptr<FakeAudioSession> &pRoSess,
    uint16_t                                 roSessHandle
);
void verifyBackendFailureNack(
    MockWireClient                         &client,
    const std::shared_ptr<FakeAudioDevice> &pDev,
    uint16_t                                devHandle
);
void verifyUnknownHandleNack(MockWireClient &client);
void verifySessionRemoval(
    MockWireClient                         &client,
    const std::shared_ptr<FakeAudioDevice> &pDev,
    uint16_t                                sessHandle
);
void verifyPeakBatchMessages(const std::vector<vmxDeckMessage_t> &msgs);

/* ==== Static Function Implementations ===================================== */

bool
hasMsgType
(
    const std::vector<vmxDeckMessage_t> &msgs,
    uint8_t                              type
)
{
    return std::ranges::any_of(
        msgs, [type](const vmxDeckMessage_t &msg)
        { return msg.header.msgType == type; }
    );
}

SnapshotHandles
extractSnapshotHandles
(
    const std::vector<vmxDeckMessage_t> &msgs
)
{
    SnapshotHandles handles;
    for (const auto &m : msgs)
    {
        if (m.header.msgType == VMXDECK_MSG_DEVICE_ADDED)
        {
            handles.devHandle = m.body.deviceAdded.deviceHandle;
        }
        else if (m.header.msgType == VMXDECK_MSG_SESSION_ADDED)
        {
            if (std::string(m.body.sessionAdded.name) == "Music")
            {
                handles.sessHandle = m.body.sessionAdded.sessionHandle;
            }
            else if (std::string(m.body.sessionAdded.name) == "Restricted")
            {
                handles.roSessHandle = m.body.sessionAdded.sessionHandle;
            }
        }
    }
    return handles;
}

void
verifySetDeviceVolume
(
    MockWireClient                         &client,
    const std::shared_ptr<FakeAudioDevice> &pDev,
    uint16_t                                devHandle
)
{
    vmxDeckMessage_t cmd{};
    cmd.header.msgType        = VMXDECK_MSG_SET_DEVICE_VOLUME;
    cmd.body.setVolume.handle = devHandle;
    cmd.body.setVolume.volume = vmxDeckUq115FromFloat(0.25F);
    const uint8_t seq         = client.send(cmd);

    ASSERT_TRUE(client.waitUntil(
        [](const auto &msgs)
        {
            return hasMsgType(msgs, VMXDECK_MSG_ACK) &&
                   hasMsgType(msgs, VMXDECK_MSG_DEVICE_UPDATED);
        }
    ));

    bool bSawAck = false;
    bool bSawUpd = false;
    for (const auto &m : client.takeMessages())
    {
        if (m.header.msgType == VMXDECK_MSG_ACK && m.body.ack.refSeq == seq)
        {
            EXPECT_EQ(m.body.ack.status, VMXDECK_STATUS_OK);
            bSawAck = true;
        }
        else if (m.header.msgType == VMXDECK_MSG_DEVICE_UPDATED)
        {
            EXPECT_EQ(m.body.deviceUpdated.deviceHandle, devHandle);
            EXPECT_EQ(m.body.deviceUpdated.fieldMask, VMXDECK_DEV_FIELD_VOLUME);
            EXPECT_EQ(
                m.body.deviceUpdated.volume, vmxDeckUq115FromFloat(0.25F)
            );
            bSawUpd = true;
        }
    }
    EXPECT_TRUE(bSawAck);
    EXPECT_TRUE(bSawUpd);
    EXPECT_FLOAT_EQ(pDev->getVolume(), 0.25F);
}

void
verifySetSessionMute
(
    MockWireClient                          &client,
    const std::shared_ptr<FakeAudioSession> &pSess,
    uint16_t                                 sessHandle
)
{
    vmxDeckMessage_t cmd{};
    cmd.header.msgType        = VMXDECK_MSG_SET_SESSION_MUTE;
    cmd.body.setMute.handle   = sessHandle;
    cmd.body.setMute.bIsMuted = 1U;
    const uint8_t seq         = client.send(cmd);

    ASSERT_TRUE(client.waitUntil(
        [](const auto &msgs)
        {
            return hasMsgType(msgs, VMXDECK_MSG_ACK) &&
                   hasMsgType(msgs, VMXDECK_MSG_SESSION_UPDATED);
        }
    ));

    bool bSawAck = false;
    for (const auto &m : client.takeMessages())
    {
        if (m.header.msgType == VMXDECK_MSG_ACK && m.body.ack.refSeq == seq)
        {
            bSawAck = true;
        }
    }
    EXPECT_TRUE(bSawAck);
    EXPECT_TRUE(pSess->isMuted());
}

void
verifyUnsupportedSessionVolume
(
    MockWireClient                          &client,
    const std::shared_ptr<FakeAudioSession> &pRoSess,
    uint16_t                                 roSessHandle
)
{
    vmxDeckMessage_t cmd{};
    cmd.header.msgType        = VMXDECK_MSG_SET_SESSION_VOLUME;
    cmd.body.setVolume.handle = roSessHandle;
    cmd.body.setVolume.volume = vmxDeckUq115FromFloat(0.1F);
    const uint8_t seq         = client.send(cmd);

    ASSERT_TRUE(client.waitUntil(
        [](const auto &msgs) { return hasMsgType(msgs, VMXDECK_MSG_NACK); }
    ));
    const auto msgs = client.takeMessages();
    ASSERT_EQ(msgs.size(), 1U);
    EXPECT_EQ(msgs[0].body.ack.refSeq, seq);
    EXPECT_EQ(msgs[0].body.ack.status, VMXDECK_STATUS_ERR_UNSUPPORTED);
    EXPECT_FLOAT_EQ(pRoSess->getVolume(), 1.0F);
}

void
verifyBackendFailureNack
(
    MockWireClient                         &client,
    const std::shared_ptr<FakeAudioDevice> &pDev,
    uint16_t                                devHandle
)
{
    pDev->setFailBackend(true);
    vmxDeckMessage_t cmd{};
    cmd.header.msgType        = VMXDECK_MSG_SET_DEVICE_MUTE;
    cmd.body.setMute.handle   = devHandle;
    cmd.body.setMute.bIsMuted = 1U;
    client.send(cmd);

    ASSERT_TRUE(client.waitUntil(
        [](const auto &msgs) { return hasMsgType(msgs, VMXDECK_MSG_NACK); }
    ));
    const auto msgs = client.takeMessages();
    EXPECT_EQ(msgs.back().body.ack.status, VMXDECK_STATUS_ERR_BACKEND_FAILED);
    pDev->setFailBackend(false);
}

void
verifyUnknownHandleNack
(
    MockWireClient &client
)
{
    vmxDeckMessage_t cmd{};
    cmd.header.msgType        = VMXDECK_MSG_SET_DEVICE_VOLUME;
    cmd.body.setVolume.handle = 9999U;
    cmd.body.setVolume.volume = VMXDECK_UQ1_15_ONE;
    client.send(cmd);

    ASSERT_TRUE(client.waitUntil(
        [](const auto &msgs) { return hasMsgType(msgs, VMXDECK_MSG_NACK); }
    ));
    const auto msgs = client.takeMessages();
    EXPECT_EQ(msgs.back().body.ack.status, VMXDECK_STATUS_ERR_NOT_FOUND);
}

void
verifySessionRemoval
(
    MockWireClient                         &client,
    const std::shared_ptr<FakeAudioDevice> &pDev,
    uint16_t                                sessHandle
)
{
    pDev->removeFakeSession("music");
    ASSERT_TRUE(client.waitUntil(
        [](const auto &msgs)
        { return hasMsgType(msgs, VMXDECK_MSG_SESSION_REMOVED); }
    ));
    const auto msgs = client.takeMessages();
    EXPECT_EQ(msgs.back().body.sessionRemoved.sessionHandle, sessHandle);
}

void
verifyPeakBatchMessages
(
    const std::vector<vmxDeckMessage_t> &msgs
)
{
    bool bFoundBatch = false;
    for (const auto &m : msgs)
    {
        if (m.header.msgType == VMXDECK_MSG_PEAK_BATCH)
        {
            bFoundBatch = true;
            EXPECT_GE(m.body.peakBatch.count, 1U);
            EXPECT_LE(m.body.peakBatch.count, 2U);
        }
    }
    EXPECT_TRUE(bFoundBatch);
}

} // namespace

/* ==== Tests =============================================================== */

TEST(
    ServerSessionTest,
    ClearingBridgeCallbackWaitsForInFlightEvent
)
{
    // Regression: ServerSession::stop() clears the bridge callback and may then
    // be destroyed. setEventCallback() must not return while a vmx
    // notification thread is still inside the previous callback, or that
    // thread runs on a destroyed ServerSession (TSan heap-use-after-free).
    const auto pMixer = std::make_shared<FakeVolumeMixer>();
    const auto pDev =
        std::make_shared<FakeAudioDevice>("Speakers", true, 0.5F, false);
    pMixer->addFakeDevice("d1", pDev);

    const auto pBridge = std::make_shared<VmxBridge>(pMixer);
    pBridge->start();

    std::mutex              gateMutex;
    std::condition_variable gateCv;
    bool                    bEntered = false;
    bool                    bRelease = false;
    std::atomic<bool>       bCallbackDone{false};
    pBridge->setEventCallback(
        [&](const vmxDeckMessage_t &)
        {
            std::unique_lock<std::mutex> lock(gateMutex);
            if (bEntered)
            {
                return; // Only the first event is held open.
            }
            bEntered = true;
            gateCv.notify_all();
            gateCv.wait(lock, [&] { return bRelease; });
            bCallbackDone.store(true);
        }
    );

    std::thread emitter([&] { pDev->emitVolume(0.25F); });
    {
        std::unique_lock<std::mutex> lock(gateMutex);
        ASSERT_TRUE(gateCv.wait_for(lock, 2s, [&] { return bEntered; }));
    }

    std::atomic<bool> bCleared{false};
    std::thread       clearer(
        [&]
        {
            pBridge->setEventCallback(nullptr);
            bCleared.store(true);
        }
    );

    std::this_thread::sleep_for(100ms);
    EXPECT_FALSE(bCleared.load())
        << "setEventCallback(nullptr) returned while a callback was running";

    {
        const std::scoped_lock lock(gateMutex);
        bRelease = true;
    }
    gateCv.notify_all();
    clearer.join();
    emitter.join();

    EXPECT_TRUE(bCallbackDone.load());
    EXPECT_TRUE(bCleared.load());
    pBridge->stop();
}

TEST(
    ServerSessionTest,
    HandshakeAndFullSnapshotWithSingleByteChunking
)
{
    const auto pMixer = std::make_shared<FakeVolumeMixer>();
    const auto pDev1 =
        std::make_shared<FakeAudioDevice>("Speakers", true, 0.5F, false);
    const auto pDev2 =
        std::make_shared<FakeAudioDevice>("Headphones", false, 1.0F, true);
    const auto pSess1 =
        std::make_shared<FakeAudioSession>("Spotify", 1001U, 0.75F, false);
    const auto pSess2 =
        std::make_shared<FakeAudioSession>("Chrome", 2002U, 0.25F, true);
    pDev1->addFakeSession("s1", pSess1);
    pDev2->addFakeSession("s2", pSess2);
    pMixer->addFakeDevice("d1", pDev1);
    pMixer->addFakeDevice("d2", pDev2);

    auto [pServerTransport, pClientTransport] = InMemoryTransport::createPair();
    pServerTransport->setMaxReceiveChunkSize(
        1U
    ); // Stress streaming COBS RX on server

    const auto          pBridge = std::make_shared<VmxBridge>(pMixer);
    ServerSessionConfig cfg;
    cfg.defaultPeakPeriod = 80ms;
    cfg.heartbeatTimeout  = 0ms;

    ServerSession  session(pServerTransport, pBridge, cfg);
    MockWireClient client(pClientTransport);

    ASSERT_TRUE(session.start());
    ASSERT_TRUE(client.start());

    // Peak sampling must remain paused until CLIENT_HELLO completes.
    EXPECT_FALSE(session.isSessionConnected());
    EXPECT_EQ(pMixer->lastPeakSamplingPeriod(), 0ms);

    client.sendHello();
    ASSERT_TRUE(
        client.waitUntil([](const auto &msgs)
                         { return hasMsgType(msgs, VMXDECK_MSG_SNAPSHOT_END); })
    );

    EXPECT_TRUE(session.isSessionConnected());
    EXPECT_EQ(session.sessionEpoch(), 1U);
    EXPECT_TRUE(pMixer->waitPeakSamplingPeriod(100ms))
        << "80 ms samples at 100";

    const auto msgs = client.takeMessages();
    ASSERT_EQ(msgs.size(),
              7U); // SERVER_HELLO, SNAPSHOT_BEGIN, 2x DEV_ADDED,
                   // 2x SESS_ADDED, SNAPSHOT_END

    EXPECT_EQ(msgs[0].header.msgType, VMXDECK_MSG_SERVER_HELLO);
    EXPECT_EQ(msgs[0].body.serverHello.sessionEpoch, 1U);
    EXPECT_EQ(msgs[0].body.serverHello.activePeakPeriodMs, 80U);

    EXPECT_EQ(msgs[1].header.msgType, VMXDECK_MSG_SNAPSHOT_BEGIN);
    EXPECT_EQ(msgs[1].body.snapshotBegin.deviceCount, 2U);
    EXPECT_EQ(msgs[1].body.snapshotBegin.sessionCount, 2U);

    EXPECT_EQ(msgs[2].header.msgType, VMXDECK_MSG_DEVICE_ADDED);
    EXPECT_EQ(msgs[3].header.msgType, VMXDECK_MSG_DEVICE_ADDED);
    EXPECT_EQ(msgs[4].header.msgType, VMXDECK_MSG_SESSION_ADDED);
    EXPECT_EQ(msgs[5].header.msgType, VMXDECK_MSG_SESSION_ADDED);
    EXPECT_EQ(msgs[6].header.msgType, VMXDECK_MSG_SNAPSHOT_END);
    EXPECT_EQ(
        msgs[6].body.snapshotEnd.snapshotId,
        msgs[1].body.snapshotBegin.snapshotId
    );

    session.stop();
    client.stop();
}

TEST(
    ServerSessionTest,
    SnapshotSendsWhatMattersMostFirst
)
{
    const auto pMixer  = std::make_shared<FakeVolumeMixer>();
    const auto pIdle   = std::make_shared<FakeAudioDevice>("Idle");
    const auto pBusy   = std::make_shared<FakeAudioDevice>("Busy");
    const auto pMain   = std::make_shared<FakeAudioDevice>("Main", true);
    const auto pPaused = std::make_shared<FakeAudioSession>("Paused", 1U);
    pPaused->emitState(vmx::AudioSession::State::Inactive);
    pIdle->addFakeSession("paused", pPaused);
    pBusy->addFakeSession(
        "plays", std::make_shared<FakeAudioSession>("Plays", 2U)
    );
    pMixer->addFakeDevice("a", pIdle);
    pMixer->addFakeDevice("b", pBusy);
    pMixer->addFakeDevice("c", pMain);

    VmxBridge bridge(pMixer);
    bridge.start();
    std::vector<std::string> order;
    for (const auto &msg : bridge.buildSnapshot(1U))
    {
        if (msg.header.msgType == VMXDECK_MSG_DEVICE_ADDED)
        {
            order.emplace_back(msg.body.deviceAdded.name);
        }
        else if (msg.header.msgType == VMXDECK_MSG_SESSION_ADDED)
        {
            order.emplace_back(msg.body.sessionAdded.name);
        }
    }
    bridge.stop();
    EXPECT_EQ(
        order,
        (std::vector<std::string>{"Main", "Busy", "Idle", "Plays", "Paused"})
    );
}

TEST(
    ServerSessionTest,
    VolumesAboveOneHundredPercentNeedBothSides
)
{
    struct Case
    {
        float    mixerMax;
        float    hostMax;
        bool     bClientTakesThem;
        uint16_t expectedSeen;    /**< The device starts at 130 %. */
        float    expectedApplied; /**< The client asks for 199 %. */
    };
    constexpr uint16_t k130 = 42598U;
    for (const Case &tc : {
             Case{
                 .mixerMax         = 1.5F,
                 .hostMax          = 1.5F,
                 .bClientTakesThem = true,
                 .expectedSeen     = k130,
                 .expectedApplied  = 1.5F,
             },
             Case{
                 .mixerMax         = 1.5F,
                 .hostMax          = 1.5F,
                 .bClientTakesThem = false,
                 .expectedSeen     = VMXDECK_UQ1_15_ONE,
                 .expectedApplied  = 1.5F,
             },
             Case{
                 .mixerMax         = 1.5F,
                 .hostMax          = 1.2F,
                 .bClientTakesThem = true,
                 .expectedSeen     = k130,
                 .expectedApplied  = 1.2F,
             },
             Case{
                 .mixerMax         = 1.5F,
                 .hostMax          = 1.0F,
                 .bClientTakesThem = true,
                 .expectedSeen     = k130,
                 .expectedApplied  = 1.0F,
             },
             Case{
                 .mixerMax         = 1.0F,
                 .hostMax          = 1.5F,
                 .bClientTakesThem = true,
                 .expectedSeen     = k130,
                 .expectedApplied  = 1.0F,
             },
         })
    {
        const auto pMixer = std::make_shared<FakeVolumeMixer>(tc.mixerMax);
        const auto pDev   = std::make_shared<FakeAudioDevice>(
            "Speakers", true, 1.3F, false, 2.0F
        );
        pMixer->addFakeDevice("spk", pDev);
        auto [pServerTransport, pClientTransport] =
            InMemoryTransport::createPair();
        ServerSessionConfig cfg;
        cfg.defaultPeakPeriod = 0ms;
        cfg.heartbeatTimeout  = 0ms;
        cfg.maxVolume         = tc.hostMax;
        ServerSession session(
            pServerTransport, std::make_shared<VmxBridge>(pMixer), cfg
        );
        MockWireClient client(pClientTransport);
        ASSERT_TRUE(session.start());
        ASSERT_TRUE(client.start());

        vmxDeckMessage_t hello{};
        hello.header.msgType = VMXDECK_MSG_CLIENT_HELLO;
        hello.body.clientHello.maxFrameSize =
            static_cast<uint16_t>(VMXDECK_MAX_ENCODED_FRAME_SIZE);
        hello.body.clientHello.capabilities =
            tc.bClientTakesThem ? VMXDECK_CLIENT_CAP_VOLUME_ABOVE_ONE : 0U;
        client.send(hello);
        ASSERT_TRUE(client.waitUntil(
            [](const auto &msgs)
            { return hasMsgType(msgs, VMXDECK_MSG_SNAPSHOT_END); }
        ));
        uint16_t handle = VMXDECK_INVALID_HANDLE;
        for (const auto &msg : client.takeMessages())
        {
            if (msg.header.msgType == VMXDECK_MSG_SERVER_HELLO)
            {
                EXPECT_EQ(
                    (msg.body.serverHello.capabilities &
                     VMXDECK_SERVER_CAP_VOLUME_ABOVE_ONE) != 0U,
                    (tc.mixerMax > 1.0F) && (tc.hostMax > 1.0F)
                );
            }
            if (msg.header.msgType == VMXDECK_MSG_DEVICE_ADDED)
            {
                handle = msg.body.deviceAdded.deviceHandle;
                EXPECT_EQ(msg.body.deviceAdded.volume, tc.expectedSeen);
            }
        }
        ASSERT_NE(handle, VMXDECK_INVALID_HANDLE);

        vmxDeckMessage_t cmd{};
        cmd.header.msgType        = VMXDECK_MSG_SET_DEVICE_VOLUME;
        cmd.body.setVolume.handle = handle;
        cmd.body.setVolume.volume = 0xFFFFU;
        client.send(cmd);
        ASSERT_TRUE(client.waitUntil(
            [](const auto &msgs) { return hasMsgType(msgs, VMXDECK_MSG_ACK); }
        ));
        EXPECT_NEAR(pDev->getVolume(), tc.expectedApplied, 0.001F);
        session.stop();
        client.stop();
    }
}

TEST(
    ServerSessionTest,
    LiveDeltasAndClientCommandsWithAckNack
)
{
    const auto pMixer = std::make_shared<FakeVolumeMixer>();
    const auto pDev =
        std::make_shared<FakeAudioDevice>("Speakers", true, 0.5F, false);
    const auto pSess = std::make_shared<FakeAudioSession>(
        "Music", 4242U, 0.5F, false, vmx::AudioSession::ControlCapability::Full
    );
    const auto pRoSess = std::make_shared<FakeAudioSession>(
        "Restricted", 5555U, 1.0F, false,
        vmx::AudioSession::ControlCapability::PendingAuthorization
    );
    pDev->addFakeSession("music", pSess);
    pDev->addFakeSession("restricted", pRoSess);
    pMixer->addFakeDevice("spk", pDev);

    auto [pServerTransport, pClientTransport] = InMemoryTransport::createPair();
    const auto          pBridge = std::make_shared<VmxBridge>(pMixer);
    ServerSessionConfig cfg;
    cfg.defaultPeakPeriod = 0ms;
    cfg.heartbeatTimeout  = 0ms;

    ServerSession  session(pServerTransport, pBridge, cfg);
    MockWireClient client(pClientTransport);

    ASSERT_TRUE(session.start());
    ASSERT_TRUE(client.start());

    client.sendHello();
    ASSERT_TRUE(
        client.waitUntil([](const auto &msgs)
                         { return hasMsgType(msgs, VMXDECK_MSG_SNAPSHOT_END); })
    );

    const SnapshotHandles handles =
        extractSnapshotHandles(client.takeMessages());
    ASSERT_NE(handles.devHandle, VMXDECK_INVALID_HANDLE);
    ASSERT_NE(handles.sessHandle, VMXDECK_INVALID_HANDLE);
    ASSERT_NE(handles.roSessHandle, VMXDECK_INVALID_HANDLE);

    // 1. SET_DEVICE_VOLUME -> ACK + live DEVICE_UPDATED delta
    verifySetDeviceVolume(client, pDev, handles.devHandle);

    // 2. SET_SESSION_MUTE on Full session -> ACK + live SESSION_UPDATED
    verifySetSessionMute(client, pSess, handles.sessHandle);

    // 3. SET_SESSION_VOLUME on PendingAuthorization session ->
    //    NACK(UNSUPPORTED)
    verifyUnsupportedSessionVolume(client, pRoSess, handles.roSessHandle);

    // 4. Backend failure -> NACK(BACKEND_FAILED)
    verifyBackendFailureNack(client, pDev, handles.devHandle);

    // 5. Unknown handle -> NACK(NOT_FOUND)
    verifyUnknownHandleNack(client);

    // 6. Session removal emits SESSION_REMOVED
    verifySessionRemoval(client, pDev, handles.sessHandle);

    session.stop();
    client.stop();
}

TEST(
    ServerSessionTest,
    PeakBatchCoalescing
)
{
    const auto pMixer = std::make_shared<FakeVolumeMixer>();
    const auto pDev   = std::make_shared<FakeAudioDevice>("Speakers", true);
    const auto pSess  = std::make_shared<FakeAudioSession>("Player", 777U);
    pDev->addFakeSession("p1", pSess);
    pMixer->addFakeDevice("d1", pDev);

    auto [pServerTransport, pClientTransport] = InMemoryTransport::createPair();
    const auto pBridge = std::make_shared<VmxBridge>(pMixer);

    ServerSessionConfig cfg;
    cfg.defaultPeakPeriod = 30ms;
    cfg.housekeepingTick  = 10ms;
    cfg.heartbeatTimeout  = 0ms;

    ServerSession  session(pServerTransport, pBridge, cfg);
    MockWireClient client(pClientTransport);

    ASSERT_TRUE(session.start());
    ASSERT_TRUE(client.start());

    client.sendHello();
    ASSERT_TRUE(
        client.waitUntil([](const auto &msgs)
                         { return hasMsgType(msgs, VMXDECK_MSG_SNAPSHOT_END); })
    );
    client.takeMessages();

    pDev->emitPeak(0.5F);
    pSess->emitPeak(1.0F);

    ASSERT_TRUE(
        client.waitUntil([](const auto &msgs)
                         { return hasMsgType(msgs, VMXDECK_MSG_PEAK_BATCH); })
    );
    verifyPeakBatchMessages(client.takeMessages());

    // Orderly stop() must deliver SERVER_GOODBYE to the connected client
    // before closing transport.
    session.stop();
    ASSERT_TRUE(client.waitUntil(
        [](const auto &byeMsgs)
        { return hasMsgType(byeMsgs, VMXDECK_MSG_SERVER_GOODBYE); }
    ));
    client.stop();
}

TEST(
    ServerSessionTest,
    PingPongHeartbeatTimeoutAndRebootResync
)
{
    const auto pMixer = std::make_shared<FakeVolumeMixer>();
    const auto pDev   = std::make_shared<FakeAudioDevice>("DAC", true);
    pMixer->addFakeDevice("dac", pDev);

    auto [pServerTransport, pClientTransport] = InMemoryTransport::createPair();
    const auto pBridge = std::make_shared<VmxBridge>(pMixer);

    ServerSessionConfig cfg;
    cfg.defaultPeakPeriod = 60ms;
    cfg.heartbeatTimeout  = 400ms;
    cfg.housekeepingTick  = 20ms;

    ServerSession  session(pServerTransport, pBridge, cfg);
    MockWireClient client(pClientTransport);

    ASSERT_TRUE(session.start());
    ASSERT_TRUE(client.start());

    // A heartbeat without a session -> NACK(INVALID_STATE) and a goodbye,
    // so a client that missed losing its session says hello again.
    const auto pingWithoutSession = [&client]
    {
        vmxDeckMessage_t ping{};
        ping.header.msgType            = VMXDECK_MSG_PING;
        ping.body.pingPong.timestampMs = 111U;
        client.send(ping);
        ASSERT_TRUE(client.waitUntil(
            [](const auto &msgs)
            { return hasMsgType(msgs, VMXDECK_MSG_SERVER_GOODBYE); }
        ));
        const auto msgs = client.takeMessages();
        ASSERT_GE(msgs.size(), 2U);
        EXPECT_EQ(msgs[msgs.size() - 2U].header.msgType, VMXDECK_MSG_NACK);
        EXPECT_EQ(
            msgs[msgs.size() - 2U].body.ack.status,
            VMXDECK_STATUS_ERR_INVALID_STATE
        );
    };
    pingWithoutSession();

    // Handshake -> epoch 1
    client.sendHello();
    ASSERT_TRUE(
        client.waitUntil([](const auto &msgs)
                         { return hasMsgType(msgs, VMXDECK_MSG_SNAPSHOT_END); })
    );
    client.takeMessages();
    EXPECT_EQ(session.sessionEpoch(), 1U);

    // PING -> PONG echoes timestamp
    {
        vmxDeckMessage_t ping{};
        ping.header.msgType            = VMXDECK_MSG_PING;
        ping.body.pingPong.timestampMs = 0x11223344U;
        client.send(ping);
        ASSERT_TRUE(client.waitUntil(
            [](const auto &msgs) { return hasMsgType(msgs, VMXDECK_MSG_PONG); }
        ));
        EXPECT_EQ(
            client.takeMessages().back().body.pingPong.timestampMs, 0x11223344U
        );
    }

    // Unsolicited CLIENT_HELLO while Connected simulates STM32 reboot on open
    // UART -> epoch 2
    client.sendHello(40U);
    ASSERT_TRUE(
        client.waitUntil([](const auto &msgs)
                         { return hasMsgType(msgs, VMXDECK_MSG_SNAPSHOT_END); })
    );
    {
        const auto msgs = client.takeMessages();
        EXPECT_EQ(msgs[0].header.msgType, VMXDECK_MSG_SERVER_HELLO);
        EXPECT_EQ(msgs[0].body.serverHello.sessionEpoch, 2U);
        EXPECT_EQ(msgs[0].body.serverHello.activePeakPeriodMs, 40U);
        EXPECT_TRUE(pMixer->waitPeakSamplingPeriod(50ms))
            << "40 ms samples at 50";
    }

    // Go silent -> heartbeat timeout transitions server to Disconnected and
    // pauses peak sampling
    ASSERT_TRUE(pMixer->waitPeakSamplingPeriod(0ms, 2000ms));
    EXPECT_FALSE(session.isSessionConnected());
    client.takeMessages();
    // The client wakes and pings as if nothing happened (the computer slept).
    pingWithoutSession();

    // Transport disconnect & reconnect -> fresh handshake -> epoch 3
    pServerTransport->disconnect("client killed");
    pServerTransport->connect();

    client.sendHello();
    ASSERT_TRUE(
        client.waitUntil([](const auto &msgs)
                         { return hasMsgType(msgs, VMXDECK_MSG_SNAPSHOT_END); })
    );
    EXPECT_TRUE(session.isSessionConnected());
    EXPECT_EQ(session.sessionEpoch(), 3U);

    session.stop();
    client.stop();
}

TEST(
    ServerSessionTest,
    DynamicDeviceAndSessionObserverDeltas
)
{
    const auto pMixer = std::make_shared<FakeVolumeMixer>();
    const auto pDev1 =
        std::make_shared<FakeAudioDevice>("Speakers", true, 0.8F, false);
    const auto pSess1 =
        std::make_shared<FakeAudioSession>("Music", 1111U, 0.6F, false);
    pDev1->addFakeSession("music", pSess1);
    pMixer->addFakeDevice("spk", pDev1);

    auto [pServerTransport, pClientTransport] = InMemoryTransport::createPair();
    const auto          pBridge = std::make_shared<VmxBridge>(pMixer);
    ServerSessionConfig cfg;
    cfg.defaultPeakPeriod = 0ms;
    cfg.heartbeatTimeout  = 0ms;

    ServerSession  session(pServerTransport, pBridge, cfg);
    MockWireClient client(pClientTransport);
    ASSERT_TRUE(session.start());
    ASSERT_TRUE(client.start());

    client.sendHello();
    ASSERT_TRUE(
        client.waitUntil([](const auto &msgs)
                         { return hasMsgType(msgs, VMXDECK_MSG_SNAPSHOT_END); })
    );
    client.takeMessages();

    // 1. Dynamically add a 2nd device and a 2nd session.
    const auto pDev2 =
        std::make_shared<FakeAudioDevice>("HDMI", false, 0.5F, false);
    pMixer->addFakeDevice("hdmi", pDev2);
    ASSERT_TRUE(
        client.waitUntil([](const auto &msgs)
                         { return hasMsgType(msgs, VMXDECK_MSG_DEVICE_ADDED); })
    );
    const auto     devAddMsgs = client.takeMessages();
    const uint16_t dev2Handle = devAddMsgs.back().body.deviceAdded.deviceHandle;

    const auto pSess2 =
        std::make_shared<FakeAudioSession>("Browser", 2222U, 0.9F, false);
    pDev2->addFakeSession("browser", pSess2);
    ASSERT_TRUE(client.waitUntil(
        [](const auto &msgs)
        { return hasMsgType(msgs, VMXDECK_MSG_SESSION_ADDED); }
    ));
    const auto     sessAddMsgs = client.takeMessages();
    const uint16_t sess2Handle =
        sessAddMsgs.back().body.sessionAdded.sessionHandle;

    // 2. Emit device deltas covering mute, name, state, and default flags.
    pDev2->emitMute(true);
    pDev2->emitName("HDMI Out");
    pDev2->emitState(vmx::AudioDevice::State::Unplugged);
    pDev2->emitDefault(true);

    ASSERT_TRUE(client.waitUntil(
        [dev2Handle](const auto &msgs)
        {
            uint16_t mask = 0U;
            for (const auto &m : msgs)
            {
                if (m.header.msgType == VMXDECK_MSG_DEVICE_UPDATED &&
                    m.body.deviceUpdated.deviceHandle == dev2Handle)
                {
                    mask = static_cast<uint16_t>(
                        mask | m.body.deviceUpdated.fieldMask
                    );
                }
            }
            const auto want = static_cast<uint16_t>(
                static_cast<unsigned int>(VMXDECK_DEV_FIELD_MUTE) |
                static_cast<unsigned int>(VMXDECK_DEV_FIELD_NAME) |
                static_cast<unsigned int>(VMXDECK_DEV_FIELD_STATE) |
                static_cast<unsigned int>(VMXDECK_DEV_FIELD_DEFAULT)
            );
            return (mask & want) == want;
        }
    ));
    client.takeMessages();

    // 3. Emit session deltas covering name, state, volume, and capability.
    pSess2->emitName("Firefox");
    pSess2->emitState(vmx::AudioSession::State::Inactive);
    pSess2->emitVolume(0.35F);
    pSess2->emitControlCapability(
        vmx::AudioSession::ControlCapability::PendingAuthorization
    );

    ASSERT_TRUE(client.waitUntil(
        [sess2Handle](const auto &msgs)
        {
            uint16_t mask = 0U;
            for (const auto &m : msgs)
            {
                if (m.header.msgType == VMXDECK_MSG_SESSION_UPDATED &&
                    m.body.sessionUpdated.sessionHandle == sess2Handle)
                {
                    mask = static_cast<uint16_t>(
                        mask | m.body.sessionUpdated.fieldMask
                    );
                }
            }
            const auto want = static_cast<uint16_t>(
                static_cast<unsigned int>(VMXDECK_SESS_FIELD_NAME) |
                static_cast<unsigned int>(VMXDECK_SESS_FIELD_STATE) |
                static_cast<unsigned int>(VMXDECK_SESS_FIELD_VOLUME) |
                static_cast<unsigned int>(VMXDECK_SESS_FIELD_CONTROL_CAPABILITY)
            );
            return (mask & want) == want;
        }
    ));
    client.takeMessages();

    // 4. Remove the 2nd device -> DEVICE_REMOVED delta emitted.
    pMixer->removeFakeDevice("hdmi");
    ASSERT_TRUE(client.waitUntil(
        [dev2Handle](const auto &msgs)
        {
            return std::ranges::any_of(
                msgs,
                [dev2Handle](const vmxDeckMessage_t &m)
                {
                    return m.header.msgType == VMXDECK_MSG_DEVICE_REMOVED &&
                           m.body.deviceRemoved.deviceHandle == dev2Handle;
                }
            );
        }
    ));

    session.stop();
    client.stop();
}

TEST(
    ServerSessionTest,
    OffersAndReportsClientInfo
)
{
    const auto pMixer = std::make_shared<FakeVolumeMixer>();
    auto [pServerTransport, pClientTransport] = InMemoryTransport::createPair();
    const auto pBridge = std::make_shared<VmxBridge>(pMixer);

    StatusLog           statusLog;
    ServerSessionConfig cfg;
    cfg.housekeepingTick = 5ms;
    cfg.statusCallback   = statusLog.callback();

    ServerSession  session(pServerTransport, pBridge, cfg);
    MockWireClient client(pClientTransport);
    ASSERT_TRUE(session.start());
    ASSERT_TRUE(client.start());

    client.sendHello();
    ASSERT_TRUE(client.waitUntil([](const std::vector<vmxDeckMessage_t> &msgs)
                                 { return !msgs.empty(); }));
    const auto msgs = client.copyMessages();
    ASSERT_EQ(msgs[0].header.msgType, VMXDECK_MSG_SERVER_HELLO);
    EXPECT_NE(
        msgs[0].body.serverHello.capabilities & VMXDECK_SERVER_CAP_CLIENT_INFO,
        0U
    );
    EXPECT_NE(
        msgs[0].body.serverHello.capabilities & VMXDECK_SERVER_CAP_CLIENT_BOARD,
        0U
    );

    vmxDeckMessage_t info{};
    info.header.msgType                    = VMXDECK_MSG_CLIENT_INFO;
    info.body.clientInfo.firmwareVersion   = 0x00050002U;
    info.body.clientInfo.bootloaderVersion = 0x01000000U;
    info.body.clientInfo.capabilities      = VMXDECK_CLIENT_CAP_BOOTLOADER;
    info.body.clientInfo.bHasBoardInfo     = true;
    info.body.clientInfo.boardId           = 0x0F411B01U;
    (void)client.send(info);

    const auto statuses = statusLog.waitFor(3U);
    ASSERT_EQ(statuses.size(), 3U);
    EXPECT_EQ(statuses[2].kind, SessionStatusKind::ClientInfoReceived);
    EXPECT_EQ(statuses[2].firmwareVersion, 0x00050002U);
    EXPECT_EQ(statuses[2].bootloaderVersion, 0x01000000U);
    EXPECT_EQ(statuses[2].clientCapabilities, VMXDECK_CLIENT_CAP_BOOTLOADER);
    EXPECT_EQ(statuses[2].boardId, 0x0F411B01U);

    session.stop();
    client.stop();
}

TEST(
    ServerSessionTest,
    ReportsLinkAndHandshakeStatus
)
{
    const auto pMixer = std::make_shared<FakeVolumeMixer>();
    pMixer->addFakeDevice(
        "d1", std::make_shared<FakeAudioDevice>("Speakers", true)
    );
    auto [pServerTransport, pClientTransport] = InMemoryTransport::createPair();
    const auto pBridge = std::make_shared<VmxBridge>(pMixer);

    StatusLog           statusLog;
    ServerSessionConfig cfg;
    cfg.housekeepingTick = 5ms;
    cfg.heartbeatTimeout = 250ms;
    cfg.statusCallback   = statusLog.callback();

    ServerSession  session(pServerTransport, pBridge, cfg);
    MockWireClient client(pClientTransport);
    ASSERT_TRUE(session.start());
    ASSERT_TRUE(client.start());

    auto statuses = statusLog.waitFor(1U);
    ASSERT_EQ(statuses.size(), 1U);
    EXPECT_EQ(statuses[0].kind, SessionStatusKind::LinkUp);
    EXPECT_EQ(statuses[0].endpoint, pServerTransport->endpointDescription());

    client.sendHello();
    statuses = statusLog.waitFor(2U);
    ASSERT_EQ(statuses.size(), 2U);
    EXPECT_EQ(statuses[1].kind, SessionStatusKind::SessionOpened);
    EXPECT_EQ(statuses[1].epoch, 1U);

    client.sendHello(); // a re-handshake reports the new epoch
    statuses = statusLog.waitFor(3U);
    ASSERT_EQ(statuses.size(), 3U);
    EXPECT_EQ(statuses[2].kind, SessionStatusKind::SessionOpened);
    EXPECT_EQ(statuses[2].epoch, 2U);

    // Silence ends the session but not the link.
    statuses = statusLog.waitFor(4U);
    ASSERT_EQ(statuses.size(), 4U);
    EXPECT_EQ(statuses[3].kind, SessionStatusKind::SessionClosed);
    EXPECT_EQ(statuses[3].reason, "heartbeat timeout");

    pClientTransport->disconnect("unplugged");
    statuses = statusLog.waitFor(5U);
    ASSERT_EQ(statuses.size(), 5U);
    EXPECT_EQ(statuses[4].kind, SessionStatusKind::LinkDown);
    EXPECT_EQ(statuses[4].reason, "unplugged");

    // A live session closes before its link goes down.
    pClientTransport->connect();
    client.sendHello();
    statuses = statusLog.waitFor(7U);
    ASSERT_EQ(statuses.size(), 7U);
    EXPECT_EQ(statuses[5].kind, SessionStatusKind::LinkUp);
    EXPECT_EQ(statuses[6].epoch, 3U);
    pClientTransport->disconnect("unplugged again");
    statuses = statusLog.waitFor(9U);
    ASSERT_EQ(statuses.size(), 9U);
    EXPECT_EQ(statuses[7].kind, SessionStatusKind::SessionClosed);
    EXPECT_EQ(statuses[7].reason, "transport disconnected: unplugged again");
    EXPECT_EQ(statuses[8].kind, SessionStatusKind::LinkDown);

    session.stop();
    client.stop();
    EXPECT_EQ(statusLog.waitFor(10U, 50ms).size(), 9U)
        << "stop() reports nothing";
}

/* ==== Authentication ====================================================== */

namespace
{

/** @brief A session that requires authentication, and a client for it. */
struct AuthFixture
{
    std::shared_ptr<FakeVolumeMixer> pMixer =
        std::make_shared<FakeVolumeMixer>();
    std::shared_ptr<embr::link::PairingStore> pStore =
        std::make_shared<embr::link::PairingStore>(VMXDECK_PAIRING_FILE_TAG);
    StatusLog                       statusLog;
    std::unique_ptr<ServerSession>  pSession;
    std::unique_ptr<MockWireClient> pClient;

    explicit AuthFixture(
        std::chrono::milliseconds authTimeout = 120s
    )
    {
        pMixer->addFakeDevice(
            "d1",
            std::make_shared<FakeAudioDevice>("Speakers", true, 0.5F, false)
        );
        auto [pServerTransport, pClientTransport] =
            InMemoryTransport::createPair();
        ServerSessionConfig cfg;
        cfg.heartbeatTimeout = 0ms;
        cfg.pPairing         = pStore;
        cfg.bRequireAuth     = true;
        cfg.authTimeout      = authTimeout;
        cfg.maxAuthFailures  = 2U;
        cfg.statusCallback   = statusLog.callback();
        pSession             = std::make_unique<ServerSession>(
            pServerTransport, std::make_shared<VmxBridge>(pMixer), cfg
        );
        pClient = std::make_unique<MockWireClient>(pClientTransport);
        EXPECT_TRUE(pSession->start());
        EXPECT_TRUE(pClient->start());
    }

    ~AuthFixture()
    {
        pSession->stop();
        pClient->stop();
    }

    AuthFixture(const AuthFixture &)            = delete;
    AuthFixture &operator=(const AuthFixture &) = delete;

    /** @brief Waits for the next AUTH_RESULT and returns it. */
    [[nodiscard]] vmxDeckAuthResult_t waitAuthResult() const
    {
        EXPECT_TRUE(pClient->waitUntil(
            [](const auto &msgs)
            { return hasMsgType(msgs, VMXDECK_MSG_AUTH_RESULT); }
        ));
        for (const auto &msg : pClient->takeMessages())
        {
            if (msg.header.msgType == VMXDECK_MSG_AUTH_RESULT)
            {
                return msg.body.authResult;
            }
        }
        return {};
    }

    void sendPair(
        uint32_t code
    ) const
    {
        vmxDeckMessage_t msg{};
        msg.header.msgType = VMXDECK_MSG_PAIR;
        msg.body.pair.code = code;
        vmxDeckCopyName(
            msg.body.pair.name, &msg.body.pair.nameLen, "Tablet", 6U
        );
        (void)pClient->send(msg);
    }

    void sendAuth(
        const embr::link::AccessToken &token
    ) const
    {
        vmxDeckMessage_t msg{};
        msg.header.msgType = VMXDECK_MSG_AUTH;
        std::ranges::copy(token, std::begin(msg.body.auth.token));
        (void)pClient->send(msg);
    }

    bool sawStatus(
        SessionStatusKind kind
    )
    {
        for (int i = 0; i < 40; ++i)
        {
            for (const auto &status : statusLog.waitFor(1U, 50ms))
            {
                if (status.kind == kind)
                {
                    return true;
                }
            }
            std::this_thread::sleep_for(50ms);
        }
        return false;
    }
};

} // namespace

TEST(
    ServerSessionTest,
    UnauthenticatedHelloIsRefused
)
{
    AuthFixture f;
    f.pClient->sendHello();
    ASSERT_TRUE(f.pClient->waitUntil(
        [](const auto &msgs) { return hasMsgType(msgs, VMXDECK_MSG_NACK); }
    ));
    const auto msgs = f.pClient->takeMessages();
    EXPECT_FALSE(hasMsgType(msgs, VMXDECK_MSG_SERVER_HELLO));
    for (const auto &msg : msgs)
    {
        if (msg.header.msgType == VMXDECK_MSG_NACK)
        {
            EXPECT_EQ(msg.body.ack.status, VMXDECK_STATUS_ERR_UNAUTHORIZED);
        }
    }
    EXPECT_FALSE(f.pSession->isSessionConnected());
}

TEST(
    ServerSessionTest,
    PairingThenTokenOpensTheSession
)
{
    AuthFixture f;
    const auto  code = f.pStore->beginPairing();
    ASSERT_TRUE(code.has_value());

    f.sendPair(code->code);
    const auto paired = f.waitAuthResult();
    EXPECT_EQ(paired.status, VMXDECK_STATUS_OK);
    embr::link::AccessToken token{};
    std::ranges::copy(paired.token, token.begin());
    EXPECT_TRUE(f.pStore->authenticate(token).has_value());
    EXPECT_TRUE(f.sawStatus(SessionStatusKind::Authenticated));

    f.pClient->sendHello();
    EXPECT_TRUE(f.pClient->waitUntil(
        [](const auto &msgs)
        { return hasMsgType(msgs, VMXDECK_MSG_SNAPSHOT_END); }
    ));
}

TEST(
    ServerSessionTest,
    ApprovedPairingRequestGetsATokenAndOpensTheSession
)
{
    AuthFixture f;
    EXPECT_FALSE(f.pSession->approvePairing()) << "nothing asked yet";

    vmxDeckMessage_t request{};
    request.header.msgType = VMXDECK_MSG_PAIR_REQUEST;
    vmxDeckCopyName(
        request.body.pair.name, &request.body.pair.nameLen, "Tablet", 6U
    );
    (void)f.pClient->send(request);
    ASSERT_TRUE(f.sawStatus(SessionStatusKind::PairingRequested));

    ASSERT_TRUE(f.pSession->approvePairing());
    const auto approved = f.waitAuthResult();
    EXPECT_EQ(approved.status, VMXDECK_STATUS_OK);
    embr::link::AccessToken token{};
    std::ranges::copy(approved.token, token.begin());
    const auto device = f.pStore->authenticate(token);
    ASSERT_TRUE(device.has_value());
    EXPECT_EQ(device->name, "Tablet");
    EXPECT_FALSE(f.pSession->approvePairing()) << "already in";

    f.pClient->sendHello();
    EXPECT_TRUE(f.pClient->waitUntil(
        [](const auto &msgs)
        { return hasMsgType(msgs, VMXDECK_MSG_SNAPSHOT_END); }
    ));
}

TEST(
    ServerSessionTest,
    SavedTokenAuthenticates
)
{
    AuthFixture f;
    const auto  code = f.pStore->beginPairing();
    ASSERT_TRUE(code.has_value());
    const auto pairing = f.pStore->pair(code->code, "Phone");
    ASSERT_TRUE(pairing.has_value());

    f.sendAuth(pairing->token);
    const auto result = f.waitAuthResult();
    EXPECT_EQ(result.status, VMXDECK_STATUS_OK);
    EXPECT_TRUE(
        std::ranges::all_of(result.token, [](uint8_t b) { return b == 0U; })
    ) << "AUTH does not issue a new token";

    f.pClient->sendHello();
    EXPECT_TRUE(f.pClient->waitUntil(
        [](const auto &msgs)
        { return hasMsgType(msgs, VMXDECK_MSG_SNAPSHOT_END); }
    ));
}

TEST(
    ServerSessionTest,
    RepeatedWrongCredentialsRejectTheClient
)
{
    AuthFixture             f;
    embr::link::AccessToken bogus{};
    bogus.fill(0x5AU);
    f.sendAuth(bogus);
    EXPECT_EQ(f.waitAuthResult().status, VMXDECK_STATUS_ERR_UNAUTHORIZED);
    f.sendPair(123456U);
    EXPECT_EQ(f.waitAuthResult().status, VMXDECK_STATUS_ERR_UNAUTHORIZED);
    EXPECT_TRUE(f.sawStatus(SessionStatusKind::Rejected));
}

TEST(
    ServerSessionTest,
    SilentClientIsRejectedAfterAuthTimeout
)
{
    AuthFixture f(200ms);
    EXPECT_TRUE(f.sawStatus(SessionStatusKind::Rejected));
}

TEST(
    ServerSessionTest,
    ManualHousekeepingAndClockDriveTimeoutsAndPeaks
)
{
    const auto pMixer = std::make_shared<FakeVolumeMixer>();
    const auto pDev   = std::make_shared<FakeAudioDevice>("Speakers", true);
    pMixer->addFakeDevice("d1", pDev);

    std::chrono::steady_clock::time_point now(1000s);

    {
        auto [pServerTransport, pClientTransport] =
            InMemoryTransport::createPair();
        const auto          pBridge = std::make_shared<VmxBridge>(pMixer);
        StatusLog           statusLog;
        ServerSessionConfig cfg;
        cfg.defaultPeakPeriod = 50ms;
        cfg.heartbeatTimeout  = 500ms;
        cfg.clock             = [&now]
        {
            return now;
        };
        cfg.bManualHousekeeping = true;
        cfg.statusCallback      = statusLog.callback();

        ServerSession  session(pServerTransport, pBridge, cfg);
        MockWireClient client(pClientTransport);
        ASSERT_TRUE(session.start());
        ASSERT_TRUE(client.start());

        client.sendHello();
        ASSERT_TRUE(client.waitUntil(
            [](const auto &msgs)
            { return hasMsgType(msgs, VMXDECK_MSG_SNAPSHOT_END); }
        ));
        client.takeMessages();

        pDev->emitPeak(0.5F);
        // VMX reports changes in order: once the volume is here, the bridge has
        // the peak. The clock stands still until then.
        pDev->emitVolume(0.25F);
        ASSERT_TRUE(client.waitUntil(
            [](const auto &msgs)
            { return hasMsgType(msgs, VMXDECK_MSG_DEVICE_UPDATED); }
        ));
        now += 40ms;
        session.runHousekeeping();
        EXPECT_FALSE(hasMsgType(client.copyMessages(), VMXDECK_MSG_PEAK_BATCH));
        now += 20ms;
        session.runHousekeeping();
        EXPECT_TRUE(hasMsgType(client.takeMessages(), VMXDECK_MSG_PEAK_BATCH));
        EXPECT_TRUE(session.isSessionConnected());

        // Advance past heartbeatTimeout -> manual housekeeping drops the session.
        now += 600ms;
        session.runHousekeeping();
        EXPECT_FALSE(session.isSessionConnected());
        const auto statuses = statusLog.waitFor(3U);
        ASSERT_GE(statuses.size(), 3U);
        EXPECT_EQ(statuses.back().kind, SessionStatusKind::SessionClosed);
        EXPECT_EQ(statuses.back().reason, "heartbeat timeout");

        session.stop();
        client.stop();
    }

    // Auth timeout driven by fake clock and manual housekeeping.
    {
        auto [pServerTransport, pClientTransport] =
            InMemoryTransport::createPair();
        StatusLog           statusLog;
        ServerSessionConfig cfg;
        cfg.bRequireAuth = true;
        cfg.authTimeout  = 10s;
        cfg.clock        = [&now]
        {
            return now;
        };
        cfg.bManualHousekeeping = true;
        cfg.statusCallback      = statusLog.callback();

        ServerSession session(
            pServerTransport, std::make_shared<VmxBridge>(pMixer), cfg
        );
        MockWireClient client(pClientTransport);
        ASSERT_TRUE(session.start());
        ASSERT_TRUE(client.start());

        now += 9s;
        session.runHousekeeping();
        EXPECT_EQ(statusLog.waitFor(2U, 20ms).size(), 1U);

        now += 2s;
        session.runHousekeeping();
        const auto statuses = statusLog.waitFor(2U);
        ASSERT_EQ(statuses.size(), 2U);
        EXPECT_EQ(statuses[1].kind, SessionStatusKind::Rejected);

        session.stop();
        client.stop();
    }
}

TEST(
    ServerSessionTest,
    AChangeDuringASnapshotArrivesAfterIt
)
{
    const auto pMixer  = std::make_shared<FakeVolumeMixer>();
    const auto pDevice = std::make_shared<FakeAudioDevice>("Speakers");
    pMixer->addFakeDevice("d1", pDevice);

    auto [pServerTransport, pClientTransport] = InMemoryTransport::createPair();
    // After SERVER_HELLO, the next frame begins the snapshot. It was taken by
    // now, so a change made here isn't in it. Gives the change time to be sent.
    std::shared_ptr<HookedTransport> pHooked;
    std::atomic<bool>                bChanged = false;
    pHooked = std::make_shared<HookedTransport>(
        pServerTransport,
        [&pHooked, &bChanged, &pDevice]
        {
            if ((pHooked->framesSent() != 1) || bChanged.exchange(true))
            {
                return;
            }
            pDevice->emitVolume(0.125F);
            for (int i = 0; (i < 100) && (pHooked->framesSent() == 1); ++i)
            {
                std::this_thread::sleep_for(1ms);
            }
        }
    );
    ServerSession session(
        pHooked, std::make_shared<VmxBridge>(pMixer), ServerSessionConfig{}
    );
    MockWireClient client(pClientTransport);
    ASSERT_TRUE(session.start());
    ASSERT_TRUE(client.start());
    client.sendHello();
    ASSERT_TRUE(client.waitUntil(
        [](const auto &msgs)
        {
            return hasMsgType(msgs, VMXDECK_MSG_SNAPSHOT_END) &&
                   hasMsgType(msgs, VMXDECK_MSG_DEVICE_UPDATED);
        }
    ));

    // The other way round, the snapshot would undo the change on the deck.
    const auto messages = client.takeMessages();
    const auto typeIs   = [](uint8_t type)
    {
        return [type](const vmxDeckMessage_t &msg)
        {
            return msg.header.msgType == type;
        };
    };
    EXPECT_LT(
        std::ranges::find_if(messages, typeIs(VMXDECK_MSG_SNAPSHOT_END)),
        std::ranges::find_if(messages, typeIs(VMXDECK_MSG_DEVICE_UPDATED))
    );
    session.stop();
    client.stop();
}
