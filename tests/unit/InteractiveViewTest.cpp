/**
 * @file InteractiveViewTest.cpp
 * @brief Snapshot, input, row-building, and offscreen runner tests for the
 *        interactive FTXUI `server_test_client` front-end.
 */

/* ==== Application Includes ================================================ */
#include "InteractiveRunner.h"
#include "InteractiveState.h"
#include "MixerRows.h"

/* ==== Library Includes ==================================================== */
#include <embr/link/transport/ITransport.h>
#include <embr/link/transport/InMemoryTransport.h>
#include <embr/link/transport/TcpClientTransport.h>
#include <gtest/gtest.h>
#include <vmx/PeakRate.h>
#include <vmx/mock/FakeVolumeMixer.h>
#include <vmxdeck/server/ServerSession.h>
#include <vmxdeck/server/VmxBridge.h>
#include <vmxdeck/server_test_client/ClientModel.h>
#include <vmxdeck/wire_protocol/codec.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <ios>
#include <iterator>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using namespace std::chrono_literals;
using embr::link::InMemoryTransport;
using embr::link::ITransport;
using embr::link::TcpClientTransport;
using embr::link::TransportCallbacks;
using vmx::mock::FakeAudioDevice;
using vmx::mock::FakeAudioSession;
using vmx::mock::FakeVolumeMixer;
using vmxdeck::server::ServerSession;
using vmxdeck::server::ServerSessionConfig;
using vmxdeck::server::VmxBridge;
using vmxdeck::server_test_client::buildMixerRows;
using vmxdeck::server_test_client::ClientCallbacks;
using vmxdeck::server_test_client::ClientModel;
using vmxdeck::server_test_client::ClientModelConfig;
using vmxdeck::server_test_client::ClientSnapshot;
using vmxdeck::server_test_client::ClientState;
using vmxdeck::server_test_client::DeviceInfo;
using vmxdeck::server_test_client::dispatchInteractiveInput;
using vmxdeck::server_test_client::InteractiveEvent;
using vmxdeck::server_test_client::InteractiveOffscreenDriver;
using vmxdeck::server_test_client::InteractiveState;
using vmxdeck::server_test_client::MixerRow;
using vmxdeck::server_test_client::ProtocolEvent;
using vmxdeck::server_test_client::renderInteractiveText;
using vmxdeck::server_test_client::resolveSelection;
using vmxdeck::server_test_client::runInteractiveOffscreen;
using vmxdeck::server_test_client::SelectionKey;
using vmxdeck::server_test_client::SessionInfo;
using vmxdeck::server_test_client::toPercent;
using vmxdeck::server_test_client::truncateLabel;

/* ==== Internal Types ====================================================== */

struct ModelWaiter
{
    std::mutex              mutex;
    std::condition_variable cv;
    int                     updates = 0;

    void notify()
    {
        {
            const std::scoped_lock lock(mutex);
            ++updates;
        }
        cv.notify_all();
    }

    bool waitUntil(
        const ClientModel                                 &model,
        const std::function<bool(const ClientSnapshot &)> &pred,
        std::chrono::milliseconds                          timeout = 2000ms
    )
    {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (true)
        {
            if (pred(model.snapshot()))
            {
                return true;
            }
            std::unique_lock<std::mutex> lock(mutex);
            const int                    seen = updates;
            if (!cv.wait_until(
                    lock, deadline, [this, seen] { return updates != seen; }
                ))
            {
                return pred(model.snapshot());
            }
        }
    }
};

class FailingStartTransport final : public ITransport
{
  public:
    void setCallbacks(
        TransportCallbacks /*callbacks*/
    ) override
    {
    }
    bool start() override
    {
        return false;
    }
    void stop() override
    {
    }
    bool send(
        std::span<const uint8_t> /*data*/
    ) override
    {
        return false;
    }
    [[nodiscard]] bool isConnected() const override
    {
        return false;
    }
    [[nodiscard]] std::string endpointDescription() const override
    {
        return "fail://test";
    }
};

struct MockHostRig
{
    std::shared_ptr<FakeVolumeMixer>   pMixer;
    std::shared_ptr<FakeAudioDevice>   pDev;
    std::shared_ptr<FakeAudioSession>  pSess;
    std::shared_ptr<InMemoryTransport> pServerTransport;
    std::shared_ptr<InMemoryTransport> pClientTransport;
    std::unique_ptr<ServerSession>     pServer;
    std::unique_ptr<ClientModel>       pClient;
    ModelWaiter                        waiter;

