/**
 * @file FirmwareUpdateCommandTest.cpp
 * @brief Tests for `server --list-ports` (`PortListing.h`) and
 *        `server --update-firmware` (`FirmwareUpdateCommand.h`), driven with
 *        fake serial discovery and Embr's simulated board (`embr::boot_sim`).
 */

/* ==== Application Includes ================================================ */
#include "FirmwareUpdateCommand.h"
#include "PortListing.h"
#include "SimHelpers.h"

/* ==== Library Includes ==================================================== */
#include <embr/boot/sim/TcpSimServer.h>
#include <embr/boot/update/ByteTransport.h>
#include <embr/link/serial/SerialDiscovery.h>
#include <embr/link/serial/SerialTouch.h>
#include <gtest/gtest.h>
#include <vmxdeck/wire_protocol/usb_identity.h>

/* ==== Standard Library Includes =========================================== */
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <ios>
#include <memory>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace
{

using embr::boot::ByteTransport;
using embr::boot::TransportClosed;
using embr::link::SerialPortInfo;
using embr::link::SerialTouchResult;
using namespace vmxdeck::bltest;
using vmxdeck::server::FirmwareUpdateCommandHooks;
using vmxdeck::server::listSerialPorts;
using vmxdeck::server::runFirmwareUpdate;

constexpr uint32_t    kV1         = 0x01000000U;
constexpr uint32_t    kV2         = 0x02000000U;
constexpr const char *kAppPortA   = "/dev/cu.usbmodemDECK_A";
constexpr const char *kBlPortA    = "/dev/cu.usbmodemBL_A";
constexpr const char *kUidA       = "0123456789AB";
constexpr const char *kAppPortB   = "/dev/cu.usbmodemDECK_B";
constexpr const char *kBlPortB    = "/dev/cu.usbmodemBL_B";
constexpr const char *kUidB       = "FEDCBA987654";
constexpr const char *kOtherPort  = "/dev/cu.usbmodemSTLINK1";
constexpr const char *kOtherPort2 = "/dev/cu.Bluetooth-Incoming-Port";

SerialPortInfo
makeOtherPort
(
    const std::string &port,
    const std::string &manufacturer,
    const std::string &product
)
{
    SerialPortInfo info;
    info.port         = port;
    info.manufacturer = manufacturer;
    info.product      = product;
    info.serialNumber = "OTHER-0001";
    return info;
}

SerialPortInfo
makeDeckAppPort
(
    const std::string &port,
    const std::string &uid
)
{
    SerialPortInfo info;
    info.port         = port;
    info.vid          = 0x0483U;
    info.pid          = 0x5740U;
    info.manufacturer = VMXDECK_USB_MANUFACTURER_STR;
    info.product      = VMXDECK_USB_PRODUCT_STR;
    info.serialNumber = std::string(VMXDECK_USB_SERIAL_PREFIX_STR) + uid;
    return info;
}

SerialPortInfo
makeDeckBootloaderPort
(
    const std::string &port,
    const std::string &uid
)
{
    SerialPortInfo info;
    info.port         = port;
    info.vid          = 0x0483U;
    info.pid          = 0x5740U;
    info.manufacturer = VMXDECK_USB_BOOTLOADER_MANUFACTURER_STR;
    info.product      = VMXDECK_USB_BOOTLOADER_PRODUCT_STR;
    info.serialNumber =
        std::string(VMXDECK_USB_BOOTLOADER_SERIAL_PREFIX_STR) + uid;
    return info;
}

/** @brief A simulated deck paired with its app and bootloader port names. */
struct SimulatedDeck
{
    SimDevice   device;
    std::string appPort;
    std::string blPort;
    std::string uid;

    SimulatedDeck(
        SimDevice::Options options,
        std::string        app,
        std::string        bl,
        std::string        chipUid
    )
    : device(std::move(options)), appPort(std::move(app)),
      blPort(std::move(bl)), uid(std::move(chipUid))
    {
    }

    void installAndBoot(
        uint32_t version
    )
    {
        device.install(makePackage(AppKind::Good, version).bytes());
        device.powerOn();
        device.run(1000U);
    }

    [[nodiscard]] std::optional<SerialPortInfo> currentPort()
    {
        device.run(10U);
        if (device.mode() == SimDevice::Mode::App)
        {
            return makeDeckAppPort(appPort, uid);
        }
        if (device.mode() == SimDevice::Mode::Bootloader)
        {
            return makeDeckBootloaderPort(blPort, uid);
        }
        return std::nullopt;
    }
};

/** @brief `SimTransport` that drops the link after a few writes in `RECEIVING`. */
class DroppingSimTransport : public ByteTransport
{
  public:
    DroppingSimTransport(
        SimDevice &device,
        int        writesBeforeDrop
    )
    : m_device(device), m_inner(device), m_writesBeforeDrop(writesBeforeDrop)
    {
    }

    void write(
        std::span<const uint8_t> data
    ) override
    {
        if (m_device.session().state == EMBR_BOOT_STATE_RECEIVING)
        {
            ++m_receivingWrites;
            if (m_receivingWrites > m_writesBeforeDrop)
            {
                throw TransportClosed("simulated link drop");
            }
        }
        m_inner.write(data);
    }

    size_t read(
        std::span<uint8_t>        buffer,
        std::chrono::milliseconds timeout
    ) override
    {
        return m_inner.read(buffer, timeout);
    }

    void sleep(
        std::chrono::milliseconds duration
    ) override
    {
        m_inner.sleep(duration);
    }

  private:
    SimDevice   &m_device;
    SimTransport m_inner;
    int          m_writesBeforeDrop = 0;
    int          m_receivingWrites  = 0;
};

class FirmwareUpdateCommandTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        const auto *pInfo =
            ::testing::UnitTest::GetInstance()->current_test_info();
        m_tempDir = std::filesystem::path(::testing::TempDir()) /
                    ("vmxdeck_fw_cmd_" + std::string(pInfo->name()));
        std::filesystem::remove_all(m_tempDir);
        std::filesystem::create_directories(m_tempDir);

        m_deck.installAndBoot(kV1);
        ASSERT_EQ(m_deck.device.mode(), SimDevice::Mode::App);
    }

    void TearDown() override
    {
        std::error_code ec;
        std::filesystem::remove_all(m_tempDir, ec);
    }

    [[nodiscard]] std::filesystem::path writeBytes(
        const std::string          &name,
        const std::vector<uint8_t> &bytes
    ) const
    {
        const auto    path = m_tempDir / name;
        std::ofstream file(path, std::ios::binary);
        file.write(
            reinterpret_cast<const char *>(bytes.data()),
            static_cast<std::streamsize>(bytes.size())
        );
        return path;
    }

    [[nodiscard]] std::filesystem::path writePackage(
        const std::string &name,
        const fu::Package &package
    ) const
    {
        return writeBytes(name, package.bytes());
    }

    FirmwareUpdateCommandHooks hooksFor(
        SimulatedDeck      &deck,
        std::ostringstream &out,
        std::ostringstream &err
    )
    {
        FirmwareUpdateCommandHooks hooks;
        hooks.updater.enumerator = [&deck]
        {
            std::vector<SerialPortInfo> ports;
            ports.push_back(
                makeOtherPort(kOtherPort, "STMicroelectronics", "STLink")
            );
            if (auto port = deck.currentPort())
            {
                ports.push_back(*port);
            }
            return ports;
        };
        hooks.updater.touch = [this, &deck](const std::string &touched)
        {
            m_touches.push_back(touched);
            enterBootloader(deck.device);
            return SerialTouchResult::Touched;
        };
        hooks.updater.openTransport = [this, &deck](
                                          const std::string &opened
                                      ) -> std::unique_ptr<ByteTransport>
        {
            m_opened.push_back(opened);
            return std::make_unique<SimTransport>(deck.device);
        };
        hooks.updater.bootloaderTimeout = std::chrono::milliseconds(300);
        hooks.updater.appTimeout        = std::chrono::milliseconds(300);
        hooks.updater.openRetryTimeout  = std::chrono::milliseconds(100);
        hooks.updater.pollInterval      = std::chrono::milliseconds(5);
        hooks.pOut                      = &out;
        hooks.pErr                      = &err;
        return hooks;
    }

    std::filesystem::path m_tempDir;
    SimulatedDeck         m_deck{deviceOptions(), kAppPortA, kBlPortA, kUidA};
    std::vector<std::string> m_touches;
    std::vector<std::string> m_opened;
};

