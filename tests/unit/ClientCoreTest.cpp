/**
 * @file ClientCoreTest.cpp
 * @brief Unit tests for client_core state mirror, protocol engine, and app
 *        controller.
 */

/* ==== Application Includes ================================================ */
#include <vmx/mock/FakeVolumeMixer.h>

/* ==== Library Includes ==================================================== */
#include <embr/link/transport/InMemoryTransport.h>
#include <gtest/gtest.h>
#include <vmxdeck/client_core/client_app.h>
#include <vmxdeck/client_core/client_proto.h>
#include <vmxdeck/client_core/client_state.h>
#include <vmxdeck/server/ServerSession.h>
#include <vmxdeck/server/VmxBridge.h>
#include <vmxdeck/wire_protocol/codec.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <span>
#include <thread>
#include <vector>

/* ==== Internal Types ====================================================== */

namespace
{

struct CaptureTx
{
    std::vector<vmxDeckMessage_t> sent;
    vmxDeckFrameDecoder_t         rxDec{};

    CaptureTx()
    {
        vmxDeckFrameDecoderInit(&rxDec);
    }

    static void onPacket(
        const uint8_t *pPacket,
        size_t         len,
        void          *pUd
    )
    {
        auto            *pSelf = static_cast<CaptureTx *>(pUd);
        vmxDeckMessage_t msg{};
        ASSERT_EQ(vmxDeckDecodePacket(pPacket, len, &msg), VMXDECK_STATUS_OK);
        pSelf->sent.push_back(msg);
    }

    static bool txFn(
        const uint8_t *pFrame,
        size_t         len,
        void          *pUd
    )
    {
        auto *pSelf = static_cast<CaptureTx *>(pUd);
        vmxDeckFrameDecoderFeed(
            &pSelf->rxDec, pFrame, len, &CaptureTx::onPacket, pSelf
        );
        return true;
    }
};

/* ==== Static Function Implementations ===================================== */

void
feedMessage
(
    vmxDeckClientProto_t   &proto,
    const vmxDeckMessage_t &msg,
    uint32_t                nowMs
)
{
    uint8_t frame[VMXDECK_MAX_ENCODED_FRAME_SIZE];
    size_t  frameLen = 0U;
    ASSERT_EQ(
        vmxDeckEncodeMessage(&msg, frame, sizeof(frame), &frameLen),
        VMXDECK_STATUS_OK
    );
    vmxDeckClientProtoFeedBytes(&proto, frame, frameLen, nowMs);
}

vmxDeckMessage_t
makeDeviceAdded
(
    uint16_t    handle,
    const char *pName,
    bool        bIsDefault,
    uint8_t     volPct,
    bool        bMuted = false
)
{
    vmxDeckMessage_t msg{};
    msg.header.version                = VMXDECK_PROTOCOL_VERSION;
    msg.header.msgType                = VMXDECK_MSG_DEVICE_ADDED;
    msg.body.deviceAdded.deviceHandle = handle;
    msg.body.deviceAdded.state        = VMXDECK_DEVICE_STATE_ACTIVE;
    msg.body.deviceAdded.bIsDefault   = bIsDefault ? 1U : 0U;
    msg.body.deviceAdded.volume       = vmxDeckUq115FromPercent(volPct);
    msg.body.deviceAdded.bIsMuted     = bMuted ? 1U : 0U;
    vmxDeckCopyName(
        msg.body.deviceAdded.name, &msg.body.deviceAdded.nameLen, pName,
        std::strlen(pName)
    );
    return msg;
}

vmxDeckMessage_t
makeSessionAdded
(
    uint16_t                   handle,
    uint16_t                   devHandle,
    const char                *pName,
    uint8_t                    volPct,
    vmxDeckControlCapability_t cap = VMXDECK_CONTROL_FULL
)
{
    vmxDeckMessage_t msg{};
    msg.header.version                      = VMXDECK_PROTOCOL_VERSION;
    msg.header.msgType                      = VMXDECK_MSG_SESSION_ADDED;
    msg.body.sessionAdded.sessionHandle     = handle;
    msg.body.sessionAdded.deviceHandle      = devHandle;
    msg.body.sessionAdded.state             = VMXDECK_SESSION_STATE_ACTIVE;
    msg.body.sessionAdded.controlCapability = static_cast<uint8_t>(cap);
    msg.body.sessionAdded.volume            = vmxDeckUq115FromPercent(volPct);
    vmxDeckCopyName(
        msg.body.sessionAdded.name, &msg.body.sessionAdded.nameLen, pName,
        std::strlen(pName)
    );
    return msg;
}

vmxDeckMessage_t
makeDeviceVolume
(
    uint16_t handle,
    uint8_t  volPct
)
{
    vmxDeckMessage_t msg{};
    msg.header.version                  = VMXDECK_PROTOCOL_VERSION;
    msg.header.msgType                  = VMXDECK_MSG_DEVICE_UPDATED;
    msg.body.deviceUpdated.deviceHandle = handle;
    msg.body.deviceUpdated.fieldMask    = VMXDECK_DEV_FIELD_VOLUME;
    msg.body.deviceUpdated.volume       = vmxDeckUq115FromPercent(volPct);
    return msg;
}

uint8_t
devicePct
(
    vmxDeckClientState_t &state,
    uint16_t              handle
)
{
    return vmxDeckUq115ToPercent(
        vmxDeckClientStateFindDevice(&state, handle)->volume
    );
}

void
performHandshakeAndSnapshot
(
    vmxDeckClientProto_t &proto,
    CaptureTx            &tx,
    uint32_t              nowMs,
    uint32_t              serverCapabilities = 0U
)
{
    vmxDeckClientProtoTick(&proto, nowMs);
    ASSERT_FALSE(tx.sent.empty());
    ASSERT_EQ(tx.sent.back().header.msgType, VMXDECK_MSG_CLIENT_HELLO);

    vmxDeckMessage_t hello{};
    hello.header.version                      = VMXDECK_PROTOCOL_VERSION;
    hello.header.msgType                      = VMXDECK_MSG_SERVER_HELLO;
    hello.body.serverHello.maxFrameSize       = VMXDECK_MAX_ENCODED_FRAME_SIZE;
    hello.body.serverHello.activePeakPeriodMs = 50U;
    hello.body.serverHello.sessionEpoch       = 7U;
    hello.body.serverHello.capabilities       = serverCapabilities;
    feedMessage(proto, hello, nowMs + 5U);
    EXPECT_EQ(proto.linkState, VMXDECK_LINK_SYNCING);

    vmxDeckMessage_t begin{};
    begin.header.version                  = VMXDECK_PROTOCOL_VERSION;
    begin.header.msgType                  = VMXDECK_MSG_SNAPSHOT_BEGIN;
    begin.body.snapshotBegin.snapshotId   = 1U;
    begin.body.snapshotBegin.deviceCount  = 2U;
    begin.body.snapshotBegin.sessionCount = 2U;
    feedMessage(proto, begin, nowMs + 10U);

    // Deliberately send non-default device first to verify deterministic
    // default-first ordering.
    feedMessage(proto, makeDeviceAdded(20U, "HDMI", false, 40U), nowMs + 12U);
    feedMessage(
        proto, makeDeviceAdded(10U, "Speakers", true, 80U), nowMs + 14U
    );
    feedMessage(
        proto, makeSessionAdded(101U, 10U, "Spotify", 60U), nowMs + 16U
    );
    feedMessage(
        proto,
        makeSessionAdded(
            102U, 10U, "ReadOnlyApp", 50U, VMXDECK_CONTROL_UNSUPPORTED
        ),
        nowMs + 18U
    );

    vmxDeckMessage_t end{};
    end.header.version              = VMXDECK_PROTOCOL_VERSION;
    end.header.msgType              = VMXDECK_MSG_SNAPSHOT_END;
    end.body.snapshotEnd.snapshotId = 1U;
    feedMessage(proto, end, nowMs + 20U);
    EXPECT_EQ(proto.linkState, VMXDECK_LINK_READY);
}

} // namespace

/* ==== Tests =============================================================== */

TEST(
    ClientCoreTest,
    ClientHelloCarriesTheCapabilities
)
{
    vmxDeckClientState_t state{};
    vmxDeckClientStateInit(&state);

    CaptureTx            tx;
    vmxDeckClientProto_t proto{};
    vmxDeckClientProtoInit(&proto, &state, &CaptureTx::txFn, &tx);

    // None until the firmware says so: a host sees what older firmware sent.
    vmxDeckClientProtoTick(&proto, 0U);
    ASSERT_EQ(tx.sent.size(), 1U);
    EXPECT_EQ(
        tx.sent[0].body.clientHello.capabilities,
        VMXDECK_CLIENT_CAP_VOLUME_ABOVE_ONE
    );

    vmxDeckClientProtoSetCapabilities(
        &proto, VMXDECK_CLIENT_CAP_BOOTLOADER | VMXDECK_CLIENT_CAP_CONFIRMED
    );
    vmxDeckClientProtoTick(&proto, VMXDECK_CLIENT_HELLO_RETRY_MS);
    ASSERT_EQ(tx.sent.size(), 2U);
    EXPECT_EQ(
        tx.sent[1].body.clientHello.capabilities,
        VMXDECK_CLIENT_CAP_BOOTLOADER | VMXDECK_CLIENT_CAP_CONFIRMED |
            VMXDECK_CLIENT_CAP_VOLUME_ABOVE_ONE
    );
}