    MockHostRig()
    {
        pMixer = std::make_shared<FakeVolumeMixer>();
        pDev   = std::make_shared<FakeAudioDevice>(
            "Studio Monitors", true, 0.75F, false
        );
        pSess = std::make_shared<FakeAudioSession>("DAW", 4242U, 0.50F, false);
        pDev->addFakeSession("daw-1", pSess);
        pMixer->addFakeDevice("monitors", pDev);

        auto pair        = InMemoryTransport::createPair();
        pServerTransport = std::move(pair.first);
        pClientTransport = std::move(pair.second);

        ServerSessionConfig srvCfg;
        srvCfg.defaultPeakPeriod = 125ms;
        srvCfg.housekeepingTick  = 10ms;
        srvCfg.heartbeatTimeout  = 0ms;

        ClientModelConfig cliCfg;
        cliCfg.requestedPeakPeriodMs = 125U;
        cliCfg.pingInterval          = 0ms;
        cliCfg.heartbeatTimeout      = 0ms;
        cliCfg.housekeepingTick      = 10ms;

        pServer = std::make_unique<ServerSession>(
            pServerTransport, std::make_shared<VmxBridge>(pMixer), srvCfg
        );
        pClient = std::make_unique<ClientModel>(pClientTransport, cliCfg);
    }

    ~MockHostRig()
    {
        pClient->stop();
        pServer->stop();
    }

    MockHostRig(const MockHostRig &)            = delete;
    MockHostRig &operator=(const MockHostRig &) = delete;

    void attachWaiter()
    {
        pClient->setCallbacks(
            ClientCallbacks{
                .onStateChanged     = [this](ClientState) { waiter.notify(); },
                .onModelUpdated     = [this] { waiter.notify(); },
                .onSnapshotComplete = [this](uint32_t, size_t, size_t)
                { waiter.notify(); },
                .onProtocolEvent = [this](const ProtocolEvent &)
                { waiter.notify(); },
            }
        );
    }
};

/* ==== Forward Declarations ================================================ */

bool        shouldUpdateSnapshots();
std::string normalizeNewlines(const std::string &text);
void expectMatchesSnapshot(const std::string &name, const std::string &actual);
ClientSnapshot makeFixedSnapshot();
size_t         countLines(const std::string &text);

/* ==== Static Function Implementations ===================================== */

bool
shouldUpdateSnapshots()
{
    const char *pEnv = std::getenv("VMXDECK_UPDATE_SNAPSHOTS");
    return (pEnv != nullptr) && (std::string_view(pEnv) == "1");
}

std::string
normalizeNewlines
(
    const std::string &text
)
{
    std::string out;
    out.reserve(text.size());
    for (const char ch : text)
    {
        if (ch != '\r')
        {
            out.push_back(ch);
        }
    }
    return out;
}

/**
 * @brief @p text with the block elements (U+2580 to U+259F) the gauges are
 *        drawn with as spaces.
 *
 * FTXUI draws gauges one way on Windows (full and half blocks) and another
 * elsewhere (eighths), and the bars' cells differ between them. The snapshots
 * check the layout and the printed percentages on every platform; the bars'
 * cells are left to the gauge itself.
 */
std::string
blankBlockElements
(
    const std::string &text
)
{
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i)
    {
        const auto byte = [&text](size_t at)
        {
            return static_cast<unsigned char>(text[at]);
        };
        if ((i + 2 < text.size()) && (byte(i) == 0xE2U) &&
            (byte(i + 1) == 0x96U) && (byte(i + 2) >= 0x80U) &&
            (byte(i + 2) <= 0x9FU))
        {
            out.push_back(' ');
            i += 2;
            continue;
        }
        out.push_back(text[i]);
    }
    return out;
}

void
expectMatchesSnapshot
(
    const std::string &name,
    const std::string &actual
)
{
    const std::filesystem::path dir(VMXDECK_SNAPSHOTS_DIR);
    const std::filesystem::path path = dir / (name + ".txt");

    if (shouldUpdateSnapshots())
    {
        std::filesystem::create_directories(dir);
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        ASSERT_TRUE(out.is_open()) << "Failed to open " << path.string();
        out.write(actual.data(), static_cast<std::streamsize>(actual.size()));
        ASSERT_TRUE(out.good()) << "Failed to write " << path.string();
        return;
    }

    std::ifstream in(path, std::ios::binary);
    ASSERT_TRUE(in.is_open())
        << "Missing snapshot file " << path.string()
        << " (run with VMXDECK_UPDATE_SNAPSHOTS=1 to generate)";
    const std::string expected = normalizeNewlines(
        std::string(
            (std::istreambuf_iterator<char>(in)),
            std::istreambuf_iterator<char>()
        )
    );
    EXPECT_EQ(blankBlockElements(actual), blankBlockElements(expected))
        << "Snapshot mismatch for " << path.string()
        << " (run with VMXDECK_UPDATE_SNAPSHOTS=1 to update)";
}