fu::Package
makeWrongBoardPackage()
{
    fu::PackageInfo info;
    info.boardId     = VMXDECK_BL_BOARD_ID + 1U;
    info.loadAddress = VMXDECK_BL_APP_LOAD_ADDRESS;
    info.version     = kV2;
    return fu::PackageBuilder::build(
        embr::boot::sim::makeAppBody(
            2048U, AppKind::Good, 0U, VMXDECK_BL_APP_LOAD_ADDRESS,
            VMXDECK_BL_RAM_START
        ),
        info, testKey(), 0U
    );
}

std::vector<std::string>
splitLines
(
    const std::string &text
)
{
    std::vector<std::string> lines;
    std::istringstream       in(text);
    std::string              line;
    while (std::getline(in, line))
    {
        lines.push_back(line);
    }
    return lines;
}

} // namespace

/* ==== PortListing Tests =================================================== */

TEST(
    PortListingTest,
    EmptyPortListPrintsNoneDetected
)
{
    std::ostringstream out;
    listSerialPorts(&out, []() -> std::vector<SerialPortInfo> { return {}; });
    EXPECT_EQ(out.str(), "No serial ports detected.\n");
}

TEST(
    PortListingTest,
    NoDeckListsPortsWithZeroScoreAndNoSelection
)
{
    std::ostringstream out;
    listSerialPorts(
        &out,
        []
        {
            return std::vector<SerialPortInfo>{
                makeOtherPort(kOtherPort, "STMicroelectronics", "STLink"),
                makeOtherPort(kOtherPort2, "Apple", "Bluetooth"),
            };
        }
    );

    const auto lines = splitLines(out.str());
    ASSERT_EQ(lines.size(), 2U) << out.str();
    EXPECT_NE(lines[0].find(kOtherPort), std::string::npos);
    EXPECT_NE(lines[0].find("score=0"), std::string::npos);
    EXPECT_EQ(lines[0].find("auto-select"), std::string::npos);
    EXPECT_NE(lines[1].find(kOtherPort2), std::string::npos);
    EXPECT_NE(lines[1].find("score=0"), std::string::npos);
    EXPECT_EQ(lines[1].find("auto-select"), std::string::npos);
}