TEST(
    ClientCoreTest,
    ClientInfoOnlyWhenTheServerTakesIt
)
{
    for (const bool bServerTakesIt : {false, true})
    {
        vmxDeckClientState_t state{};
        vmxDeckClientStateInit(&state);
        CaptureTx            tx;
        vmxDeckClientProto_t proto{};
        vmxDeckClientProtoInit(&proto, &state, &CaptureTx::txFn, &tx);
        vmxDeckClientProtoSetVersions(&proto, 0x00050002U, 0x01000000U);
        vmxDeckClientProtoSetCapabilities(
            &proto, VMXDECK_CLIENT_CAP_BOOTLOADER
        );

        vmxDeckClientProtoTick(&proto, 0U);
        vmxDeckMessage_t hello{};
        hello.header.version                = VMXDECK_PROTOCOL_VERSION;
        hello.header.msgType                = VMXDECK_MSG_SERVER_HELLO;
        hello.body.serverHello.maxFrameSize = VMXDECK_MAX_ENCODED_FRAME_SIZE;
        hello.body.serverHello.capabilities =
            bServerTakesIt ? VMXDECK_SERVER_CAP_CLIENT_INFO : 0U;
        tx.sent.clear();
        feedMessage(proto, hello, 5U);

        const auto info = std::ranges::find_if(
            tx.sent, [](const vmxDeckMessage_t &m)
            { return m.header.msgType == VMXDECK_MSG_CLIENT_INFO; }
        );
        if (!bServerTakesIt)
        {
            EXPECT_EQ(info, tx.sent.end());
            continue;
        }
        ASSERT_NE(info, tx.sent.end());
        EXPECT_EQ(info->body.clientInfo.firmwareVersion, 0x00050002U);
        EXPECT_EQ(info->body.clientInfo.bootloaderVersion, 0x01000000U);
        EXPECT_EQ(
            info->body.clientInfo.capabilities,
            VMXDECK_CLIENT_CAP_BOOTLOADER | VMXDECK_CLIENT_CAP_VOLUME_ABOVE_ONE
        );
        EXPECT_FALSE(info->body.clientInfo.bHasBoardInfo);
    }
}

TEST(
    ClientCoreTest,
    ClientInfoCarriesTheBoardAndFollowsConfirmation
)
{
    for (const bool bServerTakesBoard : {false, true})
    {
        vmxDeckClientState_t state{};
        vmxDeckClientStateInit(&state);
        CaptureTx            tx;
        vmxDeckClientProto_t proto{};
        vmxDeckClientProtoInit(&proto, &state, &CaptureTx::txFn, &tx);
        vmxDeckClientProtoSetVersions(&proto, 0x00050002U, 0x01000000U);
        vmxDeckClientProtoSetBoard(&proto, 0x0F411B01U);
        vmxDeckClientProtoSetCapabilities(
            &proto, VMXDECK_CLIENT_CAP_BOOTLOADER
        );

        vmxDeckClientProtoTick(&proto, 0U);
        vmxDeckMessage_t hello{};
        hello.header.version                = VMXDECK_PROTOCOL_VERSION;
        hello.header.msgType                = VMXDECK_MSG_SERVER_HELLO;
        hello.body.serverHello.maxFrameSize = VMXDECK_MAX_ENCODED_FRAME_SIZE;
        hello.body.serverHello.capabilities =
            VMXDECK_SERVER_CAP_CLIENT_INFO |
            (bServerTakesBoard ? VMXDECK_SERVER_CAP_CLIENT_BOARD : 0U);
        tx.sent.clear();
        feedMessage(proto, hello, 5U);

        // The image confirms itself while connected.
        vmxDeckClientProtoSetCapabilities(
            &proto, VMXDECK_CLIENT_CAP_BOOTLOADER | VMXDECK_CLIENT_CAP_CONFIRMED
        );

        std::vector<vmxDeckClientInfo_t> infos;
        for (const auto &m : tx.sent)
        {
            if (m.header.msgType == VMXDECK_MSG_CLIENT_INFO)
            {
                infos.push_back(m.body.clientInfo);
            }
        }
        if (!bServerTakesBoard)
        {
            // An older server: the short form, once.
            ASSERT_EQ(infos.size(), 1U);
            EXPECT_FALSE(infos[0].bHasBoardInfo);
            continue;
        }
        ASSERT_EQ(infos.size(), 2U);
        EXPECT_TRUE(infos[0].bHasBoardInfo);
        EXPECT_EQ(infos[0].boardId, 0x0F411B01U);
        EXPECT_EQ(
            infos[0].capabilities,
            VMXDECK_CLIENT_CAP_BOOTLOADER | VMXDECK_CLIENT_CAP_VOLUME_ABOVE_ONE
        );
        EXPECT_EQ(
            infos[1].capabilities, VMXDECK_CLIENT_CAP_BOOTLOADER |
                                       VMXDECK_CLIENT_CAP_CONFIRMED |
                                       VMXDECK_CLIENT_CAP_VOLUME_ABOVE_ONE
        );
    }
}

TEST(
    ClientCoreTest,
    SnapshotOrderingAndSelectionPersistence
)
{
    vmxDeckClientState_t state{};
    vmxDeckClientStateInit(&state);

    CaptureTx            tx;
    vmxDeckClientProto_t proto{};
    vmxDeckClientProtoInit(&proto, &state, &CaptureTx::txFn, &tx);

    performHandshakeAndSnapshot(proto, tx, 100U);

    ASSERT_EQ(state.itemCount, 4U);
    // Order: Default device (10), its sessions (101, 102), then HDMI (20).
    EXPECT_TRUE(state.items[0].bIsDevice);
    EXPECT_EQ(state.items[0].handle, 10U);
    EXPECT_FALSE(state.items[1].bIsDevice);
    EXPECT_EQ(state.items[1].handle, 101U);
    EXPECT_FALSE(state.items[2].bIsDevice);
    EXPECT_EQ(state.items[2].handle, 102U);
    EXPECT_TRUE(state.items[3].bIsDevice);
    EXPECT_EQ(state.items[3].handle, 20U);

    // Move selection to Spotify (handle 101).
    EXPECT_TRUE(vmxDeckClientStateMoveSelection(&state, 1));
    vmxDeckClientItemRef_t sel{};
    ASSERT_TRUE(vmxDeckClientStateGetSelected(&state, &sel));
    EXPECT_FALSE(sel.bIsDevice);
    EXPECT_EQ(sel.handle, 101U);

    // Make HDMI default -> Speakers & Spotify move down, but selection stays
    // pinned to Spotify!
    vmxDeckMessage_t upd{};
    upd.header.version                  = VMXDECK_PROTOCOL_VERSION;
    upd.header.msgType                  = VMXDECK_MSG_DEVICE_UPDATED;
    upd.body.deviceUpdated.deviceHandle = 20U;
    upd.body.deviceUpdated.fieldMask    = VMXDECK_DEV_FIELD_DEFAULT;
    upd.body.deviceUpdated.bIsDefault   = 1U;
    feedMessage(proto, upd, 200U);

    ASSERT_TRUE(vmxDeckClientStateGetSelected(&state, &sel));
    EXPECT_FALSE(sel.bIsDevice);
    EXPECT_EQ(sel.handle, 101U);
}

TEST(
    ClientCoreTest,
    PeakHoldDwellAndDecay
)
{
    vmxDeckClientState_t state{};
    vmxDeckClientStateInit(&state);

    const auto devMsg = makeDeviceAdded(10U, "Speakers", true, 50U);
    EXPECT_TRUE(vmxDeckClientStateApplyMessage(&state, &devMsg));

    vmxDeckMessage_t peak{};
    peak.header.version                   = VMXDECK_PROTOCOL_VERSION;
    peak.header.msgType                   = VMXDECK_MSG_PEAK_BATCH;
    peak.body.peakBatch.count             = 1U;
    peak.body.peakBatch.entries[0].kind   = VMXDECK_PEAK_TARGET_DEVICE;
    peak.body.peakBatch.entries[0].handle = 10U;
    peak.body.peakBatch.entries[0].peak   = VMXDECK_UQ1_15_ONE;
    EXPECT_TRUE(vmxDeckClientStateApplyMessage(&state, &peak));

    auto *pDev = vmxDeckClientStateFindDevice(&state, 10U);
    ASSERT_NE(pDev, nullptr);
    EXPECT_EQ(pDev->peak, VMXDECK_UQ1_15_ONE);
    EXPECT_EQ(pDev->peakHold, VMXDECK_UQ1_15_ONE);

    // Drop instantaneous peak to 0; hold must remain latched during dwell.
    peak.body.peakBatch.entries[0].peak = 0U;
    EXPECT_TRUE(vmxDeckClientStateApplyMessage(&state, &peak));
    EXPECT_FALSE(vmxDeckClientStateTickPeaks(&state, 200U));
    EXPECT_EQ(pDev->peakHold, VMXDECK_UQ1_15_ONE);

    // Advance past dwell -> peak hold decays smoothly toward 0.
    EXPECT_TRUE(vmxDeckClientStateTickPeaks(&state, 400U));
    EXPECT_LT(pDev->peakHold, VMXDECK_UQ1_15_ONE);
    EXPECT_GT(pDev->peakHold, 0U);
}

