/**
 * @file UpdateFlowTest.cpp
 * @brief H-*: the host Updater and BootloaderClient against the real
 *        bootloader core on the simulated device.
 */

/* ==== Application Includes ================================================ */
#include "sim/SimHelpers.h"

/* ==== Library Includes ==================================================== */
#include <vmxdeck/boot_contract/slot_layout.h>

/* ==== Standard Library Includes =========================================== */
#include <gtest/gtest.h>

using namespace vmxdeck::bltest;

namespace
{

constexpr uint32_t kV1 = 0x01000000;
constexpr uint32_t kV2 = 0x02000000;

/** @brief A device running a confirmed v1, now in update mode. */
void
startWithV1
(
    SimDevice &device,
    AppKind    kind = AppKind::Good
)
{
    device.install(makePackage(kind, kV1).bytes());
    device.powerOn();
    device.run(1000);
    enterBootloader(device);
    ASSERT_EQ(device.mode(), SimDevice::Mode::Bootloader);
}

/** @brief After an update: the new app runs, confirms, and nothing broke the flash rules. */
void
expectRunning
(
    SimDevice &device,
    uint32_t   version
)
{
    device.run(1000);
    EXPECT_EQ(device.mode(), SimDevice::Mode::App);
    EXPECT_EQ(device.appVersion(), version);
    EXPECT_EQ(
        device.flash().peekWord(
            VMXDECK_BL_SLOT_ADDRESS + VMXDECK_SLOT_OFF_CONFIRMED
        ),
        VMXDECK_SLOT_SET_CONFIRMED
    );
    EXPECT_EQ(device.flash().violations(), 0);
}

} // namespace

TEST(
    UpdateFlow,
    H01_SignedUpdateOntoBlankDevice
)
{
    SimDevice device(deviceOptions());
    device.powerOn();
    const auto result = runUpdate(device, makePackage(AppKind::Good, kV2));
    ASSERT_TRUE(result.ok()) << result.message;
    EXPECT_FALSE(result.bConsented);
    EXPECT_FALSE(result.bResumed);
    expectRunning(device, kV2);
}

TEST(
    UpdateFlow,
    H02_SignedUpdateReplacesRunningApp
)
{
    SimDevice device(deviceOptions());
    startWithV1(device);
    const auto result =
        runUpdate(device, makePackage(AppKind::Good, kV2, testKey(), 6000, 3));
    ASSERT_TRUE(result.ok()) << result.message;
    expectRunning(device, kV2);
}

TEST(
    UpdateFlow,
    H03_UnsignedUpdateWithConsent
)
{
    auto options                = deviceOptions();
    options.consentPressAfterMs = 2000;
    SimDevice device(options);
    startWithV1(device);
    const auto result =
        runUpdate(device, makePackage(AppKind::Good, kV2, std::nullopt));
    ASSERT_TRUE(result.ok()) << result.message;
    EXPECT_TRUE(result.bConsented);
    expectRunning(device, kV2);
}

TEST(
    UpdateFlow,
    H04_UnsignedUpdateWithoutConsentKeepsOldApp
)
{
    SimDevice device(deviceOptions());
    startWithV1(device);
    const uint64_t opsBefore = device.flash().ops();
    const auto     result =
        runUpdate(device, makePackage(AppKind::Good, kV2, std::nullopt));
    EXPECT_EQ(result.error, fu::UpdateError::ConsentDenied);
    EXPECT_EQ(device.flash().ops(), opsBefore)
        << "nothing is erased before consent";
    device.reset(VMXDECK_RESET_PIN);
    EXPECT_EQ(device.mode(), SimDevice::Mode::App);
    EXPECT_EQ(device.appVersion(), kV1);
}

TEST(
    UpdateFlow,
    H04b_AComputerThatStopsWaitingForConsentLeavesItRefused
)
{
    SimDevice device(deviceOptions());
    startWithV1(device);
    fu::UpdaterOptions impatient;
    impatient.consentTimeout = std::chrono::milliseconds(1000);
    const auto result        = runUpdate(
        device, makePackage(AppKind::Good, kV2, std::nullopt), impatient
    );
    EXPECT_EQ(result.error, fu::UpdateError::ConsentDenied);

    SimTransport         transport(device);
    fu::BootloaderClient client(transport);
    const auto           status = client.status();
    ASSERT_TRUE(status.ok());
    EXPECT_EQ(status.value.state, VMXDECK_BL_STATE_IDLE);
    EXPECT_EQ(status.value.lastError, VMXDECK_BL_ERR_CONSENT_DENIED)
        << "the screen says it was not accepted";
}

