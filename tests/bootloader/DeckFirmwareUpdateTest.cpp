/**
 * @file DeckFirmwareUpdateTest.cpp
 * @brief VMX Deck-specific bootloader host integration tests: USB identity
 *        contract (`VXD-` / `VXB-`), `DeckFirmwareUpdate` wiring onto
 *        `embr::boot::DeviceUpdater`, and `ClientHost::updateFirmware()` (D08).
 *
 * Generic Embr Boot core, protocol, image, power-cut, transport, and
 * `DeviceUpdater` tests live in Embr's `embr_boot_tests`.
 */

/* ==== Application Includes ================================================ */
#include "sim/SimHelpers.h"

/* ==== Library Includes ==================================================== */
#include <gtest/gtest.h>
#include <vmx/mock/MockVolumeMixer.h>
#include <vmxdeck/bootloader_board/bl_usb_identity.h>
#include <vmxdeck/host_service/ClientHost.h>
#include <vmxdeck/host_service/DeckFirmwareUpdate.h>
#include <vmxdeck/wire_protocol/usb_identity.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace vmxdeck::bltest;
using embr::link::SerialPortInfo;
using embr::link::SerialTouchResult;
using vmxdeck::host_service::DeckFirmwareUpdate;
using vmxdeck::host_service::DeckFirmwareUpdateConfig;
using vmxdeck::host_service::DeckUpdateProgress;
using vmxdeck::host_service::DeckUpdateStage;

namespace
{

constexpr uint32_t kV1 = 0x01000000U;
constexpr uint32_t kV2 = 0x02000000U;

constexpr const char *kAppPort        = "/dev/cu.usbmodemDECK1";
constexpr const char *kBootloaderPort = "/dev/cu.usbmodemDECK2";
constexpr const char *kUid            = "0123456789AB";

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
            info.serialNumber = std::string("VXD-") + kUid;
        }
        else if (m_device.mode() == SimDevice::Mode::Bootloader)
        {
            info.port         = kBootloaderPort;
            info.serialNumber = std::string("VXB-") + kUid;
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
        cfg.openRetryTimeout  = std::chrono::milliseconds(100);
        cfg.pollInterval      = std::chrono::milliseconds(5);
        return cfg;
    }

    SimDevice                m_device{deviceOptions()};
    std::vector<std::string> m_touches;
    std::vector<std::string> m_opened;
};

/** @brief A transport to @p device that holds @p mutex for each call, so the
 *         host's port watcher can list ports meanwhile. */
class LockedSimTransport : public embr::boot::ByteTransport
{
  public:
    LockedSimTransport(
        SimDevice  &device,
        std::mutex &mutex
    )
    : m_inner(device), m_mutex(mutex)
    {
    }

    void write(
        std::span<const uint8_t> data
    ) override
    {
        const std::scoped_lock lock(m_mutex);
        m_inner.write(data);
    }

    size_t read(
        std::span<uint8_t>        buffer,
        std::chrono::milliseconds timeout
    ) override
    {
        const std::scoped_lock lock(m_mutex);
        return m_inner.read(buffer, timeout);
    }

    void sleep(
        std::chrono::milliseconds duration
    ) override
    {
        const std::scoped_lock lock(m_mutex);
        m_inner.sleep(duration);
    }

  private:
    SimTransport m_inner;
    std::mutex  &m_mutex;
};