TEST(
    ClientCoreTest,
    VolumeCoalescingAndTimeoutReconnect
)
{
    vmxDeckClientState_t state{};
    vmxDeckClientStateInit(&state);

    CaptureTx            tx;
    vmxDeckClientProto_t proto{};
    vmxDeckClientProtoInit(&proto, &state, &CaptureTx::txFn, &tx);

    performHandshakeAndSnapshot(proto, tx, 100U);
    tx.sent.clear();

    // Rapid spins inside 40 ms window coalesce into immediate + trailing TX.
    vmxDeckClientProtoRequestVolume(
        &proto, true, 10U, vmxDeckUq115FromPercent(82U), 200U
    );
    vmxDeckClientProtoRequestVolume(
        &proto, true, 10U, vmxDeckUq115FromPercent(84U), 210U
    );
    vmxDeckClientProtoRequestVolume(
        &proto, true, 10U, vmxDeckUq115FromPercent(86U), 220U
    );

    // Local optimistic mirror updates immediately to 86%.
    EXPECT_EQ(
        vmxDeckUq115ToPercent(
            vmxDeckClientStateFindDevice(&state, 10U)->volume
        ),
        86U
    );
    ASSERT_EQ(tx.sent.size(), 1U);
    EXPECT_EQ(vmxDeckUq115ToPercent(tx.sent[0].body.setVolume.volume), 82U);

    // After throttle window elapses, tick flushes final coalesced 86%.
    vmxDeckClientProtoTick(&proto, 245U);
    ASSERT_EQ(tx.sent.size(), 2U);
    EXPECT_EQ(vmxDeckUq115ToPercent(tx.sent[1].body.setVolume.volume), 86U);

    // Silence past LINK_TIMEOUT_MS triggers reconnect & CLIENT_HELLO.
    tx.sent.clear();
    EXPECT_TRUE(vmxDeckClientProtoTick(&proto, 7000U));
    EXPECT_EQ(proto.linkState, VMXDECK_LINK_HANDSHAKING);
    EXPECT_EQ(state.deviceCount, 0U);
    ASSERT_FALSE(tx.sent.empty());
    EXPECT_EQ(tx.sent.back().header.msgType, VMXDECK_MSG_CLIENT_HELLO);

    vmxDeckClientDiag_t diag{};
    vmxDeckClientProtoGetDiag(&proto, &diag);
    EXPECT_EQ(diag.reconnects, 1U);
}

TEST(
    ClientCoreTest,
    VolumeHoldKeepsLocalValueAgainstStaleEchoes
)
{
    vmxDeckClientState_t state{};
    vmxDeckClientStateInit(&state);
    CaptureTx            tx;
    vmxDeckClientProto_t proto{};
    vmxDeckClientProtoInit(&proto, &state, &CaptureTx::txFn, &tx);
    performHandshakeAndSnapshot(proto, tx, 100U);

    // The user drags Speakers (80%) down to 70%; the host's echoes of the
    // earlier values arrive while the gesture is still going.
    vmxDeckClientProtoRequestVolume(
        &proto, true, 10U, vmxDeckUq115FromPercent(75U), 200U
    );
    vmxDeckClientProtoRequestVolume(
        &proto, true, 10U, vmxDeckUq115FromPercent(70U), 210U
    );
    feedMessage(proto, makeDeviceVolume(10U, 75U), 220U);
    EXPECT_EQ(devicePct(state, 10U), 70U)
        << "a stale echo must not pull the control back";

    // Another device's update is not held.
    feedMessage(proto, makeDeviceVolume(20U, 55U), 225U);
    EXPECT_EQ(devicePct(state, 20U), 55U);

    // The echo of the held value ends the hold; later host changes show.
    vmxDeckClientProtoTick(&proto, 260U);
    feedMessage(proto, makeDeviceVolume(10U, 70U), 270U);
    EXPECT_FALSE(proto.bVolHeld);
    feedMessage(proto, makeDeviceVolume(10U, 30U), 280U);
    EXPECT_EQ(devicePct(state, 10U), 30U);
}

TEST(
    ClientCoreTest,
    VolumeHoldTimesOutToTheHostsValue
)
{
    vmxDeckClientState_t state{};
    vmxDeckClientStateInit(&state);
    CaptureTx            tx;
    vmxDeckClientProto_t proto{};
    vmxDeckClientProtoInit(&proto, &state, &CaptureTx::txFn, &tx);
    performHandshakeAndSnapshot(proto, tx, 100U);

    // The host settles somewhere else (it clamped, or another client won).
    vmxDeckClientProtoRequestVolume(
        &proto, true, 10U, vmxDeckUq115FromPercent(90U), 200U
    );
    feedMessage(proto, makeDeviceVolume(10U, 85U), 220U);
    EXPECT_EQ(devicePct(state, 10U), 90U);

    const uint32_t revision = state.revision;
    EXPECT_FALSE(
        vmxDeckClientProtoTick(&proto, 200U + VMXDECK_CLIENT_VOL_HOLD_MS - 1U)
    );
    EXPECT_EQ(devicePct(state, 10U), 90U);
    EXPECT_TRUE(
        vmxDeckClientProtoTick(&proto, 200U + VMXDECK_CLIENT_VOL_HOLD_MS)
    );
    EXPECT_EQ(devicePct(state, 10U), 85U)
        << "after the hold the host's value wins";
    EXPECT_NE(state.revision, revision);
}

TEST(
    ClientCoreTest,
    EncoderDetentsBuildOnTheLocalValueNotLateEchoes
)
{
    vmxDeckClientState_t state{};
    vmxDeckClientStateInit(&state);
    CaptureTx            tx;
    vmxDeckClientProto_t proto{};
    vmxDeckClientProtoInit(&proto, &state, &CaptureTx::txFn, &tx);
    performHandshakeAndSnapshot(proto, tx, 100U);

    vmxDeckClientApp_t app{};
    vmxDeckClientAppInit(&app);
    const uint8_t step = vmxDeckClientAppVolStepPct(&app);

    // Speakers is selected first (default device). Turn down one detent at
    // a time, with each echo arriving a detent late, as over a slow link.
    uint32_t      now   = 200U;
    const uint8_t start = devicePct(state, 10U);
    for (int i = 1; i <= 5; ++i)
    {
        const vmxDeckInputEvent_t ev{
            .kind  = VMXDECK_INPUT_VOL_DELTA,
            .delta = -1,
        };
        (void)vmxDeckClientAppHandleInput(&app, &proto, &ev, now);
        if (i > 1)
        {
            feedMessage(
                proto,
                makeDeviceVolume(
                    10U, static_cast<uint8_t>(start - (step * (i - 1)))
                ),
                now + 1U
            );
        }
        now += 50U;
        vmxDeckClientProtoTick(&proto, now);
    }
    EXPECT_EQ(devicePct(state, 10U), start - (step * 5))
        << "no detent lost to a late echo";
}

namespace
{

/** @brief A deck with "Speakers" (handle 10, 80 %) selected. */
struct KnobRig
{
    explicit KnobRig(
        uint32_t serverCapabilities
    )
    {
        vmxDeckClientStateInit(&state);
        vmxDeckClientProtoInit(&proto, &state, &CaptureTx::txFn, &tx);
        vmxDeckClientAppInit(&app);
        performHandshakeAndSnapshot(proto, tx, 100U, serverCapabilities);
    }

    /** @brief The last volume sent to the host; 0 for none. */
    [[nodiscard]] vmxDeckUq115_t lastSent() const
    {
        vmxDeckUq115_t volume = 0U;
        for (const vmxDeckMessage_t &msg : tx.sent)
        {
            if (msg.header.msgType == VMXDECK_MSG_SET_DEVICE_VOLUME)
            {
                volume = msg.body.setVolume.volume;
            }
        }
        return volume;
    }

    /** @brief Time passes on a live link. */
    void pass(
        uint32_t ms
    )
    {
        now += ms;
        vmxDeckMessage_t pong{};
        pong.header.msgType = VMXDECK_MSG_PONG;
        feedMessage(proto, pong, now);
        vmxDeckClientProtoTick(&proto, now);
    }