ClientSnapshot
makeFixedSnapshot()
{
    ClientSnapshot snap;
    snap.state    = ClientState::Connected;
    snap.endpoint = "tcp://127.0.0.1:9000";

    snap.stats.sessionEpoch       = 3U;
    snap.stats.activePeakPeriodMs = 125U;
    snap.stats.lastRttMs          = 4;
    snap.stats.framesTx           = 42U;
    snap.stats.framesRx           = 108U;
    snap.stats.peakBatchesRx      = 19U;
    snap.stats.snapshotsCompleted = 2U;
    snap.stats.acksReceived       = 11U;
    snap.stats.nacksReceived      = 1U;
    snap.stats.crcErrors          = 0U;
    snap.stats.cobsErrors         = 0U;

    DeviceInfo monitors;
    monitors.handle     = 1U;
    monitors.name       = "Studio Monitors";
    monitors.state      = VMXDECK_DEVICE_STATE_ACTIVE;
    monitors.bIsDefault = true;
    monitors.volume     = vmxDeckUq115FromFloat(0.75F);
    monitors.bIsMuted   = false;
    monitors.peak       = vmxDeckUq115FromFloat(0.90F);
    snap.devices.push_back(monitors);

    DeviceInfo headset;
    headset.handle     = 2U;
    headset.name       = "USB Headset";
    headset.state      = VMXDECK_DEVICE_STATE_ACTIVE;
    headset.bIsDefault = false;
    headset.volume     = vmxDeckUq115FromFloat(0.50F);
    headset.bIsMuted   = true;
    headset.peak       = vmxDeckUq115FromFloat(0.65F);
    snap.devices.push_back(headset);

    SessionInfo spotify;
    spotify.handle            = 10U;
    spotify.deviceHandle      = 1U;
    spotify.processId         = 1234U;
    spotify.name              = "Spotify";
    spotify.state             = VMXDECK_SESSION_STATE_ACTIVE;
    spotify.controlCapability = VMXDECK_CONTROL_FULL;
    spotify.bIsSystemSounds   = false;
    spotify.volume            = vmxDeckUq115FromFloat(0.60F);
    spotify.bIsMuted          = false;
    spotify.peak              = vmxDeckUq115FromFloat(0.30F);
    snap.sessions.push_back(spotify);

    SessionInfo sysSounds;
    sysSounds.handle            = 11U;
    sysSounds.deviceHandle      = 1U;
    sysSounds.processId         = 0U;
    sysSounds.name              = "System Sounds";
    sysSounds.state             = VMXDECK_SESSION_STATE_ACTIVE;
    sysSounds.controlCapability = VMXDECK_CONTROL_UNSUPPORTED;
    sysSounds.bIsSystemSounds   = true;
    sysSounds.volume            = VMXDECK_UQ1_15_ONE;
    sysSounds.bIsMuted          = false;
    sysSounds.peak              = VMXDECK_UQ1_15_ZERO;
    snap.sessions.push_back(sysSounds);

    SessionInfo discord;
    discord.handle            = 12U;
    discord.deviceHandle      = 2U;
    discord.processId         = 5678U;
    discord.name              = "Discord Voice Chat Long Application Name";
    discord.state             = VMXDECK_SESSION_STATE_ACTIVE;
    discord.controlCapability = VMXDECK_CONTROL_FULL;
    discord.bIsSystemSounds   = false;
    discord.volume            = vmxDeckUq115FromFloat(0.25F);
    discord.bIsMuted          = true;
    discord.peak              = VMXDECK_UQ1_15_ZERO;
    snap.sessions.push_back(discord);

    snap.recentEvents = {
        {
            .timestamp = "12:00:00.001",
            .direction = "SYS",
            .msgType   = "CONNECT",
            .detail    = "tcp://127.0.0.1:9000",
        },
        {
            .timestamp = "12:00:00.005",
            .direction = "TX",
            .msgType   = "CLIENT_HELLO",
            .detail    = "peak=125ms",
        },
        {
            .timestamp = "12:00:00.008",
            .direction = "RX",
            .msgType   = "SNAPSHOT_BEGIN",
            .detail    = "id=1",
        },
        {
            .timestamp = "12:00:00.012",
            .direction = "RX",
            .msgType   = "SNAPSHOT_END",
            .detail    = "devices=2 sessions=3",
        },
        {
            .timestamp = "12:00:00.020",
            .direction = "RX",
            .msgType   = "ACK",
            .detail    = "cmd=SET_DEVICE_VOLUME",
        },
        {
            .timestamp = "12:00:00.025",
            .direction = "RX",
            .msgType   = "NACK",
            .detail    = "status=UNSUPPORTED",
        },
        {
            .timestamp = "12:00:00.030",
            .direction = "RX",
            .msgType   = "PONG",
            .detail    = "rtt=4ms",
        },
    };

    return snap;
}

size_t
countLines
(
    const std::string &text
)
{
    return static_cast<size_t>(std::ranges::count(text, '\n'));
}

} // namespace

/* ==== Tests =============================================================== */

TEST(
    InteractiveViewTest,
    MixerRowsHelpersFormatAndClampValues
)
{
    EXPECT_EQ(toPercent(VMXDECK_UQ1_15_ZERO), 0U);
    EXPECT_EQ(toPercent(vmxDeckUq115FromFloat(0.50F)), 50U);
    EXPECT_EQ(toPercent(VMXDECK_UQ1_15_ONE), 100U);
    EXPECT_EQ(toPercent(vmxDeckVolumeFromFloat(1.50F)), 150U);
    EXPECT_EQ(toPercent(0xFFFFU), 200U);

    EXPECT_EQ(truncateLabel("Short", 10U), "Short");
    EXPECT_EQ(truncateLabel("Exact", 5U), "Exact");
    EXPECT_EQ(truncateLabel("Hello", 3U), "Hel");
    EXPECT_EQ(truncateLabel("Hello", 0U), "");
    EXPECT_EQ(truncateLabel("LongApplicationName", 10U), "LongApp...");
}