TEST(
    UpdateFlow,
    H05_UnknownKeyNeedsConsent
)
{
    auto options                = deviceOptions();
    options.consentPressAfterMs = 100;
    SimDevice device(options);
    startWithV1(device);
    const auto result = runUpdate(
        device, makePackage(AppKind::Good, kV2, testKey(0x77), 2048, 0, 1)
    );
    ASSERT_TRUE(result.ok()) << result.message;
    EXPECT_TRUE(result.bConsented);
    expectRunning(device, kV2);
}

TEST(
    UpdateFlow,
    H06_BadSignatureFromKnownKeyIsRefused
)
{
    SimDevice device(deviceOptions());
    startWithV1(device);
    // Slot 0's id with another key's signature.
    const uint64_t opsBefore = device.flash().ops();
    const auto     result    = runUpdate(
        device, makePackage(AppKind::Good, kV2, testKey(0x77), 2048, 0, 0)
    );
    EXPECT_EQ(result.error, fu::UpdateError::BadSignature);
    EXPECT_EQ(device.flash().ops(), opsBefore);

    // The refusal is the last error, which the deck's screen shows.
    SimTransport         transport(device);
    fu::BootloaderClient client(transport);
    const auto           status = client.status();
    ASSERT_TRUE(status.ok());
    EXPECT_EQ(status.value.lastError, VMXDECK_BL_ERR_BAD_SIGNATURE);
}

TEST(
    UpdateFlow,
    H07_WrongBoardAndTooLargeAreRefusedByTheHost
)
{
    SimDevice device(deviceOptions());
    startWithV1(device);
    fu::PackageInfo info;
    info.boardId          = 0x12345678;
    info.loadAddress      = VMXDECK_BL_APP_LOAD_ADDRESS;
    const auto wrongBoard = fu::PackageBuilder::build(
        makeAppBody(1024, AppKind::Good), info, testKey()
    );
    EXPECT_EQ(runUpdate(device, wrongBoard).error, fu::UpdateError::WrongBoard);

    const auto tooLarge =
        makePackage(AppKind::Good, kV2, testKey(), VMXDECK_BL_SLOT_SIZE);
    EXPECT_EQ(runUpdate(device, tooLarge).error, fu::UpdateError::TooLarge);
    EXPECT_EQ(device.flash().violations(), 0);
}

TEST(
    UpdateFlow,
    H07b_WithoutTheHostsChecksTheDeviceRefusesAndSaysWhy
)
{
    SimDevice device(deviceOptions());
    startWithV1(device);
    fu::UpdaterOptions deckOnly;
    deckOnly.bSkipHostChecks = true;
    const auto lastError     = [&device]
    {
        SimTransport         transport(device);
        fu::BootloaderClient client(transport);
        return client.status().value.lastError;
    };

    fu::PackageInfo info;
    info.boardId      = 0x12345678;
    info.loadAddress  = VMXDECK_BL_APP_LOAD_ADDRESS;
    const auto result = runUpdate(
        device,
        fu::PackageBuilder::build(
            makeAppBody(1024, AppKind::Good), info, testKey()
        ),
        deckOnly
    );
    EXPECT_EQ(result.error, fu::UpdateError::WrongBoard);
    EXPECT_EQ(result.deviceStatus, VMXDECK_BL_ERR_WRONG_BOARD);
    EXPECT_EQ(lastError(), VMXDECK_BL_ERR_WRONG_BOARD);

    EXPECT_EQ(
        runUpdate(
            device,
            makePackage(AppKind::Good, kV2, testKey(), VMXDECK_BL_SLOT_SIZE),
            deckOnly
        )
            .deviceStatus,
        VMXDECK_BL_ERR_TOO_LARGE
    );
    EXPECT_EQ(lastError(), VMXDECK_BL_ERR_TOO_LARGE);

    info.boardId          = VMXDECK_BL_BOARD_ID;
    info.minProtocolMinor = 99;
    EXPECT_EQ(
        runUpdate(
            device,
            fu::PackageBuilder::build(
                makeAppBody(1024, AppKind::Good), info, testKey()
            ),
            deckOnly
        )
            .deviceStatus,
        VMXDECK_BL_ERR_NEEDS_NEWER_BOOTLOADER
    );
    EXPECT_EQ(lastError(), VMXDECK_BL_ERR_NEEDS_NEWER_BOOTLOADER);
    EXPECT_EQ(device.flash().violations(), 0);
}