    /** @brief Another program sets the volume. */
    void hostSets(
        uint8_t percent
    )
    {
        pass(VMXDECK_CLIENT_VOL_HOLD_MS); // The deck lets go of its own value
        feedMessage(proto, makeDeviceVolume(10U, percent), now);
    }

    /** @brief Turns the knob by @p clicks after @p pauseMs; returns the volume. */
    uint8_t turn(
        int8_t   clicks,
        uint32_t pauseMs
    )
    {
        pass(pauseMs);
        const vmxDeckInputEvent_t ev{
            .kind  = VMXDECK_INPUT_VOL_DELTA,
            .delta = clicks,
        };
        (void)vmxDeckClientAppHandleInput(&app, &proto, &ev, now);
        return devicePct(state, 10U);
    }

    vmxDeckClientState_t state{};
    CaptureTx            tx;
    vmxDeckClientProto_t proto{};
    vmxDeckClientApp_t   app{};
    uint32_t             now = 200U;
};

} // namespace

TEST(
    ClientCoreTest,
    KnobStopsAtOneHundredPercentUntilItRests
)
{
    KnobRig rig(VMXDECK_SERVER_CAP_VOLUME_ABOVE_ONE);
    EXPECT_EQ(rig.turn(9, 50U), 98U);
    EXPECT_EQ(rig.turn(5, 50U), 100U) << "a fast turn doesn't overshoot";
    for (int i = 0; i < 10; ++i)
    {
        EXPECT_EQ(rig.turn(1, 100U), 100U) << "still the same turn";
    }
    EXPECT_EQ(rig.turn(1, VMXDECK_APP_VOLUME_STOP_MS), 102U);
    EXPECT_EQ(rig.turn(1, 10U), 104U) << "past the stop it turns freely";
    EXPECT_EQ(rig.turn(100, 10U), 150U);
    EXPECT_EQ(rig.turn(1, 1000U), 150U);
    rig.pass(VMXDECK_CLIENT_VOL_COALESCE_MS);
    EXPECT_EQ(rig.lastSent(), VMXDECK_VOLUME_LIMIT_ABOVE_ONE);
    EXPECT_EQ(rig.turn(-20, 10U), 110U) << "down has no stop";
    EXPECT_EQ(rig.turn(-20, 10U), 70U);
}

TEST(
    ClientCoreTest,
    WithoutTheOptionLoudVolumesShowButOnlyGoDown
)
{
    KnobRig rig(0U);
    EXPECT_EQ(rig.turn(20, 50U), 100U);
    EXPECT_EQ(rig.turn(1, 1000U), 100U);

    rig.hostSets(130U);
    EXPECT_EQ(devicePct(rig.state, 10U), 130U) << "shown as it is";
    rig.tx.sent.clear();
    EXPECT_EQ(rig.turn(1, 1000U), 130U);
    EXPECT_EQ(rig.lastSent(), 0U) << "up does nothing";
    EXPECT_EQ(rig.turn(-1, 1000U), 100U)
        << "down leaves the loud range at once";
    rig.pass(VMXDECK_CLIENT_VOL_COALESCE_MS);
    EXPECT_EQ(rig.lastSent(), VMXDECK_UQ1_15_ONE);
}

TEST(
    ClientCoreTest,
    PercentConversionsAreExactAboveOneHundred
)
{
    for (unsigned int percent = 0U; percent < 200U; ++percent)
    {
        const auto pct = static_cast<uint8_t>(percent);
        EXPECT_EQ(vmxDeckUq115ToPercent(vmxDeckUq115FromPercent(pct)), pct);
    }
    EXPECT_EQ(vmxDeckUq115FromPercent(150U), VMXDECK_VOLUME_LIMIT_ABOVE_ONE);
    EXPECT_EQ(vmxDeckUq115FromPercent(255U), 0xFFFFU);
}

TEST(
    ClientCoreTest,
    AppModesSettingsReadOnlyGuardAndSleep
)
{
    vmxDeckClientState_t state{};
    vmxDeckClientStateInit(&state);

    CaptureTx            tx;
    vmxDeckClientProto_t proto{};
    vmxDeckClientProtoInit(&proto, &state, &CaptureTx::txFn, &tx);

    vmxDeckClientApp_t app{};
    vmxDeckClientAppInit(&app);

    performHandshakeAndSnapshot(proto, tx, 100U);
    tx.sent.clear();

    // Navigate to ReadOnlyApp (index 2) -> volume/mute must be ignored.
    vmxDeckInputEvent_t ev{.kind = VMXDECK_INPUT_NAV_DELTA, .delta = 2};
    auto act = vmxDeckClientAppHandleInput(&app, &proto, &ev, 300U);
    EXPECT_TRUE(act.bUiDirty);

    ev  = {.kind = VMXDECK_INPUT_VOL_DELTA, .delta = 3};
    act = vmxDeckClientAppHandleInput(&app, &proto, &ev, 310U);
    EXPECT_FALSE(act.bUiDirty);
    EXPECT_TRUE(tx.sent.empty());

    ev  = {.kind = VMXDECK_INPUT_MUTE_PRESS, .delta = 0};
    act = vmxDeckClientAppHandleInput(&app, &proto, &ev, 320U);
    EXPECT_FALSE(act.bUiDirty);
    EXPECT_TRUE(tx.sent.empty());

    // Cycle modes to SETTINGS (3 presses: MIXER -> FOCUS -> FADER -> SETTINGS).
    for (int i = 0; i < 3; ++i)
    {
        ev  = {.kind = VMXDECK_INPUT_MODE_PRESS, .delta = 0};
        act = vmxDeckClientAppHandleInput(
            &app, &proto, &ev, 330U + static_cast<uint32_t>(i)
        );
        EXPECT_TRUE(act.bFullRedraw);
    }
    EXPECT_EQ(app.mode, VMXDECK_APP_MODE_SETTINGS);

    // Change Peak Rate (row 0) from 50ms (idx 1) to 100ms (idx 2).
    ev  = {.kind = VMXDECK_INPUT_VOL_DELTA, .delta = 1};
    act = vmxDeckClientAppHandleInput(&app, &proto, &ev, 350U);
    EXPECT_TRUE(act.bUiDirty);
    EXPECT_EQ(vmxDeckClientAppPeakPeriodMs(&app), 100U);
    ASSERT_EQ(tx.sent.size(), 1U);
    EXPECT_EQ(tx.sent[0].header.msgType, VMXDECK_MSG_SET_PEAK_PERIOD);
    EXPECT_EQ(tx.sent[0].body.setPeakPeriod.periodMs, 100U);

    // Navigate to Backlight (row 2) and dim by 20%.
    ev = {.kind = VMXDECK_INPUT_NAV_DELTA, .delta = 2};
    vmxDeckClientAppHandleInput(&app, &proto, &ev, 360U);
    ev  = {.kind = VMXDECK_INPUT_VOL_DELTA, .delta = -2};
    act = vmxDeckClientAppHandleInput(&app, &proto, &ev, 370U);
    EXPECT_TRUE(act.bBacklightChanged);
    EXPECT_EQ(act.effectiveBacklightPct, 80U);

    // Long press Encoder 2 -> Sleep (0% backlight); next input wakes without
    // changing mode!
    ev  = {.kind = VMXDECK_INPUT_MODE_LONG_PRESS, .delta = 0};
    act = vmxDeckClientAppHandleInput(&app, &proto, &ev, 400U);
    EXPECT_TRUE(app.bDisplaySleeping);
    EXPECT_TRUE(act.bBacklightChanged);
    EXPECT_EQ(act.effectiveBacklightPct, 0U);

    ev  = {.kind = VMXDECK_INPUT_MODE_PRESS, .delta = 0};
    act = vmxDeckClientAppHandleInput(&app, &proto, &ev, 500U);
    EXPECT_FALSE(app.bDisplaySleeping);
    EXPECT_EQ(app.mode, VMXDECK_APP_MODE_SETTINGS);
    EXPECT_EQ(act.effectiveBacklightPct, 80U);
}

