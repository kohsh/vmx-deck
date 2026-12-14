/**
 * @file DeckFirmwareUpdateTest.cpp
 * @brief `vmxdeck::host_service::DeckFirmwareUpdate` (D-*) against the
 *        simulated device: the touch, finding the bootloader by the deck's
 *        chip ID, the update, and the app coming back.
 */

/* ==== Application Includes ================================================ */
#include "sim/SimHelpers.h"

/* ==== Library Includes ==================================================== */
#include <gtest/gtest.h>
#include <vmxdeck/host_service/DeckFirmwareUpdate.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <chrono>
#include <memory>
#include <string>
#include <vector>

using namespace vmxdeck::bltest;
using vmxdeck::host_service::DeckFirmwareUpdate;
using vmxdeck::host_service::DeckFirmwareUpdateConfig;
using vmxdeck::host_service::DeckUpdateProgress;
using vmxdeck::host_service::DeckUpdateStage;
using vmxdeck::server_transport::SerialPortInfo;
using vmxdeck::server_transport::SerialTouchResult;

namespace
{

constexpr uint32_t kV1 = 0x01000000U;
constexpr uint32_t kV2 = 0x02000000U;

const std::string kAppPort        = "/dev/cu.usbmodemDECK1";
const std::string kBootloaderPort = "/dev/cu.usbmodemDECK2";
const std::string kUid            = "0123456789AB";

/** @brief A deck running @p kV1 on the simulated device, as the OS lists it. */
class DeckFirmwareUpdateTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        m_device.install(makePackage(AppKind::Good, kV1).bytes());
        m_device.powerOn();
        m_device.run(1000);
        ASSERT_EQ(m_device.mode(), SimDevice::Mode::App);
    }

    /** @brief The port the device shows, by its mode. Each listing lets
     *         10 ms of the device's time pass, as a host's polling would. */
    std::vector<SerialPortInfo> ports()
    {
        m_device.run(10);
        SerialPortInfo info;
        info.vid = 0x0483U;
        info.pid = 0x5740U;
        if (m_device.mode() == SimDevice::Mode::App)
        {
            info.port         = kAppPort;
            info.serialNumber = "VXD-" + kUid;
        }
        else if (m_device.mode() == SimDevice::Mode::Bootloader)
        {
            info.port         = kBootloaderPort;
            info.serialNumber = "VXB-" + kUid;
        }
        else
        {
            return {};
        }
        return {info};
    }

    DeckFirmwareUpdateConfig config(
        const std::string &port = kAppPort
    )
    {
        DeckFirmwareUpdateConfig cfg;
        cfg.port       = port;
        cfg.enumerator = [this]
        {
            return ports();
        };
        cfg.touch = [this](const std::string &touched)
        {
            m_touches.push_back(touched);
            enterBootloader(m_device);
            return SerialTouchResult::Touched;
        };
        cfg.openTransport = [this](
                                const std::string &opened
                            ) -> std::unique_ptr<embr::boot::ByteTransport>
        {
            m_opened.push_back(opened);
            return std::make_unique<SimTransport>(m_device);
        };
        cfg.bootloaderTimeout = std::chrono::milliseconds(300);
        cfg.appTimeout        = std::chrono::milliseconds(300);
        cfg.pollInterval      = std::chrono::milliseconds(5);
        return cfg;
    }

    SimDevice                m_device{deviceOptions()};
    std::vector<std::string> m_touches;
    std::vector<std::string> m_opened;
};

} // namespace

TEST_F(
    DeckFirmwareUpdateTest,
    D01_FollowsTheDeckThroughItsBootloaderAndBack
)
{
    std::vector<DeckUpdateStage> stages;
    DeckFirmwareUpdate           job(config());
    const auto                   result = job.run(
        makePackage(AppKind::Good, kV2),
        [&stages](const DeckUpdateProgress &progress)
        {
            if (stages.empty() || (stages.back() != progress.stage))
            {
                stages.push_back(progress.stage);
            }
        }
    );

    ASSERT_TRUE(result.bOk) << result.message;
    EXPECT_EQ(m_touches, std::vector<std::string>{kAppPort});
    EXPECT_EQ(m_opened, std::vector<std::string>{kBootloaderPort});
    EXPECT_EQ(m_device.mode(), SimDevice::Mode::App);
    EXPECT_EQ(m_device.appVersion(), kV2);
    EXPECT_EQ(result.appPort, kAppPort);
    EXPECT_EQ(
        stages,
        (std::vector<DeckUpdateStage>{
            DeckUpdateStage::Touching, DeckUpdateStage::WaitingForBootloader,
            DeckUpdateStage::Updating, DeckUpdateStage::WaitingForApp,
            DeckUpdateStage::Done})
    );
}

