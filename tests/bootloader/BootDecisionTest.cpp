/**
 * @file BootDecisionTest.cpp
 * @brief B-*: the boot decision on the simulated device: no app, corrupt
 *        images, requests, the button, trials, crash loops and torn words.
 */

/* ==== Application Includes ================================================ */
#include "sim/SimHelpers.h"

/* ==== Library Includes ==================================================== */
#include <embr/boot/contract/slot_layout.h>

/* ==== Standard Library Includes =========================================== */
#include <gtest/gtest.h>

using namespace vmxdeck::bltest;

namespace
{

/** @brief A device with @p package installed (as if by a finished update). */
SimDevice &
installed
(
    SimDevice         &device,
    const fu::Package &package,
    bool               bConfirmed = true
)
{
    device.install(package.bytes(), bConfirmed);
    device.powerOn();
    return device;
}

} // namespace

TEST(
    BootDecision,
    B01_BlankFlashStaysInUpdateMode
)
{
    SimDevice device(deviceOptions());
    device.powerOn();
    EXPECT_EQ(device.mode(), SimDevice::Mode::Bootloader);
    EXPECT_EQ(device.lastBoot().reason, EMBR_BOOT_REASON_NO_APP);
    device.run(60000);
    EXPECT_EQ(device.mode(), SimDevice::Mode::Bootloader)
        << "no idle timeout without an app";
}

TEST(
    BootDecision,
    B02_ConfirmedAppStarts
)
{
    SimDevice device(deviceOptions());
    installed(device, makePackage(AppKind::Good, 0x01000000));
    ASSERT_EQ(device.mode(), SimDevice::Mode::App);
    EXPECT_EQ(device.appVersion(), 0x01000000U);
    EXPECT_EQ(device.lastBoot().reason, EMBR_BOOT_REASON_NONE);
}

TEST(
    BootDecision,
    B03_CorruptBodyIsNotStarted
)
{
    SimDevice  device(deviceOptions());
    const auto package = makePackage(AppKind::Good, 1);
    device.install(package.bytes());
    device.flash().poke(VMXDECK_BL_APP_LOAD_ADDRESS + 0x300, {0x00});
    device.powerOn();
    EXPECT_EQ(device.mode(), SimDevice::Mode::Bootloader);
    EXPECT_EQ(device.lastBoot().reason, EMBR_BOOT_REASON_CORRUPT);
}

TEST(
    BootDecision,
    B04_BadVectorsAreNotStarted
)
{
    SimDevice       device(deviceOptions());
    fu::PackageInfo info;
    info.boardId     = VMXDECK_BL_BOARD_ID;
    info.loadAddress = VMXDECK_BL_APP_LOAD_ADDRESS;
    auto body        = makeAppBody(1024, AppKind::Good);
    body[3]          = 0x30; // SP 0x30018000: outside RAM
    device.install(fu::PackageBuilder::build(body, info, testKey()).bytes());
    device.powerOn();
    EXPECT_EQ(device.lastBoot().reason, EMBR_BOOT_REASON_CORRUPT);
}

TEST(
    BootDecision,
    B05_RequestEntersAndIdleTimeoutReturnsToApp
)
{
    SimDevice device(deviceOptions());
    installed(device, makePackage(AppKind::Good, 1));
    device.run(1000);
    ASSERT_TRUE(device.requestBootloader());
    EXPECT_EQ(device.mode(), SimDevice::Mode::Bootloader);
    EXPECT_EQ(device.lastBoot().reason, EMBR_BOOT_REASON_REQUESTED);
    device.run(device.config().idleTimeoutMs - 10);
    EXPECT_EQ(device.mode(), SimDevice::Mode::Bootloader);
    device.run(20);
    EXPECT_EQ(device.mode(), SimDevice::Mode::App)
        << "a confirmed app comes back after the idle timeout";
}

TEST(
    BootDecision,
    B06_ButtonEntersUpdateMode
)
{
    SimDevice device(deviceOptions());
    installed(device, makePackage(AppKind::NoUsb, 1));
    device.run(1000);
    EXPECT_FALSE(device.requestBootloader()) << "the no-USB app can't be asked";
    device.resetWithButton();
    EXPECT_EQ(device.mode(), SimDevice::Mode::Bootloader);
    EXPECT_EQ(device.lastBoot().reason, EMBR_BOOT_REASON_BUTTON);
}

