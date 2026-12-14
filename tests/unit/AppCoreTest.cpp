/**
 * @file AppCoreTest.cpp
 * @brief Unit tests for `vmxdeck::app_core::AppCore`.
 */

/* ==== Library Includes ==================================================== */
#include "WebSocketTestClient.h"

#include <embr/boot/update/PackageBuilder.h>
#include <gtest/gtest.h>
#include <vmxdeck/app_core/AppCore.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <thread>
#include <vector>

namespace
{

using namespace std::chrono_literals;
using vmxdeck::app_core::AppCore;
using vmxdeck::app_core::AppSettings;
using vmxdeck::host_service::SerialSourceState;
using vmxdeck::host_service::TcpSourceState;
using vmxdeck::host_service::WebSourceState;
using vmxdeck::local_mixer::LocalCommandStatus;
using vmxdeck::testing::httpGet;

/* ==== Forward Declarations ================================================ */

bool        waitUntil(const std::function<bool()> &done);
AppSettings tcpOnly();

/* ==== Static Function Implementations ===================================== */

bool
waitUntil
(
    const std::function<bool()> &done
)
{
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    while (std::chrono::steady_clock::now() < deadline)
    {
        if (done())
        {
            return true;
        }
        std::this_thread::sleep_for(5ms);
    }
    return false;
}

/** @brief TCP on an ephemeral loopback port, no serial. */
AppSettings
tcpOnly()
{
    AppSettings settings;
    settings.bSerialEnabled = false;
    settings.bTcpEnabled    = true;
    settings.tcpPort        = 0U;
    settings.bWebEnabled    = false;
    return settings;
}

} // namespace

/* ==== Tests =============================================================== */

TEST(
    AppCoreTest,
    AnEmptyHandleAnswersHarmlessly
)
{
    AppCore core;
    EXPECT_FALSE(core.isValid());
    EXPECT_FALSE(core.start({}));
    EXPECT_FALSE(core.isRunning());
    EXPECT_TRUE(core.mixerSnapshot().devices.empty());
    EXPECT_TRUE(core.takeMixerEvents().empty());
    EXPECT_EQ(
        core.setDeviceVolume("d", 0.5F), LocalCommandStatus::UnknownTarget
    );
    core.setWakeHandler(nullptr, nullptr);
    EXPECT_FALSE(core.beginPairing().bValid);
    EXPECT_TRUE(core.pairedClients().empty());
    EXPECT_FALSE(core.revokePairedClient("x"));
    core.cancelPairing();
    core.stop();
}

TEST(
    AppCoreTest,
    RunsTheMixerAndTheClientSources
)
{
    AppCore core = AppCore::create(true);
    ASSERT_TRUE(core.isValid());

    std::atomic<int> wakes{0};
    core.setWakeHandler(
        [](void *pContext)
        { static_cast<std::atomic<int> *>(pContext)->fetch_add(1); }, &wakes
    );
    ASSERT_TRUE(core.start(tcpOnly())) << core.lastError();
    EXPECT_TRUE(core.isRunning());
    EXPECT_GE(wakes.load(), 1);

    const auto mixer = core.mixerSnapshot();
    ASSERT_FALSE(mixer.devices.empty()) << "the mock mixer has devices";
    EXPECT_FALSE(core.takeMixerEvents().empty());

    const auto &device = mixer.devices.front();
    EXPECT_EQ(core.setDeviceVolume(device.id, 0.3F), LocalCommandStatus::Ok);
    EXPECT_TRUE(waitUntil(
        [&core, &device]
        {
            return std::ranges::any_of(
                core.mixerSnapshot().devices,
                [&device](const auto &d)
                {
                    return (d.id == device.id) && (d.volume > 0.29F) &&
                           (d.volume < 0.31F);
                }
            );
        }
    ));

    const auto clients = core.clientSnapshot();
    EXPECT_EQ(clients.tcp.state, TcpSourceState::Listening);
    EXPECT_EQ(clients.serial.state, SerialSourceState::Off);
    EXPECT_FALSE(core.takeClientEvents().empty());

    core.setPeakPeriodMs(20U);
    EXPECT_TRUE(waitUntil([&core] { return !core.takePeaks().empty(); }))
        << "the mock mixer's peaks animate";

    core.setWakeHandler(nullptr, nullptr);
    core.stop();
    EXPECT_FALSE(core.isRunning());
    EXPECT_EQ(core.clientSnapshot().tcp.state, TcpSourceState::Off);
}