TEST(
    InteractiveViewTest,
    MixerRowsGroupsSessionsUnderDevicesAndTracksSelection
)
{
    ClientSnapshot snap = makeFixedSnapshot();

    SessionInfo orphan;
    orphan.handle            = 99U;
    orphan.deviceHandle      = 777U;
    orphan.processId         = 9999U;
    orphan.name              = "Orphan App";
    orphan.state             = VMXDECK_SESSION_STATE_ACTIVE;
    orphan.controlCapability = VMXDECK_CONTROL_FULL;
    orphan.volume            = vmxDeckUq115FromFloat(0.40F);
    snap.sessions.push_back(orphan);

    const std::vector<MixerRow> rows = buildMixerRows(snap);
    ASSERT_EQ(rows.size(), 6U);
    EXPECT_TRUE(rows[0].bIsDevice);
    EXPECT_EQ(rows[0].handle, 1U);
    EXPECT_FALSE(rows[1].bIsDevice);
    EXPECT_EQ(rows[1].handle, 10U);
    EXPECT_FALSE(rows[2].bIsDevice);
    EXPECT_EQ(rows[2].handle, 11U);
    EXPECT_TRUE(rows[3].bIsDevice);
    EXPECT_EQ(rows[3].handle, 2U);
    EXPECT_FALSE(rows[4].bIsDevice);
    EXPECT_EQ(rows[4].handle, 12U);
    EXPECT_FALSE(rows[5].bIsDevice);
    EXPECT_EQ(rows[5].handle, 99U);

    // Empty rows invalidate the selection key.
    SelectionKey key{.bValid = true, .bIsDevice = true, .handle = 1U};
    EXPECT_EQ(resolveSelection({}, key, 3U), 0U);
    EXPECT_FALSE(key.bValid);

    // Invalid key falls back and clamps to the end of the list.
    EXPECT_EQ(resolveSelection(rows, key, 99U), 5U);
    EXPECT_TRUE(key.bValid);
    EXPECT_FALSE(key.bIsDevice);
    EXPECT_EQ(key.handle, 99U);

    // Valid key tracks the row by (bIsDevice, handle).
    key = {.bValid = true, .bIsDevice = false, .handle = 12U};
    EXPECT_EQ(resolveSelection(rows, key, 0U), 4U);

    // Missing row falls back to fallbackIndex and updates key.
    key = {.bValid = true, .bIsDevice = false, .handle = 404U};
    EXPECT_EQ(resolveSelection(rows, key, 1U), 1U);
    EXPECT_TRUE(key.bValid);
    EXPECT_FALSE(key.bIsDevice);
    EXPECT_EQ(key.handle, 10U);
}

TEST(
    InteractiveViewTest,
    SnapshotAt80x24MatchesGolden
)
{
    const ClientSnapshot snap = makeFixedSnapshot();
    InteractiveState     ui;
    ui.selectedIndex = 1U;

    const std::string rendered = renderInteractiveText(snap, ui, true, 80, 24);
    EXPECT_EQ(countLines(rendered), 24U);
    expectMatchesSnapshot("mixer_80x24", rendered);
}

TEST(
    InteractiveViewTest,
    SnapshotAt120x40MatchesGolden
)
{
    const ClientSnapshot snap = makeFixedSnapshot();
    InteractiveState     ui;
    ui.selectedIndex = 1U;

    const std::string rendered = renderInteractiveText(snap, ui, true, 120, 40);
    EXPECT_EQ(countLines(rendered), 40U);
    expectMatchesSnapshot("mixer_120x40", rendered);
}