TEST(
    ClientCoreTest,
    SaysHelloAgainWhenASnapshotNeverEnds
)
{
    vmxDeckClientState_t state{};
    vmxDeckClientStateInit(&state);
    CaptureTx            tx;
    vmxDeckClientProto_t proto{};
    vmxDeckClientProtoInit(&proto, &state, &CaptureTx::txFn, &tx);

    vmxDeckMessage_t msg{};
    msg.header.version = VMXDECK_PROTOCOL_VERSION;
    msg.header.msgType = VMXDECK_MSG_SERVER_HELLO;
    feedMessage(proto, msg, 1000U);
    msg                               = {};
    msg.header.version                = VMXDECK_PROTOCOL_VERSION;
    msg.header.msgType                = VMXDECK_MSG_SNAPSHOT_BEGIN;
    msg.body.snapshotBegin.snapshotId = 1U;
    feedMessage(proto, msg, 1100U);
    tx.sent.clear();

    // SNAPSHOT_END is lost, but peaks keep coming, so the link looks alive.
    msg                                  = {};
    msg.header.version                   = VMXDECK_PROTOCOL_VERSION;
    msg.header.msgType                   = VMXDECK_MSG_PEAK_BATCH;
    msg.body.peakBatch.count             = 1U;
    msg.body.peakBatch.entries[0]        = {};
    msg.body.peakBatch.entries[0].handle = 10U;
    for (uint32_t nowMs = 1150U; nowMs < 2100U; nowMs += 50U)
    {
        feedMessage(proto, msg, nowMs);
        (void)vmxDeckClientProtoTick(&proto, nowMs);
        ASSERT_TRUE(tx.sent.empty());
        ASSERT_EQ(proto.linkState, VMXDECK_LINK_SYNCING);
    }

    // A second after the snapshot began, the deck says hello, once a second.
    std::vector<uint32_t> helloAt;
    for (uint32_t nowMs = 2100U; nowMs < 4100U; nowMs += 25U)
    {
        feedMessage(proto, msg, nowMs);
        (void)vmxDeckClientProtoTick(&proto, nowMs);
        for (const auto &sent : tx.sent)
        {
            EXPECT_EQ(sent.header.msgType, VMXDECK_MSG_CLIENT_HELLO);
            helloAt.push_back(nowMs);
        }
        tx.sent.clear();
    }
    EXPECT_EQ(helloAt, (std::vector<uint32_t>{2100U, 3100U}));

    performHandshakeAndSnapshot(proto, tx, 4100U);
    EXPECT_EQ(proto.linkState, VMXDECK_LINK_READY);
}

TEST(
    ClientCoreTest,
    AsksForASnapshotAgainWhenItemsAreMissing
)
{
    vmxDeckClientState_t state{};
    vmxDeckClientStateInit(&state);
    CaptureTx            tx;
    vmxDeckClientProto_t proto{};
    vmxDeckClientProtoInit(&proto, &state, &CaptureTx::txFn, &tx);

    // A snapshot that announces two sessions and brings @p sessions.
    const auto feedSnapshot = [&proto](int sessions, uint32_t nowMs)
    {
        vmxDeckMessage_t msg{};
        msg.header.version                  = VMXDECK_PROTOCOL_VERSION;
        msg.header.msgType                  = VMXDECK_MSG_SNAPSHOT_BEGIN;
        msg.body.snapshotBegin.snapshotId   = nowMs;
        msg.body.snapshotBegin.deviceCount  = 1U;
        msg.body.snapshotBegin.sessionCount = 2U;
        feedMessage(proto, msg, nowMs);
        feedMessage(proto, makeDeviceAdded(10U, "Speakers", true, 80U), nowMs);
        for (int i = 0; i < sessions; ++i)
        {
            const auto handle = static_cast<uint16_t>(101 + i);
            feedMessage(
                proto, makeSessionAdded(handle, 10U, "App", 60U), nowMs
            );
        }
        msg                             = {};
        msg.header.version              = VMXDECK_PROTOCOL_VERSION;
        msg.header.msgType              = VMXDECK_MSG_SNAPSHOT_END;
        msg.body.snapshotEnd.snapshotId = nowMs;
        feedMessage(proto, msg, nowMs);
    };
    // Ticks for a second and a half, and counts the requests.
    const auto requestsAfter = [&proto, &tx](uint32_t nowMs)
    {
        tx.sent.clear();
        for (uint32_t t = 0U; t <= 1500U; t += 25U)
        {
            (void)vmxDeckClientProtoTick(&proto, nowMs + t);
        }
        return std::ranges::count_if(
            tx.sent, [](const auto &msg)
            { return msg.header.msgType == VMXDECK_MSG_REQUEST_SNAPSHOT; }
        );
    };

    vmxDeckMessage_t hello{};
    hello.header.version = VMXDECK_PROTOCOL_VERSION;
    hello.header.msgType = VMXDECK_MSG_SERVER_HELLO;
    feedMessage(proto, hello, 900U);

    // One is missing: the deck works, and asks once.
    feedSnapshot(1, 1000U);
    EXPECT_EQ(proto.linkState, VMXDECK_LINK_READY);
    EXPECT_EQ(state.sessionCount, 1U);
    EXPECT_EQ(requestsAfter(1000U), 1);

    // The next one is whole.
    feedSnapshot(2, 2600U);
    EXPECT_EQ(state.sessionCount, 2U);
    EXPECT_EQ(requestsAfter(2600U), 0);

    // A server that never sends what it announces is asked three times.
    for (uint32_t i = 0U; i < 5U; ++i)
    {
        const uint32_t nowMs = 5000U + (i * 1600U);
        feedSnapshot(1, nowMs);
        EXPECT_EQ(proto.linkState, VMXDECK_LINK_READY);
        EXPECT_EQ(requestsAfter(nowMs), (i < 3U) ? 1 : 0) << i;
    }
}

TEST(
    ClientCoreTest,
    InstantDisconnectOnServerGoodbyeAndDtrDrop
)
{
    vmxDeckClientState_t state{};
    vmxDeckClientStateInit(&state);

    CaptureTx            tx;
    vmxDeckClientProto_t proto{};
    vmxDeckClientProtoInit(&proto, &state, &CaptureTx::txFn, &tx);

    performHandshakeAndSnapshot(proto, tx, 100U);
    ASSERT_EQ(proto.linkState, VMXDECK_LINK_READY);
    ASSERT_GT(state.deviceCount, 0U);
    tx.sent.clear();

    // 1. Explicit SERVER_GOODBYE disconnects immediately and clears state.
    vmxDeckMessage_t bye{};
    bye.header.version = VMXDECK_PROTOCOL_VERSION;
    bye.header.msgType = VMXDECK_MSG_SERVER_GOODBYE;
    feedMessage(proto, bye, 150U);

    EXPECT_EQ(proto.linkState, VMXDECK_LINK_DISCONNECTED);
    EXPECT_EQ(state.deviceCount, 0U);
    EXPECT_EQ(proto.diag.reconnects, 1U);

    // Immediate hello request (e.g. USB DTR rising edge) sends CLIENT_HELLO.
    EXPECT_TRUE(vmxDeckClientProtoRequestHelloNow(&proto, 155U));
    EXPECT_EQ(proto.linkState, VMXDECK_LINK_HANDSHAKING);
    ASSERT_EQ(tx.sent.size(), 1U);
    EXPECT_EQ(tx.sent[0].header.msgType, VMXDECK_MSG_CLIENT_HELLO);

    // 2. Re-sync, then simulate hardware DTR drop.
    performHandshakeAndSnapshot(proto, tx, 200U);
    ASSERT_EQ(proto.linkState, VMXDECK_LINK_READY);
    ASSERT_GT(state.deviceCount, 0U);

    EXPECT_TRUE(vmxDeckClientProtoNotifyLinkDown(&proto, 250U));
    EXPECT_EQ(proto.linkState, VMXDECK_LINK_DISCONNECTED);
    EXPECT_EQ(state.deviceCount, 0U);
    EXPECT_EQ(proto.diag.reconnects, 2U);

    // Idempotent when already disconnected.
    EXPECT_FALSE(vmxDeckClientProtoNotifyLinkDown(&proto, 260U));
    EXPECT_EQ(proto.diag.reconnects, 2U);
}