TEST(
    AppCoreTest,
    AppliesSettingsAndReportsFailures
)
{
    AppCore core = AppCore::create(true);
    ASSERT_TRUE(core.isValid());
    ASSERT_TRUE(core.start(tcpOnly()));

    // Network clients off: the TCP source stops.
    auto settings        = tcpOnly();
    settings.bTcpEnabled = false;
    EXPECT_TRUE(core.applySettings(settings));
    EXPECT_EQ(core.clientSnapshot().tcp.state, TcpSourceState::Off);
    EXPECT_FALSE(core.settings().bTcpEnabled);

    // A bad bind address fails with a message for the user.
    settings.bTcpEnabled = true;
    settings.tcpBindHost = "not-an-address";
    EXPECT_FALSE(core.applySettings(settings));
    EXPECT_EQ(core.clientSnapshot().tcp.state, TcpSourceState::Error);
    EXPECT_NE(core.lastError().find("not-an-address"), std::string::npos);

    // Copies share one core.
    const AppCore copy =
        core; // NOLINT(performance-unnecessary-copy-initialization)
    EXPECT_TRUE(copy.isRunning());
    core.stop();
    EXPECT_FALSE(copy.isRunning());
}

TEST(
    AppCoreTest,
    TheWebMixerSwitchesOnAndOff
)
{
    AppCore core = AppCore::create(true);
    ASSERT_TRUE(core.isValid());
    EXPECT_TRUE(AppSettings{}.bWebEnabled) << "on by default";
    EXPECT_EQ(AppSettings{}.webBindHost, "0.0.0.0");
    EXPECT_EQ(AppSettings{}.webPort, 8080U);

    auto settings        = tcpOnly();
    settings.bWebEnabled = true;
    settings.webBindHost = "127.0.0.1";
    settings.webPort     = 0U;
    ASSERT_TRUE(core.start(settings)) << core.lastError();
    const auto web = core.clientSnapshot().web;
    ASSERT_EQ(web.state, WebSourceState::Listening);
    const auto port = static_cast<uint16_t>(
        std::stoi(web.endpoint.substr(web.endpoint.rfind(':') + 1U))
    );
    const auto page = httpGet(port, "/");
    EXPECT_EQ(page.status, 200) << "the embedded page";
    EXPECT_NE(page.body.find("VMX Deck"), std::string::npos);

    // Only the web source changes; TCP keeps listening.
    settings.bWebEnabled = false;
    EXPECT_TRUE(core.applySettings(settings));
    EXPECT_EQ(core.clientSnapshot().web.state, WebSourceState::Off);
    EXPECT_EQ(core.clientSnapshot().tcp.state, TcpSourceState::Listening);

    settings.bWebEnabled = true;
    settings.webBindHost = "not-an-address";
    EXPECT_FALSE(core.applySettings(settings));
    EXPECT_EQ(core.clientSnapshot().web.state, WebSourceState::Error);
    EXPECT_NE(core.lastError().find("not-an-address"), std::string::npos)
        << core.lastError();
    core.stop();
}