TEST(
    PortListingTest,
    OneDeckMarksOnlyTheDeckAsAutoSelect
)
{
    std::ostringstream out;
    listSerialPorts(
        &out,
        []
        {
            return std::vector<SerialPortInfo>{
                makeOtherPort(kOtherPort, "STMicroelectronics", "STLink"),
                makeDeckAppPort(kAppPortA, kUidA),
            };
        }
    );

    const auto lines = splitLines(out.str());
    ASSERT_EQ(lines.size(), 2U) << out.str();
    EXPECT_NE(lines[0].find("score=0"), std::string::npos);
    EXPECT_EQ(lines[0].find("auto-select"), std::string::npos);
    EXPECT_NE(lines[1].find(kAppPortA), std::string::npos);
    EXPECT_NE(lines[1].find("score=100"), std::string::npos);
    EXPECT_NE(lines[1].find("<-- auto-select"), std::string::npos);
}

TEST(
    PortListingTest,
    TwoDecksMarksOnlyTheBestMatch
)
{
    // Two full-match decks: tie broken lexicographically by port name (A < B).
    {
        std::ostringstream out;
        listSerialPorts(
            &out,
            []
            {
                return std::vector<SerialPortInfo>{
                    makeDeckAppPort(kAppPortB, kUidB),
                    makeDeckAppPort(kAppPortA, kUidA),
                };
            }
        );

        const auto lines = splitLines(out.str());
        ASSERT_EQ(lines.size(), 2U) << out.str();
        EXPECT_NE(lines[0].find(kAppPortB), std::string::npos);
        EXPECT_NE(lines[0].find("score=100"), std::string::npos);
        EXPECT_EQ(lines[0].find("auto-select"), std::string::npos);
        EXPECT_NE(lines[1].find(kAppPortA), std::string::npos);
        EXPECT_NE(lines[1].find("score=100"), std::string::npos);
        EXPECT_NE(lines[1].find("<-- auto-select"), std::string::npos);
    }

    // One higher-scoring deck beats a partial match regardless of port order.
    {
        SerialPortInfo partial;
        partial.port = kAppPortA;
        partial.serialNumber =
            std::string(VMXDECK_USB_SERIAL_PREFIX_STR) + kUidA;

        std::ostringstream out;
        listSerialPorts(
            &out,
            [&partial]
            {
                return std::vector<SerialPortInfo>{
                    partial,
                    makeDeckAppPort(kAppPortB, kUidB),
                };
            }
        );

        const auto lines = splitLines(out.str());
        ASSERT_EQ(lines.size(), 2U) << out.str();
        EXPECT_NE(lines[0].find("score=45"), std::string::npos);
        EXPECT_EQ(lines[0].find("auto-select"), std::string::npos);
        EXPECT_NE(lines[1].find("score=100"), std::string::npos);
        EXPECT_NE(lines[1].find("<-- auto-select"), std::string::npos);
    }
}