TEST(
    BootDecision,
    B07_NewAppGetsThreeTrialsThenStops
)
{
    SimDevice device(deviceOptions());
    installed(device, makePackage(AppKind::Hang, 1), false);
    EXPECT_EQ(device.mode(), SimDevice::Mode::App);
    device.run(10000);
    EXPECT_EQ(device.appStarts(), 3);
    EXPECT_EQ(device.mode(), SimDevice::Mode::Bootloader);
    EXPECT_EQ(device.lastBoot().reason, EMBR_BOOT_REASON_FAILED_TRIALS);
}

TEST(
    BootDecision,
    B08_CrashingNewAppIsReported
)
{
    SimDevice device(deviceOptions());
    installed(device, makePackage(AppKind::Crash, 1), false);
    device.run(5000);
    EXPECT_EQ(device.lastBoot().reason, EMBR_BOOT_REASON_FAILED_TRIALS);

    SimTransport         transport(device);
    fu::BootloaderClient client(transport);
    const auto           info = client.getInfo();
    ASSERT_TRUE(info.ok());
    EXPECT_EQ(info.value.lastFault, 0x0BADC0DEU);
    EXPECT_EQ(info.value.prefix.entryReason, EMBR_BOOT_REASON_FAILED_TRIALS);
}

TEST(
    BootDecision,
    B09_ConfirmedAppCrashLoopStopsAfterFive
)
{
    SimDevice device(deviceOptions());
    installed(device, makePackage(AppKind::LateCrash, 1));
    device.run(5000);
    EXPECT_EQ(device.mode(), SimDevice::Mode::Bootloader);
    EXPECT_EQ(device.lastBoot().reason, EMBR_BOOT_REASON_CRASH_LOOP);
    EXPECT_EQ(device.appStarts(), EMBR_BOOT_MAILBOX_CRASH_LIMIT);
}

TEST(
    BootDecision,
    B10_ConfirmingClearsTrials
)
{
    SimDevice device(deviceOptions());
    installed(device, makePackage(AppKind::Good, 1), false);
    device.run(1000);
    for (int i = 0; i < 5; ++i)
    {
        device.reset(EMBR_BOOT_RESET_PIN);
        device.run(1000);
        EXPECT_EQ(device.mode(), SimDevice::Mode::App);
    }
    EXPECT_EQ(
        device.flash().peekWord(
            VMXDECK_BL_SLOT_ADDRESS + EMBR_BOOT_SLOT_OFF_CONFIRMED
        ),
        EMBR_BOOT_SLOT_SET_CONFIRMED
    );
}

TEST(
    BootDecision,
    B11_TornConfirmedCountsAsSetAndIsSolidified
)
{
    SimDevice device(deviceOptions());
    device.install(makePackage(AppKind::Good, 1).bytes(), false);
    std::vector<uint8_t> const torn = {
        0x43,
        0x4F,
        0xFF,
        0xFF,
    }; // "CO" of "CONF": the rest not yet cleared
    device.flash().poke(
        VMXDECK_BL_SLOT_ADDRESS + EMBR_BOOT_SLOT_OFF_CONFIRMED, torn
    );
    device.powerOn();
    EXPECT_EQ(device.mode(), SimDevice::Mode::App);
    EXPECT_TRUE(device.lastBoot().bAppConfirmed);
    EXPECT_EQ(
        device.flash().peekWord(
            VMXDECK_BL_SLOT_ADDRESS + EMBR_BOOT_SLOT_OFF_CONFIRMED
        ),
        EMBR_BOOT_SLOT_SET_CONFIRMED
    );
    EXPECT_EQ(device.flash().violations(), 0);
}

TEST(
    BootDecision,
    B12_PowerOnResetsTheMailbox
)
{
    SimDevice device(deviceOptions());
    installed(device, makePackage(AppKind::LateCrash, 1));
    device.run(250);
    EXPECT_GT(device.mailbox().crashCount, 0U);
    device.powerOn();
    EXPECT_EQ(device.mailbox().crashCount, 0U)
        << "a power cycle starts the crash budget afresh";
    EXPECT_EQ(device.mode(), SimDevice::Mode::App);
}