TEST(
    ClientCoreTest,
    SessionAndDeviceUpdateRemovalAndDirectProtoCommands
)
{
    vmxDeckClientState_t state{};
    vmxDeckClientStateInit(&state);

    CaptureTx            tx;
    vmxDeckClientProto_t proto{};
    vmxDeckClientProtoInit(&proto, &state, &CaptureTx::txFn, &tx);

    vmxDeckClientApp_t app{};
    vmxDeckClientAppInit(&app);

    performHandshakeAndSnapshot(proto, tx, 100U);
    tx.sent.clear();

    // Verify const lookups before/after SESSION_UPDATED delta.
    EXPECT_EQ(vmxDeckClientStateFindDeviceConst(&state, 9999U), nullptr);
    EXPECT_EQ(vmxDeckClientStateFindSessionConst(&state, 9999U), nullptr);
    ASSERT_NE(vmxDeckClientStateFindDeviceConst(&state, 10U), nullptr);

    vmxDeckMessage_t sessUpd{};
    sessUpd.header.version                    = VMXDECK_PROTOCOL_VERSION;
    sessUpd.header.msgType                    = VMXDECK_MSG_SESSION_UPDATED;
    sessUpd.body.sessionUpdated.sessionHandle = 101U;
    sessUpd.body.sessionUpdated.fieldMask     = static_cast<uint8_t>(
        static_cast<unsigned int>(VMXDECK_SESS_FIELD_VOLUME) |
        static_cast<unsigned int>(VMXDECK_SESS_FIELD_MUTE) |
        static_cast<unsigned int>(VMXDECK_SESS_FIELD_STATE) |
        static_cast<unsigned int>(VMXDECK_SESS_FIELD_CONTROL_CAPABILITY) |
        static_cast<unsigned int>(VMXDECK_SESS_FIELD_NAME)
    );
    sessUpd.body.sessionUpdated.volume   = vmxDeckUq115FromPercent(35U);
    sessUpd.body.sessionUpdated.bIsMuted = 1U;
    sessUpd.body.sessionUpdated.state    = VMXDECK_SESSION_STATE_INACTIVE;
    sessUpd.body.sessionUpdated.controlCapability =
        VMXDECK_CONTROL_PENDING_AUTH;
    vmxDeckCopyName(
        sessUpd.body.sessionUpdated.name, &sessUpd.body.sessionUpdated.nameLen,
        "Spotify Beta", 12U
    );
    feedMessage(proto, sessUpd, 200U);

    const auto *pSessConst = vmxDeckClientStateFindSessionConst(&state, 101U);
    ASSERT_NE(pSessConst, nullptr);
    EXPECT_EQ(vmxDeckUq115ToPercent(pSessConst->volume), 35U);
    EXPECT_EQ(pSessConst->bIsMuted, 1U);
    EXPECT_EQ(pSessConst->state, VMXDECK_SESSION_STATE_INACTIVE);
    EXPECT_EQ(pSessConst->controlCapability, VMXDECK_CONTROL_PENDING_AUTH);
    EXPECT_STREQ(pSessConst->name, "Spotify Beta");

    // Remove session 102 and device 20; remaining device 10 and session 101
    // stay intact and selected.
    vmxDeckMessage_t sessRem{};
    sessRem.header.version                    = VMXDECK_PROTOCOL_VERSION;
    sessRem.header.msgType                    = VMXDECK_MSG_SESSION_REMOVED;
    sessRem.body.sessionRemoved.sessionHandle = 102U;
    feedMessage(proto, sessRem, 210U);
    EXPECT_EQ(state.sessionCount, 1U);

    vmxDeckMessage_t devRem{};
    devRem.header.version                  = VMXDECK_PROTOCOL_VERSION;
    devRem.header.msgType                  = VMXDECK_MSG_DEVICE_REMOVED;
    devRem.body.deviceRemoved.deviceHandle = 20U;
    feedMessage(proto, devRem, 220U);
    EXPECT_EQ(state.deviceCount, 1U);
    EXPECT_EQ(state.itemCount, 2U);
    EXPECT_TRUE(state.bHasSelection);

    // Direct mute command updates optimistic local mirror + transmits frame.
    ASSERT_TRUE(vmxDeckClientProtoSendMute(&proto, true, 10U, true));
    EXPECT_EQ(vmxDeckClientStateFindDeviceConst(&state, 10U)->bIsMuted, 1U);
    ASSERT_FALSE(tx.sent.empty());
    EXPECT_EQ(tx.sent.back().header.msgType, VMXDECK_MSG_SET_DEVICE_MUTE);
    tx.sent.clear();

    // Cycle to SETTINGS -> RESYNC (row 3) -> short mute press sends
    // REQUEST_SNAPSHOT.
    for (int i = 0; i < 3; ++i)
    {
        const vmxDeckInputEvent_t modeEv{
            .kind  = VMXDECK_INPUT_MODE_PRESS,
            .delta = 0,
        };
        (void)vmxDeckClientAppHandleInput(
            &app, &proto, &modeEv, 230U + static_cast<uint32_t>(i)
        );
    }
    ASSERT_EQ(app.mode, VMXDECK_APP_MODE_SETTINGS);

    const vmxDeckInputEvent_t navResync{
        .kind  = VMXDECK_INPUT_NAV_DELTA,
        .delta = 3,
    };
    (void)vmxDeckClientAppHandleInput(&app, &proto, &navResync, 240U);
    const vmxDeckInputEvent_t triggerResync{
        .kind  = VMXDECK_INPUT_MUTE_PRESS,
        .delta = 0,
    };
    const auto resyncAct =
        vmxDeckClientAppHandleInput(&app, &proto, &triggerResync, 245U);
    EXPECT_TRUE(resyncAct.bUiDirty);
    ASSERT_FALSE(tx.sent.empty());
    EXPECT_EQ(tx.sent.back().header.msgType, VMXDECK_MSG_REQUEST_SNAPSHOT);
    tx.sent.clear();

    // Cycle to DIAGNOSTICS -> toggle page scroll -> mute press sends PING.
    const vmxDeckInputEvent_t diagModeEv{
        .kind  = VMXDECK_INPUT_MODE_PRESS,
        .delta = 0,
    };
    (void)vmxDeckClientAppHandleInput(&app, &proto, &diagModeEv, 250U);
    ASSERT_EQ(app.mode, VMXDECK_APP_MODE_DIAGNOSTICS);

    const vmxDeckInputEvent_t diagDown{
        .kind  = VMXDECK_INPUT_NAV_DELTA,
        .delta = 1,
    };
    EXPECT_TRUE(
        vmxDeckClientAppHandleInput(&app, &proto, &diagDown, 255U).bUiDirty
    );
    EXPECT_EQ(app.diagScroll, 1U);
    EXPECT_TRUE(
        vmxDeckClientAppHandleInput(&app, &proto, &diagDown, 256U).bUiDirty
    );
    EXPECT_EQ(app.diagScroll, 2U);
    EXPECT_TRUE(
        vmxDeckClientAppHandleInput(&app, &proto, &diagDown, 256U).bUiDirty
    );
    EXPECT_EQ(app.diagScroll, 3U);
    EXPECT_TRUE(
        vmxDeckClientAppHandleInput(&app, &proto, &diagDown, 256U).bUiDirty
    );
    EXPECT_EQ(app.diagScroll, 4U);
    // The last page: further turns stay put.
    EXPECT_FALSE(
        vmxDeckClientAppHandleInput(&app, &proto, &diagDown, 257U).bUiDirty
    );
    EXPECT_EQ(app.diagScroll, 4U);
    const vmxDeckInputEvent_t diagUp{
        .kind  = VMXDECK_INPUT_NAV_DELTA,
        .delta = -1,
    };
    EXPECT_TRUE(
        vmxDeckClientAppHandleInput(&app, &proto, &diagUp, 257U).bUiDirty
    );
    EXPECT_TRUE(
        vmxDeckClientAppHandleInput(&app, &proto, &diagUp, 258U).bUiDirty
    );
    EXPECT_TRUE(
        vmxDeckClientAppHandleInput(&app, &proto, &diagUp, 259U).bUiDirty
    );
    EXPECT_TRUE(
        vmxDeckClientAppHandleInput(&app, &proto, &diagUp, 260U).bUiDirty
    );
    EXPECT_EQ(app.diagScroll, 0U);

    const vmxDeckInputEvent_t diagPing{
        .kind  = VMXDECK_INPUT_MUTE_PRESS,
        .delta = 0,
    };
    EXPECT_TRUE(
        vmxDeckClientAppHandleInput(&app, &proto, &diagPing, 300U).bUiDirty
    );
    ASSERT_FALSE(tx.sent.empty());
    EXPECT_EQ(tx.sent.back().header.msgType, VMXDECK_MSG_PING);
    EXPECT_EQ(tx.sent.back().body.pingPong.timestampMs, 300U);

    vmxDeckMessage_t pong{};
    pong.header.version            = VMXDECK_PROTOCOL_VERSION;
    pong.header.msgType            = VMXDECK_MSG_PONG;
    pong.body.pingPong.timestampMs = 300U;
    feedMessage(proto, pong, 312U);
    EXPECT_EQ(proto.diag.lastRttMs, 12U);
}