TEST(
    PortListingTest,
    DefaultEnumeratorProducesNewlineTerminatedOutput
)
{
    std::ostringstream out;
    listSerialPorts(&out);
    ASSERT_FALSE(out.str().empty());
    EXPECT_EQ(out.str().back(), '\n');
}

/* ==== FirmwareUpdateCommand: Discovery & Errors =========================== */

TEST_F(
    FirmwareUpdateCommandTest,
    UnreadableAndCorruptPackagesFailWithError
)
{
    {
        std::ostringstream         out;
        std::ostringstream         err;
        FirmwareUpdateCommandHooks hooks;
        hooks.pOut = &out;
        hooks.pErr = &err;

        const std::string missing =
            (m_tempDir / "does_not_exist.embr").string();
        EXPECT_EQ(runFirmwareUpdate(missing, "", 500U, hooks), EXIT_FAILURE);
        EXPECT_TRUE(out.str().empty());
        EXPECT_NE(err.str().find("Cannot read " + missing), std::string::npos)
            << err.str();
    }
    {
        std::ostringstream         out;
        std::ostringstream         err;
        FirmwareUpdateCommandHooks hooks;
        hooks.pOut = &out;
        hooks.pErr = &err;

        const auto corrupt = writeBytes("corrupt.embr", {0x01U, 0x02U, 0x03U});
        EXPECT_EQ(
            runFirmwareUpdate(corrupt.string(), "", 500U, hooks), EXIT_FAILURE
        );
        EXPECT_TRUE(out.str().empty());
        EXPECT_NE(err.str().find("Cannot read "), std::string::npos)
            << err.str();
    }
}