TEST(
    InteractiveViewTest,
    ViewRendersAllConnectionStatesFrozenLogAndSerialFooter
)
{
    // Disconnected, empty endpoint, paused TCP, error counts, empty log,
    // serial footer, empty status line.
    {
        ClientSnapshot snap;
        snap.state            = ClientState::Disconnected;
        snap.stats.crcErrors  = 2U;
        snap.stats.cobsErrors = 1U;

        InteractiveState ui;
        ui.bManuallyDisconnected = true;
        ui.statusMessage.clear();

        const std::string text =
            renderInteractiveText(snap, ui, false, 100, 24);
        EXPECT_NE(text.find("<none>"), std::string::npos);
        EXPECT_NE(text.find("[PAUSED]"), std::string::npos);
        EXPECT_NE(text.find("peak=OFF"), std::string::npos);
        EXPECT_NE(text.find("rtt=--"), std::string::npos);
        EXPECT_NE(text.find("Disconnected"), std::string::npos);
        EXPECT_NE(text.find("No protocol frames"), std::string::npos);
        EXPECT_EQ(text.find("Drop/Reconnect"), std::string::npos);
    }

    // Handshaking empty state.
    {
        ClientSnapshot snap;
        snap.state = ClientState::Handshaking;
        InteractiveState  ui;
        const std::string text = renderInteractiveText(snap, ui, true, 100, 24);
        EXPECT_NE(text.find("Handshaking with server"), std::string::npos);
    }

    // Syncing empty state.
    {
        ClientSnapshot snap;
        snap.state = ClientState::Syncing;
        InteractiveState  ui;
        const std::string text = renderInteractiveText(snap, ui, true, 100, 24);
        EXPECT_NE(text.find("Syncing initial snapshot"), std::string::npos);
    }

    // Connected empty state with frozen log covering ERROR, PING, PEAK_BATCH.
    {
        ClientSnapshot snap;
        snap.state = ClientState::Connected;
        InteractiveState ui;
        ui.bLogFrozen   = true;
        ui.frozenEvents = {
            {
                .timestamp = "12:00:01.000",
                .direction = "RX",
                .msgType   = "ERROR",
                .detail    = "crc mismatch",
            },
            {
                .timestamp = "12:00:01.010",
                .direction = "RX",
                .msgType   = "PING",
                .detail    = "ts=10",
            },
            {
                .timestamp = "12:00:01.020",
                .direction = "RX",
                .msgType   = "PEAK_BATCH",
                .detail    = "count=2",
            },
        };
        const std::string text = renderInteractiveText(snap, ui, true, 100, 24);
        EXPECT_NE(text.find("No audio devices reported."), std::string::npos);
        EXPECT_NE(text.find("[PAUSED]"), std::string::npos);
        EXPECT_NE(text.find("crc mismatch"), std::string::npos);
        EXPECT_NE(text.find("PEAK_BATCH"), std::string::npos);
    }
}

TEST(
    InteractiveViewTest,
    InputNavigationSendsVolumeAndMuteCommandsToFakeHost
)
{
    MockHostRig rig;
    rig.attachWaiter();
    ASSERT_TRUE(rig.pServer->start());
    ASSERT_TRUE(rig.pClient->start());

    ASSERT_TRUE(rig.waiter.waitUntil(
        *rig.pClient,
        [](const ClientSnapshot &s)
        {
            return (s.state == ClientState::Connected) &&
                   (s.devices.size() == 1U) && (s.sessions.size() == 1U);
        }
    ));

    InteractiveState ui;
    const auto       sendKey = [&](const InteractiveEvent &ev)
    {
        return dispatchInteractiveInput(ev, *rig.pClient, nullptr, ui);
    };

    // Device starts at 75%. Adjust +5, +5, +5, +1, -5, -5, -1 -> 80%.
    EXPECT_TRUE(sendKey(InteractiveEvent::arrowRight()));
    ASSERT_TRUE(rig.waiter.waitUntil(
        *rig.pClient,
        [](const ClientSnapshot &s)
        {
            return !s.devices.empty() &&
                   (toPercent(s.devices[0].volume) == 80U);
        }
    ));

    EXPECT_TRUE(sendKey(InteractiveEvent::character('+')));
    ASSERT_TRUE(rig.waiter.waitUntil(
        *rig.pClient,
        [](const ClientSnapshot &s)
        {
            return !s.devices.empty() &&
                   (toPercent(s.devices[0].volume) == 85U);
        }
    ));

    EXPECT_TRUE(sendKey(InteractiveEvent::character('=')));
    ASSERT_TRUE(rig.waiter.waitUntil(
        *rig.pClient,
        [](const ClientSnapshot &s)
        {
            return !s.devices.empty() &&
                   (toPercent(s.devices[0].volume) == 90U);
        }
    ));

    EXPECT_TRUE(sendKey(InteractiveEvent::character(']')));
    ASSERT_TRUE(rig.waiter.waitUntil(
        *rig.pClient,
        [](const ClientSnapshot &s)
        {
            return !s.devices.empty() &&
                   (toPercent(s.devices[0].volume) == 91U);
        }
    ));

    EXPECT_TRUE(sendKey(InteractiveEvent::arrowLeft()));
    ASSERT_TRUE(rig.waiter.waitUntil(
        *rig.pClient,
        [](const ClientSnapshot &s)
        {
            return !s.devices.empty() &&
                   (toPercent(s.devices[0].volume) == 86U);
        }
    ));

    EXPECT_TRUE(sendKey(InteractiveEvent::character('-')));
    ASSERT_TRUE(rig.waiter.waitUntil(
        *rig.pClient,
        [](const ClientSnapshot &s)
        {
            return !s.devices.empty() &&
                   (toPercent(s.devices[0].volume) == 81U);
        }
    ));

    EXPECT_TRUE(sendKey(InteractiveEvent::character('[')));
    ASSERT_TRUE(rig.waiter.waitUntil(
        *rig.pClient,
        [](const ClientSnapshot &s)
        {
            return !s.devices.empty() &&
                   (toPercent(s.devices[0].volume) == 80U);
        }
    ));

    // Toggle device mute with 'm', 'M', and Space.
    EXPECT_TRUE(sendKey(InteractiveEvent::character('m')));
    ASSERT_TRUE(rig.waiter.waitUntil(
        *rig.pClient, [](const ClientSnapshot &s)
        { return !s.devices.empty() && s.devices[0].bIsMuted; }
    ));

    EXPECT_TRUE(sendKey(InteractiveEvent::character('M')));
    ASSERT_TRUE(rig.waiter.waitUntil(
        *rig.pClient, [](const ClientSnapshot &s)
        { return !s.devices.empty() && !s.devices[0].bIsMuted; }
    ));

    EXPECT_TRUE(sendKey(InteractiveEvent::character(' ')));
    ASSERT_TRUE(rig.waiter.waitUntil(
        *rig.pClient, [](const ClientSnapshot &s)
        { return !s.devices.empty() && s.devices[0].bIsMuted; }
    ));

    // Move selection with arrows and j/k, then control the session row.
    EXPECT_TRUE(sendKey(InteractiveEvent::arrowDown()));
    EXPECT_EQ(ui.selectedIndex, 1U);
    EXPECT_TRUE(sendKey(InteractiveEvent::character('j')));
    EXPECT_EQ(ui.selectedIndex, 1U);
    EXPECT_TRUE(sendKey(InteractiveEvent::arrowUp()));
    EXPECT_EQ(ui.selectedIndex, 0U);
    EXPECT_TRUE(sendKey(InteractiveEvent::character('k')));
    EXPECT_EQ(ui.selectedIndex, 0U);
    EXPECT_TRUE(sendKey(InteractiveEvent::arrowDown()));
    EXPECT_EQ(ui.selectedIndex, 1U);

    EXPECT_TRUE(sendKey(InteractiveEvent::arrowRight()));
    ASSERT_TRUE(rig.waiter.waitUntil(
        *rig.pClient,
        [](const ClientSnapshot &s)
        {
            return !s.sessions.empty() &&
                   (toPercent(s.sessions[0].volume) == 55U);
        }
    ));

    EXPECT_TRUE(sendKey(InteractiveEvent::character('m')));
    ASSERT_TRUE(rig.waiter.waitUntil(
        *rig.pClient, [](const ClientSnapshot &s)
        { return !s.sessions.empty() && s.sessions[0].bIsMuted; }
    ));

    // Unhandled key and resize return false.
    EXPECT_FALSE(sendKey(InteractiveEvent::character('z')));
    EXPECT_FALSE(sendKey(InteractiveEvent::resize()));
}

