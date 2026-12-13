/**
 * @file SimHelpers.h
 * @brief Packages and update runs for the simulator tests.
 */
#pragma once

/* ==== Application Includes ================================================ */
#include "SimDevice.h"

/* ==== Library Includes ==================================================== */
#include <vmxdeck/bootloader_board/bl_board.h>
#include <vmxdeck/firmware_update/PackageBuilder.h>
#include <vmxdeck/firmware_update/Updater.h>

/* ==== Standard Library Includes =========================================== */
#include <optional>

namespace vmxdeck::bltest
{

namespace fu = vmxdeck::firmware_update;

/** @brief Test key slot 0 (seed 0x11 ...) and an unknown key (seed 0x77 ...). */
inline fu::SigningKey
testKey(
    uint8_t seedByte = 0x11
)
{
    std::array<uint8_t, 32> seed{};
    for (size_t i = 0; i < seed.size(); ++i)
    {
        seed[i] = static_cast<uint8_t>(seedByte + i);
    }
    return fu::SigningKey::fromSeed(seed);
}

/** @brief A device holding testKey() in slot 0 (key id 0). */
inline SimDevice::Options
deviceOptions(
    uint32_t seed = 1
)
{
    SimDevice::Options options;
    options.seed = seed;
    options.keys.emplace_back(0, testKey().publicKey);
    return options;
}

/** @brief A model-app package for the Black Pill. */
inline fu::Package
makePackage(
    AppKind                              kind,
    uint32_t                             version,
    const std::optional<fu::SigningKey> &key      = testKey(),
    size_t                               bodySize = 2048,
    uint8_t                              salt     = 0,
    uint8_t                              keyId    = 0
)
{
    fu::PackageInfo info;
    info.boardId     = VMXDECK_BL_BOARD_ID;
    info.loadAddress = VMXDECK_BL_APP_LOAD_ADDRESS;
    info.version     = version;
    return fu::PackageBuilder::build(
        makeAppBody(bodySize, kind, salt), info, key, keyId
    );
}

/** @brief Puts the device in update mode, the way a host would. */
inline void
enterBootloader(
    SimDevice &device
)
{
    if (device.mode() == SimDevice::Mode::Bootloader)
    {
        return;
    }
    if (!device.requestBootloader())
    {
        device.resetWithButton();
    }
}

/** @brief Runs the Updater against @p device (already in update mode). */
inline fu::UpdateResult
runUpdate(
    SimDevice         &device,
    const fu::Package &package,
    fu::UpdaterOptions options = {}
)
{
    SimTransport         transport(device);
    fu::BootloaderClient client(transport);
    fu::Updater          updater(client, options);
    return updater.run(package);
}

} // namespace vmxdeck::bltest