TEST_F(
    FirmwareUpdateCommandTest,
    AutoDetectFailsWhenNoDeckIsConnected
)
{
    const auto pkgPath =
        writePackage("v2.embr", makePackage(AppKind::Good, kV2));

    std::ostringstream         out;
    std::ostringstream         err;
    FirmwareUpdateCommandHooks hooks;
    hooks.updater.enumerator = []
    {
        return std::vector<SerialPortInfo>{
            makeOtherPort(kOtherPort, "STMicroelectronics", "STLink"),
        };
    };
    hooks.pOut = &out;
    hooks.pErr = &err;

    EXPECT_EQ(
        runFirmwareUpdate(pkgPath.string(), "", 500U, hooks), EXIT_FAILURE
    );
    EXPECT_TRUE(out.str().empty());
    EXPECT_NE(err.str().find("No VMX Deck found"), std::string::npos)
        << err.str();
}

TEST_F(
    FirmwareUpdateCommandTest,
    AutoDetectUpdatesTheOneConnectedDeck
)
{
    const auto pkgPath =
        writePackage("v2.embr", makePackage(AppKind::Good, kV2));

    std::ostringstream out;
    std::ostringstream err;
    const auto         hooks = hooksFor(m_deck, out, err);

    const int rc = runFirmwareUpdate(pkgPath.string(), "", 500U, hooks);

    ASSERT_EQ(rc, EXIT_SUCCESS) << err.str();
    EXPECT_TRUE(err.str().empty());
    EXPECT_EQ(m_touches, std::vector<std::string>{kAppPortA});
    EXPECT_EQ(m_opened, std::vector<std::string>{kBlPortA});
    EXPECT_EQ(m_deck.device.appVersion(), kV2);
    EXPECT_NE(
        out.str().find(
            std::string("Installing firmware 2.0.0 on the deck at ") + kAppPortA
        ),
        std::string::npos
    ) << out.str();
}

TEST_F(
    FirmwareUpdateCommandTest,
    TwoDecksAutoDetectPrefersAppOverBootloader
)
{
    const auto pkgPath =
        writePackage("v2.embr", makePackage(AppKind::Good, kV2));

    // Deck B is already in bootloader mode while Deck A is running its app.
    // Auto-detect must prefer the app port (Deck A).
    SimulatedDeck deckB(deviceOptions(2U), kAppPortB, kBlPortB, kUidB);
    deckB.installAndBoot(kV1);
    enterBootloader(deckB.device);
    ASSERT_EQ(deckB.device.mode(), SimDevice::Mode::Bootloader);

    std::ostringstream         out;
    std::ostringstream         err;
    FirmwareUpdateCommandHooks hooks;
    hooks.updater.enumerator = [this, &deckB]
    {
        std::vector<SerialPortInfo> ports;
        if (auto portB = deckB.currentPort())
        {
            ports.push_back(*portB);
        }
        if (auto portA = m_deck.currentPort())
        {
            ports.push_back(*portA);
        }
        return ports;
    };
    hooks.updater.touch = [this](const std::string &touched)
    {
        m_touches.push_back(touched);
        if (touched == kAppPortA)
        {
            enterBootloader(m_deck.device);
            return SerialTouchResult::Touched;
        }
        return SerialTouchResult::Failed;
    };
    hooks.updater.openTransport = [this, &deckB](
                                      const std::string &opened
                                  ) -> std::unique_ptr<ByteTransport>
    {
        m_opened.push_back(opened);
        SimDevice &target = (opened == kBlPortB) ? deckB.device : m_deck.device;
        return std::make_unique<SimTransport>(target);
    };
    hooks.updater.bootloaderTimeout = std::chrono::milliseconds(300);
    hooks.updater.appTimeout        = std::chrono::milliseconds(300);
    hooks.updater.openRetryTimeout  = std::chrono::milliseconds(100);
    hooks.updater.pollInterval      = std::chrono::milliseconds(5);
    hooks.pOut                      = &out;
    hooks.pErr                      = &err;

    const int rc = runFirmwareUpdate(pkgPath.string(), "", 500U, hooks);

    ASSERT_EQ(rc, EXIT_SUCCESS) << err.str();
    EXPECT_EQ(m_touches, std::vector<std::string>{kAppPortA});
    EXPECT_EQ(m_opened, std::vector<std::string>{kBlPortA});
    EXPECT_EQ(m_deck.device.appVersion(), kV2);
    EXPECT_EQ(deckB.device.mode(), SimDevice::Mode::Bootloader);
}