TEST(
    InteractiveViewTest,
    InputCommandsExerciseProtocolLogFreezeAndTcpToggle
)
{
    MockHostRig rig;
    rig.attachWaiter();
    ASSERT_TRUE(rig.pServer->start());
    ASSERT_TRUE(rig.pClient->start());

    ASSERT_TRUE(rig.waiter.waitUntil(
        *rig.pClient, [](const ClientSnapshot &s)
        { return s.state == ClientState::Connected; }
    ));

    InteractiveState ui;

    // Resync snapshot ('r' and 'R').
    const uint32_t snapsBefore =
        rig.pClient->snapshot().stats.snapshotsCompleted;
    EXPECT_TRUE(dispatchInteractiveInput(
        InteractiveEvent::character('r'), *rig.pClient, nullptr, ui
    ));
    ASSERT_TRUE(rig.waiter.waitUntil(
        *rig.pClient, [snapsBefore](const ClientSnapshot &s)
        { return s.stats.snapshotsCompleted > snapsBefore; }
    ));
    EXPECT_TRUE(dispatchInteractiveInput(
        InteractiveEvent::character('R'), *rig.pClient, nullptr, ui
    ));

    // Rehandshake ('h' and 'H').
    const uint32_t epochBefore = rig.pClient->snapshot().stats.sessionEpoch;
    EXPECT_TRUE(dispatchInteractiveInput(
        InteractiveEvent::character('h'), *rig.pClient, nullptr, ui
    ));
    ASSERT_TRUE(rig.waiter.waitUntil(
        *rig.pClient,
        [epochBefore](const ClientSnapshot &s)
        {
            return (s.state == ClientState::Connected) &&
                   (s.stats.sessionEpoch > epochBefore);
        }
    ));
    EXPECT_TRUE(dispatchInteractiveInput(
        InteractiveEvent::character('H'), *rig.pClient, nullptr, ui
    ));
    ASSERT_TRUE(rig.waiter.waitUntil(
        *rig.pClient,
        [epochBefore](const ClientSnapshot &s)
        {
            return (s.state == ClientState::Connected) &&
                   (s.stats.sessionEpoch >= (epochBefore + 2U));
        }
    ));

    // Ping ('p' and 'P').
    EXPECT_TRUE(dispatchInteractiveInput(
        InteractiveEvent::character('p'), *rig.pClient, nullptr, ui
    ));
    ASSERT_TRUE(rig.waiter.waitUntil(
        *rig.pClient,
        [](const ClientSnapshot &s) { return s.stats.lastRttMs >= 0; }
    ));
    EXPECT_TRUE(dispatchInteractiveInput(
        InteractiveEvent::character('P'), *rig.pClient, nullptr, ui
    ));

    // Cycle peak period: default 125ms -> 250ms (verified on the fake mixer).
    const uint32_t acksBefore = rig.pClient->snapshot().stats.acksReceived;
    EXPECT_TRUE(dispatchInteractiveInput(
        InteractiveEvent::character('t'), *rig.pClient, nullptr, ui
    ));
    EXPECT_NE(ui.statusMessage.find("250ms"), std::string::npos);
    ASSERT_TRUE(rig.waiter.waitUntil(
        *rig.pClient, [acksBefore](const ClientSnapshot &s)
        { return s.stats.acksReceived > acksBefore; }
    ));
    // 250ms rounds to the nearest vmx::PeakRate (Hz5 = 200ms).
    EXPECT_TRUE(rig.pMixer->waitPeakSamplingPeriod(
        vmx::peakPeriod(vmx::nearestPeakRate(250ms))
    ));

    // Uppercase 'T' also dispatches peak period cycling.
    const uint32_t acksAfterFirst = rig.pClient->snapshot().stats.acksReceived;
    EXPECT_TRUE(dispatchInteractiveInput(
        InteractiveEvent::character('T'), *rig.pClient, nullptr, ui
    ));
    ASSERT_TRUE(rig.waiter.waitUntil(
        *rig.pClient, [acksAfterFirst](const ClientSnapshot &s)
        { return s.stats.acksReceived > acksAfterFirst; }
    ));

    // 500ms -> 0ms (disabled) branch, and unknown period -> 50ms default.
    {
        auto [pSrv500, pCli500] = InMemoryTransport::createPair();
        ServerSessionConfig srvCfg500;
        srvCfg500.defaultPeakPeriod = 500ms;
        srvCfg500.housekeepingTick  = 10ms;
        srvCfg500.heartbeatTimeout  = 0ms;
        ClientModelConfig cliCfg500;
        cliCfg500.requestedPeakPeriodMs = 500U;
        cliCfg500.pingInterval          = 0ms;
        cliCfg500.heartbeatTimeout      = 0ms;
        cliCfg500.housekeepingTick      = 10ms;

        ServerSession srv500(
            pSrv500, std::make_shared<VmxBridge>(rig.pMixer), srvCfg500
        );
        ClientModel cli500(pCli500, cliCfg500);
        ModelWaiter waiter500;
        cli500.setCallbacks(
            ClientCallbacks{
                .onStateChanged = [&waiter500](ClientState)
                { waiter500.notify(); },
                .onModelUpdated     = [&waiter500] { waiter500.notify(); },
                .onSnapshotComplete = [&waiter500](uint32_t, size_t, size_t)
                { waiter500.notify(); },
                .onProtocolEvent = [&waiter500](const ProtocolEvent &)
                { waiter500.notify(); },
            }
        );
        ASSERT_TRUE(srv500.start());
        ASSERT_TRUE(cli500.start());
        ASSERT_TRUE(waiter500.waitUntil(
            cli500, [](const ClientSnapshot &s)
            { return s.state == ClientState::Connected; }
        ));
        EXPECT_TRUE(dispatchInteractiveInput(
            InteractiveEvent::character('t'), cli500, nullptr, ui
        ));
        EXPECT_NE(ui.statusMessage.find("0ms (disabled)"), std::string::npos);
        cli500.stop();
        srv500.stop();
    }

    // Log freeze toggle ('l' and 'L').
    EXPECT_FALSE(ui.bLogFrozen);
    EXPECT_TRUE(dispatchInteractiveInput(
        InteractiveEvent::character('l'), *rig.pClient, nullptr, ui
    ));
    EXPECT_TRUE(ui.bLogFrozen);
    EXPECT_FALSE(ui.frozenEvents.empty());
    EXPECT_TRUE(dispatchInteractiveInput(
        InteractiveEvent::character('L'), *rig.pClient, nullptr, ui
    ));
    EXPECT_FALSE(ui.bLogFrozen);
    EXPECT_TRUE(ui.frozenEvents.empty());

    // TCP toggle without a TCP transport reports serial-only hint.
    EXPECT_TRUE(dispatchInteractiveInput(
        InteractiveEvent::character('c'), *rig.pClient, nullptr, ui
    ));
    EXPECT_NE(ui.statusMessage.find("--tcp"), std::string::npos);

    // TCP toggle with a TcpClientTransport flips manual disconnect state.
    const auto pTcp = std::make_shared<TcpClientTransport>("127.0.0.1", 0U);
    EXPECT_TRUE(dispatchInteractiveInput(
        InteractiveEvent::character('c'), *rig.pClient, pTcp, ui
    ));
    EXPECT_TRUE(ui.bManuallyDisconnected);
    EXPECT_TRUE(dispatchInteractiveInput(
        InteractiveEvent::character('C'), *rig.pClient, pTcp, ui
    ));
    EXPECT_FALSE(ui.bManuallyDisconnected);
}