TEST(
    ClientCoreTest,
    InProcessC11ClientInteropsWithCppServerSession
)
{
    using namespace std::chrono_literals;
    using embr::link::InMemoryTransport;
    using embr::link::TransportCallbacks;
    using vmx::mock::FakeAudioDevice;
    using vmx::mock::FakeAudioSession;
    using vmx::mock::FakeVolumeMixer;
    using vmxdeck::server::ServerSession;
    using vmxdeck::server::ServerSessionConfig;
    using vmxdeck::server::VmxBridge;

    const auto pMixer = std::make_shared<FakeVolumeMixer>();
    const auto pDev =
        std::make_shared<FakeAudioDevice>("Monitors", true, 0.70F, false);
    const auto pSess =
        std::make_shared<FakeAudioSession>("DAW", 4444U, 0.50F, false);
    pDev->addFakeSession("daw", pSess);
    pMixer->addFakeDevice("mon", pDev);

    auto [pServerTransport, pClientTransport] = InMemoryTransport::createPair();
    pClientTransport->setMaxReceiveChunkSize(1U);

    const auto          pBridge = std::make_shared<VmxBridge>(pMixer);
    ServerSessionConfig srvCfg;
    srvCfg.defaultPeakPeriod = 0ms;
    srvCfg.heartbeatTimeout  = 0ms;

    ServerSession server(pServerTransport, pBridge, srvCfg);

    std::mutex              rxMutex;
    std::condition_variable rxCv;
    std::vector<uint8_t>    rxPending;
    vmxDeckClientState_t    state{};
    vmxDeckClientStateInit(&state);
    vmxDeckClientProto_t proto{};
    vmxDeckClientApp_t   app{};
    vmxDeckClientAppInit(&app);

    struct TransportCtx
    {
        std::shared_ptr<InMemoryTransport> pTransport;
    } txCtx{pClientTransport};

    const auto c11Tx = [](const uint8_t *pFrame, size_t frameLen,
                          void *pUd) -> bool
    {
        const auto *pCtx = static_cast<const TransportCtx *>(pUd);
        return pCtx->pTransport->send(
            std::span<const uint8_t>(pFrame, frameLen)
        );
    };

    vmxDeckClientProtoInit(&proto, &state, c11Tx, &txCtx);

    pClientTransport->setCallbacks(
        TransportCallbacks{
            .onConnected    = [] {},
            .onDisconnected = [](const std::string &) {},
            .onBytesReceived =
                [&](std::span<const uint8_t> data)
            {
                {
                    const std::scoped_lock lock(rxMutex);
                    rxPending.insert(rxPending.end(), data.begin(), data.end());
                }
                rxCv.notify_all();
            },
        }
    );

    uint32_t   clockMs   = 100U;
    const auto pumpUntil = [&](const auto &pred) -> bool
    {
        const auto deadline = std::chrono::steady_clock::now() + 2000ms;
        while (!pred())
        {
            std::vector<uint8_t> chunk;
            {
                std::unique_lock<std::mutex> lock(rxMutex);
                if (rxPending.empty())
                {
                    if (!rxCv.wait_until(
                            lock, deadline, [&] { return !rxPending.empty(); }
                        ))
                    {
                        return pred();
                    }
                }
                chunk.swap(rxPending);
            }
            clockMs += 2U;
            vmxDeckClientProtoFeedBytes(
                &proto, chunk.data(), chunk.size(), clockMs
            );
        }
        return true;
    };

    ASSERT_TRUE(server.start());
    ASSERT_TRUE(pClientTransport->start());

    // Drive C11 CLIENT_HELLO across InMemoryTransport to C++20 ServerSession.
    vmxDeckClientProtoTick(&proto, 100U);

    ASSERT_TRUE(pumpUntil(
        [&]
        {
            return proto.linkState == VMXDECK_LINK_READY &&
                   state.deviceCount == 1U && state.sessionCount == 1U;
        }
    ));

    // Drive C11 input controller -> optimistic update + wire commands -> C++20
    // ServerSession -> vmx::mock fake backend + ACK back to C11 client.
    const vmxDeckInputEvent_t muteEv{
        .kind  = VMXDECK_INPUT_MUTE_PRESS,
        .delta = 0,
    };
    (void)vmxDeckClientAppHandleInput(&app, &proto, &muteEv, 200U);
    const vmxDeckInputEvent_t volEv{
        .kind  = VMXDECK_INPUT_VOL_DELTA,
        .delta = -2,
    };
    (void)vmxDeckClientAppHandleInput(&app, &proto, &volEv, 210U);

    ASSERT_TRUE(pumpUntil([&] { return proto.diag.acksOk >= 2U; }));

    EXPECT_TRUE(pDev->isMuted());
    EXPECT_LT(pDev->getVolume(), 0.70F);

    pClientTransport->stop();
    server.stop();
}

TEST(
    ClientCoreTest,
    ReconnectsAfterTheHostDropsItsSessionWhileAsleep
)
{
    using namespace std::chrono_literals;
    using embr::link::InMemoryTransport;
    using embr::link::TransportCallbacks;
    using vmx::mock::FakeAudioDevice;
    using vmx::mock::FakeAudioSession;
    using vmx::mock::FakeVolumeMixer;
    using vmxdeck::server::ServerSession;
    using vmxdeck::server::ServerSessionConfig;
    using vmxdeck::server::VmxBridge;

    const auto pMixer = std::make_shared<FakeVolumeMixer>();
    const auto pDev =
        std::make_shared<FakeAudioDevice>("Monitors", true, 0.70F, false);
    const auto pSess =
        std::make_shared<FakeAudioSession>("DAW", 4444U, 0.50F, false);
    pDev->addFakeSession("daw", pSess);
    pMixer->addFakeDevice("mon", pDev);

    auto [pServerTransport, pClientTransport] = InMemoryTransport::createPair();

    const auto          pBridge = std::make_shared<VmxBridge>(pMixer);
    ServerSessionConfig srvCfg;
    srvCfg.defaultPeakPeriod = 0ms;
    srvCfg.heartbeatTimeout  = 300ms;
    srvCfg.housekeepingTick  = 10ms;

    ServerSession server(pServerTransport, pBridge, srvCfg);

    std::mutex              rxMutex;
    std::condition_variable rxCv;
    std::vector<uint8_t>    rxPending;
    vmxDeckClientState_t    state{};
    vmxDeckClientStateInit(&state);
    vmxDeckClientProto_t proto{};
    vmxDeckClientApp_t   app{};
    vmxDeckClientAppInit(&app);

    struct TransportCtx
    {
        std::shared_ptr<InMemoryTransport> pTransport;
    } txCtx{pClientTransport};

    const auto c11Tx = [](const uint8_t *pFrame, size_t frameLen,
                          void *pUd) -> bool
    {
        const auto *pCtx = static_cast<const TransportCtx *>(pUd);
        return pCtx->pTransport->send(
            std::span<const uint8_t>(pFrame, frameLen)
        );
    };

    vmxDeckClientProtoInit(&proto, &state, c11Tx, &txCtx);

    pClientTransport->setCallbacks(
        TransportCallbacks{
            .onConnected    = [] {},
            .onDisconnected = [](const std::string &) {},
            .onBytesReceived =
                [&](std::span<const uint8_t> data)
            {
                {
                    const std::scoped_lock lock(rxMutex);
                    rxPending.insert(rxPending.end(), data.begin(), data.end());
                }
                rxCv.notify_all();
            },
        }
    );

    uint32_t   clockMs   = 100U;
    auto       waitFor   = 2000ms;
    const auto pumpUntil = [&](const auto &pred) -> bool
    {
        const auto deadline = std::chrono::steady_clock::now() + waitFor;
        while (!pred())
        {
            std::vector<uint8_t> chunk;
            {
                std::unique_lock<std::mutex> lock(rxMutex);
                if (rxPending.empty())
                {
                    if (!rxCv.wait_until(
                            lock, deadline, [&] { return !rxPending.empty(); }
                        ))
                    {
                        return pred();
                    }
                }
                chunk.swap(rxPending);
            }
            clockMs += 2U;
            vmxDeckClientProtoFeedBytes(
                &proto, chunk.data(), chunk.size(), clockMs
            );
        }
        return true;
    };

    ASSERT_TRUE(server.start());
    ASSERT_TRUE(pClientTransport->start());
    vmxDeckClientProtoTick(&proto, clockMs);
    ASSERT_TRUE(pumpUntil([&]
                          { return proto.linkState == VMXDECK_LINK_READY; }));
    EXPECT_EQ(server.sessionEpoch(), 1U);

    // The computer sleeps: the client is silent past the heartbeat timeout,
    // so the host drops the session. The client never noticed.
    const auto deadline = std::chrono::steady_clock::now() + 2s;
    while (server.isSessionConnected() &&
           (std::chrono::steady_clock::now() < deadline))
    {
        std::this_thread::sleep_for(20ms);
    }
    ASSERT_FALSE(server.isSessionConnected());
    {
        const std::scoped_lock lock(rxMutex);
        rxPending.clear();
    }
    EXPECT_EQ(proto.linkState, VMXDECK_LINK_READY);

    // On waking it pings as usual; the host's goodbye sends it back through
    // the handshake, and the session is live again. Each wait ends as soon as
    // it is: the client says nothing more, and after the host's 300 ms
    // heartbeat timeout it would drop the new session too.
    const auto reconnected = [&]
    {
        return (server.sessionEpoch() >= 2U) &&
               (proto.linkState == VMXDECK_LINK_READY);
    };
    for (int i = 0; (i < 20) && !reconnected(); ++i)
    {
        clockMs += VMXDECK_CLIENT_PING_INTERVAL_MS;
        vmxDeckClientProtoTick(&proto, clockMs);
        waitFor = 100ms;
        (void)pumpUntil(reconnected);
        waitFor = 2000ms;
    }
    EXPECT_EQ(server.sessionEpoch(), 2U);
    EXPECT_TRUE(pumpUntil([&]
                          { return proto.linkState == VMXDECK_LINK_READY; }));
    EXPECT_TRUE(server.isSessionConnected());

    pClientTransport->stop();
    server.stop();
}