TEST_F(
    FirmwareUpdateCommandTest,
    TwoDecksExplicitPortSelectsSecondAndLeavesFirstUntouched
)
{
    const auto pkgPath =
        writePackage("v2.embr", makePackage(AppKind::Good, kV2));

    SimulatedDeck deckA(deviceOptions(3U), kAppPortA, kBlPortA, kUidA);
    SimulatedDeck deckB(deviceOptions(4U), kAppPortB, kBlPortB, kUidB);
    deckA.installAndBoot(kV1);
    deckB.installAndBoot(kV1);

    std::vector<std::string>   touches;
    std::vector<std::string>   opened;
    std::ostringstream         out;
    std::ostringstream         err;
    FirmwareUpdateCommandHooks hooks;
    hooks.updater.enumerator = [&deckA, &deckB]
    {
        std::vector<SerialPortInfo> ports;
        if (auto portA = deckA.currentPort())
        {
            ports.push_back(*portA);
        }
        if (auto portB = deckB.currentPort())
        {
            ports.push_back(*portB);
        }
        return ports;
    };
    hooks.updater.touch = [&touches, &deckA, &deckB](const std::string &touched)
    {
        touches.push_back(touched);
        if (touched == kAppPortA)
        {
            enterBootloader(deckA.device);
            return SerialTouchResult::Touched;
        }
        if (touched == kAppPortB)
        {
            enterBootloader(deckB.device);
            return SerialTouchResult::Touched;
        }
        return SerialTouchResult::Failed;
    };
    hooks.updater.openTransport = [&opened, &deckA, &deckB](
                                      const std::string &port
                                  ) -> std::unique_ptr<ByteTransport>
    {
        opened.push_back(port);
        SimDevice &target = (port == kBlPortB) ? deckB.device : deckA.device;
        return std::make_unique<SimTransport>(target);
    };
    hooks.updater.bootloaderTimeout = std::chrono::milliseconds(300);
    hooks.updater.appTimeout        = std::chrono::milliseconds(300);
    hooks.updater.openRetryTimeout  = std::chrono::milliseconds(100);
    hooks.updater.pollInterval      = std::chrono::milliseconds(5);
    hooks.pOut                      = &out;
    hooks.pErr                      = &err;

    const int rc = runFirmwareUpdate(pkgPath.string(), kAppPortB, 500U, hooks);

    ASSERT_EQ(rc, EXIT_SUCCESS) << err.str();
    EXPECT_EQ(touches, std::vector<std::string>{kAppPortB});
    EXPECT_EQ(opened, std::vector<std::string>{kBlPortB});
    EXPECT_EQ(deckA.device.appVersion(), kV1);
    EXPECT_EQ(deckB.device.appVersion(), kV2);
    EXPECT_NE(
        out.str().find(
            std::string("Installing firmware 2.0.0 on the deck at ") + kAppPortB
        ),
        std::string::npos
    ) << out.str();
    EXPECT_NE(
        out.str().find(
            std::string("Updated to 2.0.0 (running on ") + kAppPortB + ")"
        ),
        std::string::npos
    ) << out.str();
}

/* ==== FirmwareUpdateCommand: Simulated Deck (embr::boot_sim) ============== */