TEST(
    InteractiveViewTest,
    InputWhenDisconnectedHandlesEmptyRowsAndSendFailures
)
{
    auto [pServerTransport, pClientTransport] = InMemoryTransport::createPair();
    (void)pServerTransport;
    ClientModel      model(pClientTransport);
    InteractiveState ui;

    EXPECT_TRUE(dispatchInteractiveInput(
        InteractiveEvent::arrowDown(), model, nullptr, ui
    ));
    EXPECT_TRUE(dispatchInteractiveInput(
        InteractiveEvent::arrowRight(), model, nullptr, ui
    ));
    EXPECT_NE(ui.statusMessage.find("No device"), std::string::npos);

    EXPECT_TRUE(dispatchInteractiveInput(
        InteractiveEvent::character('m'), model, nullptr, ui
    ));
    EXPECT_NE(ui.statusMessage.find("No device"), std::string::npos);

    EXPECT_TRUE(dispatchInteractiveInput(
        InteractiveEvent::character('r'), model, nullptr, ui
    ));
    EXPECT_NE(ui.statusMessage.find("not connected"), std::string::npos);

    EXPECT_TRUE(dispatchInteractiveInput(
        InteractiveEvent::character('h'), model, nullptr, ui
    ));
    EXPECT_NE(ui.statusMessage.find("Failed"), std::string::npos);

    EXPECT_TRUE(dispatchInteractiveInput(
        InteractiveEvent::character('p'), model, nullptr, ui
    ));
    EXPECT_NE(ui.statusMessage.find("Failed"), std::string::npos);

    EXPECT_TRUE(dispatchInteractiveInput(
        InteractiveEvent::character('t'), model, nullptr, ui
    ));
    EXPECT_NE(ui.statusMessage.find("Failed"), std::string::npos);
}