bool
waitForHost
(
    const vmxdeck::host_service::ClientHost &host,
    const std::function<bool(const vmxdeck::host_service::ClientHostSnapshot &)>
        &pred
)
{
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (std::chrono::steady_clock::now() < deadline)
    {
        if (pred(host.snapshot()))
        {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return false;
}

} // namespace

// C-07 (part): the bootloader's strings score 0 in released hosts'
// scoreSerialPort(): no "VXD-" serial, no "VMX Deck" anywhere.
TEST(
    BootloaderUsbIdentity,
    StringsAvoidReleasedHostMatches
)
{
    const std::string manufacturer = VMXDECK_BL_USB_MANUFACTURER_STR;
    const std::string product      = VMXDECK_BL_USB_PRODUCT_STR;
    const std::string serial       = VMXDECK_BL_USB_SERIAL_PREFIX_STR;
    EXPECT_EQ(manufacturer.find("VMX Deck"), std::string::npos);
    EXPECT_EQ(product.find("VMX Deck"), std::string::npos);
    EXPECT_EQ(product.find("VMX Deck Audio Controller"), std::string::npos);
    EXPECT_NE(serial.rfind("VXD-", 0), 0U);
}

// Hosts follow a deck into its bootloader by the copy in usb_identity.h.
TEST(
    BootloaderUsbIdentity,
    HostCopyMatchesTheBootloader
)
{
    EXPECT_STREQ(
        VMXDECK_USB_BOOTLOADER_MANUFACTURER_STR, VMXDECK_BL_USB_MANUFACTURER_STR
    );
    EXPECT_STREQ(
        VMXDECK_USB_BOOTLOADER_PRODUCT_STR, VMXDECK_BL_USB_PRODUCT_STR
    );
    EXPECT_STREQ(
        VMXDECK_USB_BOOTLOADER_SERIAL_PREFIX_STR,
        VMXDECK_BL_USB_SERIAL_PREFIX_STR
    );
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
    info.port         = kBootloaderPort;
    info.serialNumber = "VXB-1";
    EXPECT_TRUE(DeckFirmwareUpdate::isBootloaderPort(info));
    SerialPortInfo appInfo;
    appInfo.port         = kAppPort;
    appInfo.serialNumber = "VXD-1";
    EXPECT_FALSE(DeckFirmwareUpdate::isBootloaderPort(appInfo));
    EXPECT_EQ(DeckFirmwareUpdate::findDeckPort({info, appInfo}), kAppPort);
    EXPECT_EQ(DeckFirmwareUpdate::findDeckPort({info}), kBootloaderPort);
}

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

TEST(
    ClientHostFirmwareUpdate,
    D08_PausesTheSerialSourceUpdatesAndResumes
)
{
    using vmxdeck::host_service::ClientHost;
    using vmxdeck::host_service::ClientHostConfig;
    using vmxdeck::host_service::ClientHostEventKind;
    using vmxdeck::host_service::ClientHostSnapshot;
    using vmxdeck::host_service::FirmwareUpdateStep;

    std::mutex mutex;
    SimDevice  device{deviceOptions()};
    device.install(makePackage(AppKind::Good, kV1).bytes());
    device.powerOn();
    device.run(1000);

    // The app's port never opens (no such path), but it is still a client.
    const auto ports = [&mutex, &device]
    {
        const std::scoped_lock      lock(mutex);
        std::vector<SerialPortInfo> list;
        device.run(10);
        SerialPortInfo info;
        info.vid          = 0x0483U;
        info.pid          = 0x5740U;
        info.manufacturer = "VMX Deck";
        info.product      = "VMX Deck Audio Controller";
        if (device.mode() == SimDevice::Mode::App)
        {
            info.port         = "/nonexistent/vmxdeck-app";
            info.serialNumber = std::string("VXD-") + kUid;
            list.push_back(info);
        }
        else if (device.mode() == SimDevice::Mode::Bootloader)
        {
            info.port         = "/nonexistent/vmxdeck-bootloader";
            info.serialNumber = std::string("VXB-") + kUid;
            list.push_back(info);
        }
        return list;
    };

    ClientHostConfig cfg;
    cfg.serial.bEnabled             = true;
    cfg.serial.pollInterval         = std::chrono::milliseconds(5);
    cfg.serial.enumerator           = ports;
    cfg.firmwareUpdate.pollInterval = std::chrono::milliseconds(5);
    cfg.firmwareUpdate.touch        = [&mutex, &device](const std::string &)
    {
        const std::scoped_lock lock(mutex);
        enterBootloader(device);
        return SerialTouchResult::Touched;
    };
    cfg.firmwareUpdate.openTransport = [&mutex, &device](const std::string &)
        -> std::unique_ptr<embr::boot::ByteTransport>
    {
        return std::make_unique<LockedSimTransport>(device, mutex);
    };

    ClientHost host(std::make_shared<vmx::mock::MockVolumeMixer>(), cfg);
    ASSERT_TRUE(host.start());
    ASSERT_TRUE(waitForHost(
        host, [](const ClientHostSnapshot &s) { return s.clients.size() == 1U; }
    ));
    const uint64_t deckId = host.snapshot().clients[0].id;

    EXPECT_FALSE(
        host.updateFirmware(deckId + 100U, makePackage(AppKind::Good, kV2))
    );
    ASSERT_TRUE(host.updateFirmware(deckId, makePackage(AppKind::Good, kV2)));
    EXPECT_FALSE(host.updateFirmware(deckId, makePackage(AppKind::Good, kV2)))
        << "one update at a time";

    ASSERT_TRUE(waitForHost(
        host,
        [](const ClientHostSnapshot &s)
        {
            return !vmxdeck::host_service::isFirmwareUpdateRunning(
                s.firmwareUpdate.step
            );
        }
    ));
    const auto update = host.snapshot().firmwareUpdate;
    EXPECT_EQ(update.step, FirmwareUpdateStep::Succeeded) << update.message;
    EXPECT_EQ(update.percent, 100U);
    EXPECT_EQ(update.version, "2.0.0");
    {
        const std::scoped_lock lock(mutex);
        EXPECT_EQ(device.appVersion(), kV2);
    }

    // The serial source came back and found the deck again.
    ASSERT_TRUE(waitForHost(
        host, [](const ClientHostSnapshot &s) { return s.clients.size() == 1U; }
    ));
    EXPECT_NE(host.snapshot().clients[0].id, deckId);

    std::vector<FirmwareUpdateStep> steps;
    for (const auto &event : host.takeEvents())
    {
        if (event.kind == ClientHostEventKind::FirmwareUpdateChanged &&
            (steps.empty() || (steps.back() != event.firmwareUpdate.step)))
        {
            steps.push_back(event.firmwareUpdate.step);
        }
    }
    ASSERT_FALSE(steps.empty());
    EXPECT_EQ(steps.front(), FirmwareUpdateStep::Starting);
    EXPECT_NE(
        std::ranges::find(steps, FirmwareUpdateStep::Writing), steps.end()
    );
    EXPECT_EQ(steps.back(), FirmwareUpdateStep::Succeeded);
    host.stop();
}