TEST(
    UpdateFlow,
    H08_BeginChecksTheHeaderItself
)
{
    SimDevice device(deviceOptions());
    startWithV1(device);
    SimTransport         transport(device);
    fu::BootloaderClient client(transport);

    fu::PackageInfo info;
    info.boardId          = 0x12345678;
    info.loadAddress      = VMXDECK_BL_APP_LOAD_ADDRESS;
    const auto wrongBoard = fu::PackageBuilder::build(
        makeAppBody(1024, AppKind::Good), info, testKey()
    );
    EXPECT_EQ(
        client.begin(wrongBoard.headerBytes(), 0).status,
        VMXDECK_BL_ERR_WRONG_BOARD
    );

    auto header  = makePackage(AppKind::Good, kV2).headerBytes();
    header[40]  ^= 1U;
    EXPECT_EQ(client.begin(header, 0).status, VMXDECK_BL_ERR_BAD_HEADER);
}

TEST(
    UpdateFlow,
    H09_LowBrownOutLevelRefusesToWrite
)
{
    auto options   = deviceOptions();
    options.borRaw = 3; // BOR off
    SimDevice device(options);
    startWithV1(device);
    const uint64_t opsBefore = device.flash().ops();
    EXPECT_EQ(
        runUpdate(device, makePackage(AppKind::Good, kV2)).error,
        fu::UpdateError::UnsafePower
    );
    EXPECT_EQ(device.flash().ops(), opsBefore);
}

TEST(
    UpdateFlow,
    H10_InterruptedUploadResumes
)
{
    SimDevice device(deviceOptions());
    startWithV1(device);
    const auto package = makePackage(AppKind::Good, kV2, testKey(), 8192);
    {
        SimTransport         transport(device);
        fu::BootloaderClient client(transport);
        ASSERT_TRUE(client.begin(package.headerBytes(), 0).ok());
        for (int i = 0; i < 200 && client.status().value.state !=
                                       VMXDECK_BL_STATE_RECEIVING;
             ++i)
        {
            transport.sleep(std::chrono::milliseconds(10));
        }
        ASSERT_TRUE(client.write(0, package.body().subspan(0, 1024)).ok());
        ASSERT_TRUE(
            client.write(1024, package.body().subspan(1024, 1024)).ok()
        );
    }
    // The host went away; the device was reset into update mode again.
    device.reset(VMXDECK_RESET_PIN);
    ASSERT_EQ(device.mode(), SimDevice::Mode::Bootloader);
    EXPECT_EQ(device.lastBoot().reason, VMXDECK_BL_REASON_UNFINISHED);

    const auto result = runUpdate(device, package);
    ASSERT_TRUE(result.ok()) << result.message;
    EXPECT_TRUE(result.bResumed);
    expectRunning(device, kV2);
}

TEST(
    UpdateFlow,
    H11_ADifferentImageDoesNotResume
)
{
    SimDevice device(deviceOptions());
    startWithV1(device);
    {
        SimTransport         transport(device);
        fu::BootloaderClient client(transport);
        const auto           first = makePackage(AppKind::Good, kV2);
        ASSERT_TRUE(client.begin(first.headerBytes(), 0).ok());
        transport.sleep(std::chrono::milliseconds(500));
        ASSERT_TRUE(client.write(0, first.body().subspan(0, 1024)).ok());
    }
    const auto result = runUpdate(
        device, makePackage(AppKind::Good, kV2 + 1, testKey(), 2048, 9)
    );
    ASSERT_TRUE(result.ok()) << result.message;
    EXPECT_FALSE(result.bResumed);
    expectRunning(device, kV2 + 1);
}

TEST(
    UpdateFlow,
    H12_LostFramesAreRetried
)
{
    SimDevice device(deviceOptions());
    startWithV1(device);
    SimTransport         transport(device);
    fu::BootloaderClient client(transport);
    fu::Updater          updater(client);
    transport.dropWrites(1); // the ABORT
    const auto package = makePackage(AppKind::Good, kV2, testKey(), 4096);
    const auto result  = updater.run(package);
    ASSERT_TRUE(result.ok()) << result.message;

    // A WRITE answered but whose answer was lost is simply sent again.
    device.run(1000);
    enterBootloader(device);
    ASSERT_TRUE(
        client.begin(package.headerBytes(), VMXDECK_BL_BEGIN_ERASE_ANYWAY).ok()
    );
    transport.sleep(std::chrono::milliseconds(500));
    for (int i = 0; i < 3; ++i)
    {
        EXPECT_TRUE(client.write(0, package.body().subspan(0, 1024)).ok());
    }
    EXPECT_EQ(device.flash().violations(), 0);
}