TEST_F(
    DeckFirmwareUpdateTest,
    D02_LeavesAPortAnotherProgramHolds
)
{
    auto cfg  = config();
    cfg.touch = [](const std::string &)
    {
        return SerialTouchResult::Busy;
    };
    DeckFirmwareUpdate job(cfg);
    const auto         result = job.run(makePackage(AppKind::Good, kV2));

    EXPECT_FALSE(result.bOk);
    EXPECT_NE(result.message.find("quit the VMX Deck app"), std::string::npos)
        << result.message;
    EXPECT_FALSE(result.update.has_value());
    EXPECT_EQ(m_device.appVersion(), kV1);
}

TEST_F(
    DeckFirmwareUpdateTest,
    D03_StartsFromUpdateModeWithoutATouch
)
{
    enterBootloader(m_device);
    DeckFirmwareUpdate job(config(kBootloaderPort));
    const auto         result = job.run(makePackage(AppKind::Good, kV2));

    ASSERT_TRUE(result.bOk) << result.message;
    EXPECT_TRUE(m_touches.empty());
    EXPECT_EQ(m_device.appVersion(), kV2);
    EXPECT_EQ(result.appPort, kAppPort);
}

TEST_F(
    DeckFirmwareUpdateTest,
    D04_GivesUpWhenNoBootloaderAppears
)
{
    auto cfg  = config();
    cfg.touch = [](const std::string &)
    {
        return SerialTouchResult::Touched;
    };
    DeckFirmwareUpdate job(cfg);
    const auto         result = job.run(makePackage(AppKind::Good, kV2));

    EXPECT_FALSE(result.bOk);
    EXPECT_NE(result.message.find("VXB-" + kUid), std::string::npos)
        << result.message;
    EXPECT_TRUE(m_opened.empty());
    EXPECT_EQ(m_device.appVersion(), kV1);
}

TEST_F(
    DeckFirmwareUpdateTest,
    D05_ReportsTheUpdatersError
)
{
    DeckFirmwareUpdate job(config());
    auto               package = makePackage(AppKind::Good, kV2);
    // A package for another board: the bootloader's GET_INFO says no.
    fu::PackageInfo info;
    info.boardId     = VMXDECK_BL_BOARD_ID + 1U;
    info.loadAddress = VMXDECK_BL_APP_LOAD_ADDRESS;
    info.version     = kV2;
    package          = fu::PackageBuilder::build(
        makeAppBody(2048, AppKind::Good, 0), info, testKey(), 0
    );
    const auto result = job.run(package);

    EXPECT_FALSE(result.bOk);
    ASSERT_TRUE(result.update.has_value());
    EXPECT_EQ(result.update->error, fu::UpdateError::WrongBoard);
    EXPECT_NE(result.message.find("wrong-board"), std::string::npos)
        << result.message;
}

TEST_F(
    DeckFirmwareUpdateTest,
    D06_RefusesAPortThatIsNotADeck
)
{
    DeckFirmwareUpdate job(config("/dev/cu.somethingElse"));
    const auto         result = job.run(makePackage(AppKind::Good, kV2));

    EXPECT_FALSE(result.bOk);
    EXPECT_TRUE(m_touches.empty());
    EXPECT_EQ(m_device.appVersion(), kV1);
}

TEST(
    DeckFirmwareUpdateNames,
    D07_ChipIdFromEitherSerial
)
{
    EXPECT_EQ(DeckFirmwareUpdate::deckUid("VXD-ABC"), "ABC");
    EXPECT_EQ(DeckFirmwareUpdate::deckUid("VXB-ABC"), "ABC");
    EXPECT_EQ(DeckFirmwareUpdate::deckUid("VXD-"), "");
    EXPECT_EQ(DeckFirmwareUpdate::deckUid("ABC"), "");
    SerialPortInfo info;
    info.serialNumber = "VXB-1";
    EXPECT_TRUE(DeckFirmwareUpdate::isBootloaderPort(info));
    info.serialNumber = "VXD-1";
    EXPECT_FALSE(DeckFirmwareUpdate::isBootloaderPort(info));
}