TEST_F(
    FirmwareUpdateCommandTest,
    WholeUpdatePrintsStagesProgressPercentagesAndAppPort
)
{
    // A 20 KiB body spans twenty 1 KiB writes (5% each), exercising both
    // branches of the 10%-step progress throttling.
    const auto pkgPath = writePackage(
        "v2_full.embr", makePackage(AppKind::Good, kV2, testKey(), 20480U)
    );

    std::ostringstream out;
    std::ostringstream err;
    const auto         hooks = hooksFor(m_deck, out, err);

    const int rc = runFirmwareUpdate(pkgPath.string(), kAppPortA, 500U, hooks);

    ASSERT_EQ(rc, EXIT_SUCCESS) << err.str();
    EXPECT_TRUE(err.str().empty());
    EXPECT_EQ(m_deck.device.mode(), SimDevice::Mode::App);
    EXPECT_EQ(m_deck.device.appVersion(), kV2);

    const std::string              text            = out.str();
    const std::vector<std::string> expectedInOrder = {
        std::string("Installing firmware 2.0.0 on the deck at ") + kAppPortA,
        "  Restarting into update mode",
        "  Waiting for the bootloader",
        "  Checking the package",
        "  Erasing",
        "  Writing",
        "    10%",
        "    20%",
        "    50%",
        "    100%",
        "  Verifying",
        "  Restarting the deck",
        "  Waiting for the new firmware to start",
        "  Done",
        std::string("Updated to 2.0.0 (running on ") + kAppPortA + ")",
    };
    size_t cursor = 0U;
    for (const auto &needle : expectedInOrder)
    {
        const size_t pos = text.find(needle, cursor);
        ASSERT_NE(pos, std::string::npos)
            << "Missing \"" << needle << "\" after offset " << cursor
            << " in:\n"
            << text;
        cursor = pos + needle.size();
    }

    // 5% increments must be throttled to 10%-spaced lines (10%..100%).
    EXPECT_EQ(text.find("    5%\n"), std::string::npos) << text;
    EXPECT_EQ(text.find("    15%\n"), std::string::npos) << text;
    int percentLines = 0;
    for (const auto &line : splitLines(text))
    {
        if (line.starts_with("    ") && line.ends_with('%'))
        {
            ++percentLines;
        }
    }
    EXPECT_EQ(percentLines, 10) << text;
}

TEST_F(
    FirmwareUpdateCommandTest,
    UnsignedPackagePrintsConsentPromptAndInstallsAfterButtonPress
)
{
    auto opts                = deviceOptions(5U);
    opts.consentPressAfterMs = 20U;
    SimulatedDeck deck(std::move(opts), kAppPortA, kBlPortA, kUidA);
    deck.installAndBoot(kV1);

    const auto pkgPath = writePackage(
        "v2_unsigned.embr", makePackage(AppKind::Good, kV2, std::nullopt)
    );

    std::ostringstream out;
    std::ostringstream err;
    const auto         hooks = hooksFor(deck, out, err);

    const int rc = runFirmwareUpdate(pkgPath.string(), kAppPortA, 500U, hooks);

    ASSERT_EQ(rc, EXIT_SUCCESS) << err.str();
    EXPECT_TRUE(err.str().empty());
    EXPECT_NE(
        out.str().find("  Press the deck's button to allow the update\n"),
        std::string::npos
    ) << out.str();
    EXPECT_EQ(deck.device.appVersion(), kV2);
}