TEST(
    UpdateFlow,
    H13_LargeImageSpansAllSectors
)
{
    SimDevice device(deviceOptions());
    startWithV1(device);
    const auto result = runUpdate(
        device, makePackage(AppKind::Good, kV2, testKey(), size_t{440} * 1024)
    );
    ASSERT_TRUE(result.ok()) << result.message;
    expectRunning(device, kV2);
}

TEST(
    UpdateFlow,
    H14_ProtocolEdges
)
{
    SimDevice device(deviceOptions());
    device.powerOn();
    SimTransport         transport(device);
    fu::BootloaderClient client(transport);
    const uint8_t        data[4] = {1, 2, 3, 4};
    EXPECT_EQ(client.write(0, data).status, VMXDECK_BL_ERR_BAD_STATE);
    EXPECT_EQ(client.finish().status, VMXDECK_BL_ERR_BAD_STATE);
    EXPECT_EQ(
        client.request(0x05, {}, std::chrono::milliseconds(100), 1).at(0),
        VMXDECK_BL_ERR_UNSUPPORTED
    );

    const auto package = makePackage(AppKind::Good, kV2);
    ASSERT_TRUE(client.begin(package.headerBytes(), 0).ok());
    EXPECT_EQ(
        client.begin(package.headerBytes(), 0).status, VMXDECK_BL_ERR_BAD_STATE
    ) << "busy erasing";
    transport.sleep(std::chrono::milliseconds(500));
    EXPECT_EQ(
        client.write(package.header().bodySize, data).status,
        VMXDECK_BL_ERR_OUT_OF_RANGE
    );
    EXPECT_EQ(client.write(2, data).status, VMXDECK_BL_ERR_OUT_OF_RANGE);
    EXPECT_EQ(client.finish().status, VMXDECK_BL_ERR_HASH_MISMATCH)
        << "nothing written yet";
    EXPECT_EQ(client.status().value.lastError, VMXDECK_BL_ERR_HASH_MISMATCH)
        << "the screen says why";

    for (uint32_t offset  = 0; offset < package.header().bodySize;
         offset          += 1024)
    {
        ASSERT_TRUE(
            client.write(offset, package.body().subspan(offset, 1024)).ok()
        );
    }
    EXPECT_TRUE(client.finish().ok());
    EXPECT_TRUE(client.finish().ok()) << "FINISH is idempotent";

    const auto info = client.getInfo();
    ASSERT_TRUE(info.ok());
    EXPECT_EQ(info.value.prefix.appVersion, kV2);
    EXPECT_EQ(info.value.prefix.boardId, VMXDECK_BL_BOARD_ID);
    ASSERT_EQ(info.value.slotHeader.size(), 256U);
    EXPECT_TRUE(
        std::equal(
            info.value.slotHeader.begin(), info.value.slotHeader.end(),
            package.headerBytes().begin()
        )
    );
    ASSERT_EQ(info.value.keyIds.size(), 1U);

    EXPECT_EQ(client.reboot(VMXDECK_BL_REBOOT_STAY), VMXDECK_BL_OK);
    device.run(10);
    EXPECT_EQ(device.mode(), SimDevice::Mode::Bootloader);
    EXPECT_EQ(device.lastBoot().reason, VMXDECK_BL_REASON_REQUESTED);
}

TEST(
    UpdateFlow,
    H15_FailedNewAppCanBeReplaced
)
{
    SimDevice device(deviceOptions());
    startWithV1(device);
    ASSERT_TRUE(runUpdate(device, makePackage(AppKind::Hang, kV2)).ok());
    device.run(10000);
    ASSERT_EQ(device.lastBoot().reason, VMXDECK_BL_REASON_FAILED_TRIALS);
    const auto result = runUpdate(device, makePackage(AppKind::Good, kV2 + 1));
    ASSERT_TRUE(result.ok()) << result.message;
    expectRunning(device, kV2 + 1);
}