TEST(
    ClientCoreTest,
    ResyncsAfterUsbSuspendAndResume
)
{
    using namespace std::chrono_literals;
    using embr::link::InMemoryTransport;
    using embr::link::TransportCallbacks;
    using vmx::mock::FakeAudioDevice;
    using vmx::mock::FakeAudioSession;
    using vmx::mock::FakeVolumeMixer;
    using vmxdeck::server::ServerSession;
    using vmxdeck::server::ServerSessionConfig;
    using vmxdeck::server::VmxBridge;

    // The deck's USB driver turns bus suspend into a link down and resume
    // (with the port still open) into an immediate hello. Whether the host's
    // session lapsed meanwhile (a long sleep) or not (a short one), the deck
    // must end up synced on a new session.
    for (const bool bHostTimesOut : {true, false})
    {
        SCOPED_TRACE(
            bHostTimesOut ? "host session lapsed" : "host session live"
        );
        const auto pMixer = std::make_shared<FakeVolumeMixer>();
        const auto pDev =
            std::make_shared<FakeAudioDevice>("Monitors", true, 0.70F, false);
        const auto pSess =
            std::make_shared<FakeAudioSession>("DAW", 4444U, 0.50F, false);
        pDev->addFakeSession("daw", pSess);
        pMixer->addFakeDevice("mon", pDev);

        auto [pServerTransport, pClientTransport] =
            InMemoryTransport::createPair();

        const auto          pBridge = std::make_shared<VmxBridge>(pMixer);
        ServerSessionConfig srvCfg;
        srvCfg.defaultPeakPeriod = 0ms;
        srvCfg.heartbeatTimeout  = 300ms;
        srvCfg.housekeepingTick  = 10ms;

        ServerSession server(pServerTransport, pBridge, srvCfg);

        std::mutex              rxMutex;
        std::condition_variable rxCv;
        std::vector<uint8_t>    rxPending;
        vmxDeckClientState_t    state{};
        vmxDeckClientStateInit(&state);
        vmxDeckClientProto_t proto{};
        vmxDeckClientApp_t   app{};
        vmxDeckClientAppInit(&app);

        struct TransportCtx
        {
            std::shared_ptr<InMemoryTransport> pTransport;
        } txCtx{pClientTransport};

        const auto c11Tx = [](const uint8_t *pFrame, size_t frameLen,
                              void *pUd) -> bool
        {
            const auto *pCtx = static_cast<const TransportCtx *>(pUd);
            return pCtx->pTransport->send(
                std::span<const uint8_t>(pFrame, frameLen)
            );
        };

        vmxDeckClientProtoInit(&proto, &state, c11Tx, &txCtx);

        pClientTransport->setCallbacks(
            TransportCallbacks{
                .onConnected    = [] {},
                .onDisconnected = [](const std::string &) {},
                .onBytesReceived =
                    [&](std::span<const uint8_t> data)
                {
                    {
                        const std::scoped_lock lock(rxMutex);
                        rxPending.insert(
                            rxPending.end(), data.begin(), data.end()
                        );
                    }
                    rxCv.notify_all();
                },
            }
        );

        uint32_t   clockMs   = 100U;
        auto       waitFor   = 2000ms;
        const auto pumpUntil = [&](const auto &pred) -> bool
        {
            const auto deadline = std::chrono::steady_clock::now() + waitFor;
            while (!pred())
            {
                std::vector<uint8_t> chunk;
                {
                    std::unique_lock<std::mutex> lock(rxMutex);
                    if (rxPending.empty())
                    {
                        if (!rxCv.wait_until(
                                lock, deadline,
                                [&] { return !rxPending.empty(); }
                            ))
                        {
                            return pred();
                        }
                    }
                    chunk.swap(rxPending);
                }
                clockMs += 2U;
                vmxDeckClientProtoFeedBytes(
                    &proto, chunk.data(), chunk.size(), clockMs
                );
            }
            return true;
        };

        ASSERT_TRUE(server.start());
        ASSERT_TRUE(pClientTransport->start());
        vmxDeckClientProtoTick(&proto, clockMs);
        ASSERT_TRUE(
            pumpUntil([&] { return proto.linkState == VMXDECK_LINK_READY; })
        );
        ASSERT_EQ(server.sessionEpoch(), 1U);

        // Suspend: the driver reports the bus gone; the deck stops talking.
        EXPECT_TRUE(vmxDeckClientProtoNotifyLinkDown(&proto, clockMs));
        EXPECT_EQ(proto.linkState, VMXDECK_LINK_DISCONNECTED);
        if (bHostTimesOut)
        {
            const auto deadline = std::chrono::steady_clock::now() + 2s;
            while (server.isSessionConnected() &&
                   (std::chrono::steady_clock::now() < deadline))
            {
                std::this_thread::sleep_for(20ms);
            }
            ASSERT_FALSE(server.isSessionConnected());
        }
        else
        {
            EXPECT_TRUE(server.isSessionConnected());
        }

        // Resume with the port still open: hello at once, new session.
        clockMs += 10U;
        EXPECT_TRUE(vmxDeckClientProtoRequestHelloNow(&proto, clockMs));
        EXPECT_TRUE(pumpUntil(
            [&]
            {
                return (proto.linkState == VMXDECK_LINK_READY) &&
                       (server.sessionEpoch() == 2U);
            }
        ));
        EXPECT_TRUE(server.isSessionConnected());

        pClientTransport->stop();
        server.stop();
    }
}

TEST(
    ClientCoreTest,
    PairsWhenTheHostRequiresIt
)
{
    vmxDeckClientState_t state{};
    vmxDeckClientStateInit(&state);
    CaptureTx            tx;
    vmxDeckClientProto_t proto{};
    vmxDeckClientProtoInit(&proto, &state, &CaptureTx::txFn, &tx);

    // The host refuses the hello: pairing required, and hellos pause.
    (void)vmxDeckClientProtoTick(&proto, 100U);
    ASSERT_EQ(tx.sent.size(), 1U);
    vmxDeckMessage_t nack{};
    nack.header.version      = VMXDECK_PROTOCOL_VERSION;
    nack.header.msgType      = VMXDECK_MSG_NACK;
    nack.body.ack.refMsgType = VMXDECK_MSG_CLIENT_HELLO;
    nack.body.ack.status     = VMXDECK_STATUS_ERR_UNAUTHORIZED;
    feedMessage(proto, nack, 110U);
    EXPECT_EQ(proto.authState, VMXDECK_AUTH_REQUIRED);
    (void)vmxDeckClientProtoTick(&proto, 5000U);
    EXPECT_EQ(tx.sent.size(), 1U) << "no hello retries while unpaired";

    // Asking for approval leaves the client waiting, code form and all.
    tx.sent.clear();
    ASSERT_TRUE(vmxDeckClientProtoSendPairRequest(&proto, "Deck", 4U));
    ASSERT_EQ(tx.sent.size(), 1U);
    EXPECT_EQ(tx.sent[0].header.msgType, VMXDECK_MSG_PAIR_REQUEST);
    EXPECT_STREQ(tx.sent[0].body.pair.name, "Deck");
    EXPECT_EQ(proto.authState, VMXDECK_AUTH_REQUIRED);

    // Pairing: PAIR goes out, then the host's token comes back.
    tx.sent.clear();
    ASSERT_TRUE(vmxDeckClientProtoSendPair(&proto, 123456U, "Deck", 4U, 5100U));
    ASSERT_EQ(tx.sent.size(), 1U);
    EXPECT_EQ(tx.sent[0].header.msgType, VMXDECK_MSG_PAIR);
    EXPECT_EQ(tx.sent[0].body.pair.code, 123456U);
    EXPECT_STREQ(tx.sent[0].body.pair.name, "Deck");
    EXPECT_EQ(proto.authState, VMXDECK_AUTH_PENDING);

    vmxDeckMessage_t result{};
    result.header.version           = VMXDECK_PROTOCOL_VERSION;
    result.header.msgType           = VMXDECK_MSG_AUTH_RESULT;
    result.body.authResult.status   = VMXDECK_STATUS_OK;
    result.body.authResult.token[0] = 0x42U;
    feedMessage(proto, result, 5110U);
    EXPECT_EQ(proto.authState, VMXDECK_AUTH_OK);
    EXPECT_TRUE(proto.bTokenIssued);
    EXPECT_EQ(proto.issuedToken[0], 0x42U);
    ASSERT_EQ(tx.sent.size(), 2U);
    EXPECT_EQ(tx.sent[1].header.msgType, VMXDECK_MSG_CLIENT_HELLO)
        << "the handshake follows at once";

    // A refused token asks for pairing again.
    uint8_t token[VMXDECK_TOKEN_SIZE] = {};
    ASSERT_TRUE(vmxDeckClientProtoSendAuth(&proto, token, 5200U));
    EXPECT_EQ(tx.sent.back().header.msgType, VMXDECK_MSG_AUTH);
    result.body.authResult.status = VMXDECK_STATUS_ERR_UNAUTHORIZED;
    feedMessage(proto, result, 5210U);
    EXPECT_EQ(proto.authState, VMXDECK_AUTH_REQUIRED);

    // The link dropping forgets it all.
    (void)vmxDeckClientProtoNotifyLinkDown(&proto, 5300U);
    EXPECT_EQ(proto.authState, VMXDECK_AUTH_NONE);
}