TEST(
    InteractiveViewTest,
    InteractiveRunnerSyncsRendersHandlesInputAndQuits
)
{
    MockHostRig rig;
    ASSERT_TRUE(rig.pServer->start());

    const int rc = runInteractiveOffscreen(
        *rig.pClient, nullptr,
        [&](const InteractiveOffscreenDriver &drv)
        {
            // First render starts ClientModel and triggers the handshake.
            const std::string frame1 = drv.renderFrame(80, 24);
            EXPECT_EQ(countLines(frame1), 24U);
            EXPECT_FALSE(drv.exited());

            const auto deadline = std::chrono::steady_clock::now() + 2000ms;
            while ((rig.pClient->snapshot().state != ClientState::Connected) &&
                   (std::chrono::steady_clock::now() < deadline))
            {
                (void)drv.waitForUpdate(100ms);
                EXPECT_TRUE(drv.sendEvent(InteractiveEvent::custom()));
            }
            ASSERT_EQ(rig.pClient->snapshot().state, ClientState::Connected);

            const std::string frame2 = drv.renderFrame(80, 24);
            EXPECT_NE(frame2.find("CONNECTED"), std::string::npos);
            EXPECT_NE(frame2.find("Studio Monitors"), std::string::npos);
            EXPECT_NE(frame2.find("DAW"), std::string::npos);

            // Navigate to session, adjust volume, freeze log, resize, render.
            EXPECT_TRUE(drv.sendEvent(InteractiveEvent::arrowDown()));
            EXPECT_TRUE(drv.sendEvent(InteractiveEvent::arrowRight()));
            EXPECT_TRUE(drv.sendEvent(InteractiveEvent::character('l')));
            EXPECT_TRUE(drv.sendEvent(InteractiveEvent::resize()));

            const std::string frame3 = drv.renderFrame(120, 40);
            EXPECT_EQ(countLines(frame3), 40U);
            EXPECT_NE(frame3.find("[PAUSED]"), std::string::npos);

            // Quit with 'q'.
            EXPECT_TRUE(drv.sendEvent(InteractiveEvent::character('q')));
            EXPECT_TRUE(drv.exited());
        }
    );
    EXPECT_EQ(rc, EXIT_SUCCESS);
}

TEST(
    InteractiveViewTest,
    InteractiveRunnerHandlesAllQuitKeysAndStartFailure
)
{
    for (const InteractiveEvent &quitEv : {
             InteractiveEvent::character('Q'),
             InteractiveEvent::escape(),
             InteractiveEvent::ctrlC(),
         })
    {
        MockHostRig rig;
        ASSERT_TRUE(rig.pServer->start());
        const int rc = runInteractiveOffscreen(
            *rig.pClient, nullptr,
            [&](const InteractiveOffscreenDriver &drv)
            {
                (void)drv.renderFrame(80, 24);
                EXPECT_TRUE(drv.sendEvent(quitEv));
                EXPECT_TRUE(drv.exited());
            }
        );
        EXPECT_EQ(rc, EXIT_SUCCESS);
    }

    // Start failure triggers immediate exit and EXIT_FAILURE.
    ClientModel failingModel(std::make_shared<FailingStartTransport>());
    const int   failRc = runInteractiveOffscreen(
        failingModel, nullptr,
        [](const InteractiveOffscreenDriver &drv)
        {
            (void)drv.renderFrame(80, 24);
            EXPECT_TRUE(drv.exited());
            EXPECT_TRUE(drv.state().bStartFailed);
        }
    );
    EXPECT_EQ(failRc, EXIT_FAILURE);
}