TEST_F(
    FirmwareUpdateCommandTest,
    RefusedPackageFailsWithErrorAndPreservesOldFirmware
)
{
    // Unknown signing key -> bootloader refuses with bad-signature.
    {
        const auto badSigPath = writePackage(
            "bad_sig.embr", makePackage(AppKind::Good, kV2, testKey(0x77U))
        );

        std::ostringstream out;
        std::ostringstream err;
        const auto         hooks = hooksFor(m_deck, out, err);

        const int rc =
            runFirmwareUpdate(badSigPath.string(), kAppPortA, 500U, hooks);

        EXPECT_EQ(rc, EXIT_FAILURE);
        EXPECT_NE(out.str().find("  Checking the package\n"), std::string::npos)
            << out.str();
        EXPECT_NE(err.str().find("bad-signature"), std::string::npos)
            << err.str();
        EXPECT_EQ(m_deck.device.appVersion(), kV1);
    }

    // Wrong board ID -> host check refuses before erasing the deck.
    {
        SimulatedDeck deck(deviceOptions(6U), kAppPortA, kBlPortA, kUidA);
        deck.installAndBoot(kV1);
        const auto wrongBoardPath =
            writePackage("wrong_board.embr", makeWrongBoardPackage());

        std::ostringstream out;
        std::ostringstream err;
        const auto         hooks = hooksFor(deck, out, err);

        const int rc =
            runFirmwareUpdate(wrongBoardPath.string(), kAppPortA, 500U, hooks);

        EXPECT_EQ(rc, EXIT_FAILURE);
        EXPECT_NE(err.str().find("wrong-board"), std::string::npos)
            << err.str();
        EXPECT_EQ(deck.device.appVersion(), kV1);
    }
}

TEST_F(
    FirmwareUpdateCommandTest,
    DroppedLinkMidWriteFailsCleanly
)
{
    const auto pkgPath = writePackage(
        "v2_drop.embr", makePackage(AppKind::Good, kV2, testKey(), 6144U)
    );

    std::ostringstream out;
    std::ostringstream err;
    auto               hooks = hooksFor(m_deck, out, err);
    hooks.updater.openTransport =
        [this](const std::string &opened) -> std::unique_ptr<ByteTransport>
    {
        m_opened.push_back(opened);
        return std::make_unique<DroppingSimTransport>(m_deck.device, 2);
    };

    const int rc = runFirmwareUpdate(pkgPath.string(), kAppPortA, 500U, hooks);

    EXPECT_EQ(rc, EXIT_FAILURE);
    EXPECT_NE(out.str().find("  Writing\n"), std::string::npos) << out.str();
    EXPECT_NE(err.str().find("transport"), std::string::npos) << err.str();
    EXPECT_NE(err.str().find("simulated link drop"), std::string::npos)
        << err.str();
    EXPECT_NE(m_deck.device.appVersion(), kV2);
}

TEST_F(
    FirmwareUpdateCommandTest,
    WholeUpdateOverTcpSimServerUsesRealStreamTransport
)
{
    enterBootloader(m_deck.device);
    ASSERT_EQ(m_deck.device.mode(), SimDevice::Mode::Bootloader);

    const auto pkgPath =
        writePackage("v2_tcp.embr", makePackage(AppKind::Good, kV2));

    std::ostringstream out;
    std::ostringstream err;
    std::string        endpoint;
    int                rc = EXIT_FAILURE;
    {
        const embr::boot::sim::TcpSimServer server(m_deck.device);
        endpoint = "tcp:127.0.0.1:" + std::to_string(server.port());

        FirmwareUpdateCommandHooks hooks;
        hooks.updater.pollInterval = std::chrono::milliseconds(5);
        hooks.pOut                 = &out;
        hooks.pErr                 = &err;

        // Default openTransport (StreamTransport::open) talks to TcpSimServer.
        rc = runFirmwareUpdate(pkgPath.string(), endpoint, 1000U, hooks);
    }

    ASSERT_EQ(rc, EXIT_SUCCESS) << err.str();
    EXPECT_TRUE(err.str().empty());
    EXPECT_NE(
        out.str().find("Installing firmware 2.0.0 on the deck at " + endpoint),
        std::string::npos
    ) << out.str();
    EXPECT_NE(out.str().find("Updated to 2.0.0\n"), std::string::npos)
        << out.str();
    EXPECT_EQ(out.str().find("running on"), std::string::npos) << out.str();

    m_deck.device.run(1000U);
    EXPECT_EQ(m_deck.device.mode(), SimDevice::Mode::App);
    EXPECT_EQ(m_deck.device.appVersion(), kV2);
}
