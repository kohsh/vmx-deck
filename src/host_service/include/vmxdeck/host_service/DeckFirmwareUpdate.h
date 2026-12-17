/**
 * @file DeckFirmwareUpdate.h
 * @ingroup vmxdeck_host_service
 * @brief Updates one VMX Deck's firmware over `embr::boot::DeviceUpdater`,
 *        using the deck's USB serial prefixes (`VXD-` / `VXB-`).
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <embr/boot/update/DeviceUpdater.h>

/* ==== Standard Library Includes =========================================== */
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace vmxdeck::host_service
{

/** @brief Where a `DeckFirmwareUpdate` is. */
using DeckUpdateStage = embr::boot::DeviceUpdateStage;

/** @brief A progress report from `DeckFirmwareUpdate::run()`. */
using DeckUpdateProgress = embr::boot::DeviceUpdateProgress;

/** @brief How a `DeckFirmwareUpdate` ended. */
using DeckUpdateResult = embr::boot::DeviceUpdateResult;

/** @brief What a `DeckFirmwareUpdate` works on, and how. */
using DeckFirmwareUpdateConfig = embr::boot::DeviceUpdaterConfig;

/**
 * @brief Updates one VMX Deck: delegates to `embr::boot::DeviceUpdater` with
 *        the deck's USB serial identity (`VXD-<UID>` / `VXB-<UID>`).
 *
 * The caller must have closed the deck's port first (`ClientHost` pauses its
 * serial source). A port another process holds is refused, not touched.
 */
class DeckFirmwareUpdate
{
  public:
    /** @brief Progress callback, on the thread that called `run()`. */
    using ProgressCallback = embr::boot::DeviceUpdater::ProgressCallback;

    /** @brief The USB serial prefixes and labels for a VMX Deck. */
    static embr::boot::DeviceSerialIdentity identity();

    /** @brief A job for @p config (fills in `identity()` if not set). */
    explicit DeckFirmwareUpdate(DeckFirmwareUpdateConfig config);

    /** @brief Runs the update to the end; blocks for up to a few minutes. */
    DeckUpdateResult
    run(const embr::boot::Package &package,
        const ProgressCallback    &onProgress = {});

    /** @brief Whether @p info is a deck's bootloader (its USB serial). */
    static bool isBootloaderPort(const embr::link::SerialPortInfo &info);

    /** @brief The chip ID in a deck's or its bootloader's USB serial, or
     *         empty if @p serialNumber is neither. */
    static std::string deckUid(const std::string &serialNumber);

    /** @brief Picks a VMX Deck port from @p ports (app port first, else
     *         bootloader port). */
    static std::optional<std::string>
    findDeckPort(const std::vector<embr::link::SerialPortInfo> &ports);

  private:
    embr::boot::DeviceUpdater m_updater;
};

} // namespace vmxdeck::host_service