TEST(
    AppCoreTest,
    OffersPairingCodesWithTheWebLink
)
{
    AppCore core = AppCore::create(true);
    ASSERT_TRUE(core.isValid());
    EXPECT_TRUE(AppSettings{}.bRequirePairing) << "on by default";

    auto settings = tcpOnly();
    ASSERT_TRUE(core.start(settings)) << core.lastError();
    const auto plain = core.beginPairing();
    ASSERT_TRUE(plain.bValid);
    EXPECT_EQ(plain.code.size(), 6U);
    EXPECT_GT(plain.expiresAtUnixMs, 0);
    EXPECT_TRUE(plain.url.empty()) << "no web mixer, no link";
    EXPECT_EQ(plain.qrSize, 0U);

    settings.bWebEnabled = true;
    settings.webBindHost = "127.0.0.1";
    settings.webPort     = 0U;
    ASSERT_TRUE(core.applySettings(settings)) << core.lastError();
    const auto linked = core.beginPairing();
    ASSERT_TRUE(linked.bValid);
    EXPECT_EQ(linked.url.rfind("http://127.0.0.1:", 0U), 0U) << linked.url;
    EXPECT_NE(linked.url.find("/#pair=" + linked.code), std::string::npos);
    // The link pins this host's key.
    EXPECT_EQ(core.hostKeyFingerprint().size(), 32U);
    EXPECT_NE(
        linked.url.find("&key=" + core.hostKeyFingerprint()), std::string::npos
    ) << linked.url;
    EXPECT_GT(linked.qrSize, 20U);
    EXPECT_EQ(linked.qrModules.size(), size_t{linked.qrSize} * linked.qrSize);

    core.cancelPairing();
    EXPECT_TRUE(core.pairedClients().empty());
    EXPECT_FALSE(core.revokePairedClient("nobody"));
    core.stop();
}

TEST(
    AppCoreTest,
    OffersItsFirmwareToOlderDecksUnderABootloader
)
{
    using vmxdeck::host_service::ClientKind;
    using vmxdeck::host_service::ClientStatus;

    AppCore core = AppCore::create(true);
    ASSERT_TRUE(core.isValid());
    EXPECT_FALSE(core.setFirmwarePackage("/nonexistent/client.embr"));
    EXPECT_EQ(core.firmwarePackageVersion(), 0U);

    embr::boot::PackageInfo info;
    info.boardId     = 0x0F411B01U;
    info.loadAddress = 0x08010200U;
    info.version     = 0x00050000U;
    const std::vector<uint8_t> body(1024U, 0x5AU);
    const auto package = embr::boot::PackageBuilder::build(body, info, {});
    const auto path    = std::filesystem::temp_directory_path() /
                         "vmxdeck-appcore-firmware-test.embr";
    {
        std::ofstream out(path, std::ios::binary);
        const auto    bytes = package.bytes();
        out.write(
            reinterpret_cast<const char *>(bytes.data()),
            static_cast<std::streamsize>(bytes.size())
        );
    }
    ASSERT_TRUE(core.setFirmwarePackage(path.string()));
    EXPECT_EQ(core.firmwarePackageVersion(), 0x00050000U);

    ClientStatus deck;
    deck.kind            = ClientKind::Serial;
    deck.bHasBootloader  = true;
    deck.firmwareVersion = 0x00040000U;
    EXPECT_TRUE(core.canUpdateFirmware(deck));

    auto same            = deck;
    same.firmwareVersion = 0x00050000U;
    EXPECT_FALSE(core.canUpdateFirmware(same)) << "not older";
    auto unknown            = deck;
    unknown.firmwareVersion = 0U;
    EXPECT_FALSE(core.canUpdateFirmware(unknown)) << "didn't say";
    auto standalone           = deck;
    standalone.bHasBootloader = false;
    EXPECT_FALSE(core.canUpdateFirmware(standalone)) << "no bootloader";
    auto network = deck;
    network.kind = ClientKind::Tcp;
    EXPECT_FALSE(core.canUpdateFirmware(network)) << "not a deck on serial";

    EXPECT_FALSE(core.updateFirmware(12345U)) << "the host isn't running";
    EXPECT_EQ(AppCore::formatFirmwareVersion(0x00050002U), "0.5.2");
    EXPECT_EQ(AppCore::formatFirmwareVersion(0U), "unknown");
    std::filesystem::remove(path);
}

TEST(
    AppCoreTest,
    InstallsAnyFittingVersionOnADeckUnderABootloader
)
{
    using vmxdeck::app_core::FirmwareInstallKind;
    using vmxdeck::app_core::FirmwarePackageInfo;
    using vmxdeck::host_service::ClientKind;
    using vmxdeck::host_service::ClientStatus;

    AppCore core = AppCore::create(true);
    ASSERT_TRUE(core.isValid());
    EXPECT_FALSE(core.bundledFirmware().bValid) << "none bundled yet";
    EXPECT_FALSE(AppCore::inspectFirmwarePackage("/nonexistent.embr").bValid);

    embr::boot::PackageInfo info;
    info.boardId     = 0x0F411B01U;
    info.loadAddress = 0x08010200U;
    info.version     = 0x00050000U;
    info.flags       = EMBR_BOOT_IMAGE_FLAG_DEBUG;
    const std::vector<uint8_t> body(1024U, 0x5AU);
    const auto package = embr::boot::PackageBuilder::build(body, info, {});
    const auto path    = std::filesystem::temp_directory_path() /
                         "vmxdeck-appcore-install-test.embr";
    {
        std::ofstream out(path, std::ios::binary);
        const auto    bytes = package.bytes();
        out.write(
            reinterpret_cast<const char *>(bytes.data()),
            static_cast<std::streamsize>(bytes.size())
        );
    }
    const FirmwarePackageInfo inspected =
        AppCore::inspectFirmwarePackage(path.string());
    ASSERT_TRUE(inspected.bValid);
    EXPECT_EQ(inspected.version, 0x00050000U);
    EXPECT_EQ(inspected.boardId, 0x0F411B01U);
    EXPECT_TRUE(inspected.bDebug);
    EXPECT_FALSE(inspected.bSigned);
    ASSERT_TRUE(core.setFirmwarePackage(path.string()));
    EXPECT_EQ(core.bundledFirmware().version, 0x00050000U);

    ClientStatus deck;
    deck.kind            = ClientKind::Serial;
    deck.bHasBootloader  = true;
    deck.firmwareVersion = 0x00050000U;
    deck.boardId         = 0x0F411B01U;
    EXPECT_TRUE(core.canInstallFirmware(deck)) << "the same version";
    EXPECT_FALSE(core.canUpdateFirmware(deck)) << "but not as an update";
    auto standalone           = deck;
    standalone.bHasBootloader = false;
    EXPECT_FALSE(core.canInstallFirmware(standalone));
    auto network = deck;
    network.kind = ClientKind::Tcp;
    EXPECT_FALSE(core.canInstallFirmware(network));

    EXPECT_EQ(
        AppCore::firmwareInstallKind(deck, 0x00050000U),
        FirmwareInstallKind::Reinstall
    );
    EXPECT_EQ(
        AppCore::firmwareInstallKind(deck, 0x00050001U),
        FirmwareInstallKind::Update
    );
    EXPECT_EQ(
        AppCore::firmwareInstallKind(deck, 0x00040000U),
        FirmwareInstallKind::Downgrade
    );
    auto unknown            = deck;
    unknown.firmwareVersion = 0U;
    EXPECT_EQ(
        AppCore::firmwareInstallKind(unknown, 0x00040000U),
        FirmwareInstallKind::Update
    );

    EXPECT_TRUE(AppCore::firmwareFitsClient(inspected, deck));
    auto otherBoard    = deck;
    otherBoard.boardId = 0x0F401B01U;
    EXPECT_FALSE(AppCore::firmwareFitsClient(inspected, otherBoard));
    auto silent    = deck;
    silent.boardId = 0U;
    EXPECT_TRUE(AppCore::firmwareFitsClient(inspected, silent))
        << "its bootloader still checks the board";
    EXPECT_FALSE(AppCore::firmwareFitsClient(FirmwarePackageInfo{}, deck));

    EXPECT_FALSE(core.installFirmware(12345U, path.string())) << "no such deck";
    EXPECT_EQ(AppCore::boardName(0x0F411B01U), "Black Pill STM32F411CE");
    EXPECT_EQ(AppCore::boardName(0x12345678U), "Board 0x12345678");
    EXPECT_EQ(AppCore::boardName(0U), "Unknown");
    EXPECT_EQ(AppCore::boardReleaseTag(0x0F411B01U), "blackpill-f411");
    EXPECT_EQ(AppCore::boardReleaseTag(0x12345678U), "");
    std::filesystem::remove(path);
}
