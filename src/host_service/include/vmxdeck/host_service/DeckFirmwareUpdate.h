/**
 * @file DeckFirmwareUpdate.h
 * @ingroup vmxdeck_host_service
 * @brief Updates one deck's firmware: from its app, through its bootloader,
 *        and back.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <embr/boot/update/BootloaderClient.h>
#include <embr/boot/update/ByteTransport.h>
#include <embr/boot/update/Package.h>
#include <embr/boot/update/Updater.h>
#include <vmxdeck/server_transport/SerialDiscovery.h>
#include <vmxdeck/server_transport/SerialTouch.h>

/* ==== Standard Library Includes =========================================== */
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vmxdeck::host_service
{

/** @brief Where a `DeckFirmwareUpdate` is. */
enum class DeckUpdateStage : uint8_t
{
    Touching,             /**< Asking the deck's app to restart into update
                               mode (the 1200-baud touch). */
    WaitingForBootloader, /**< Waiting for the bootloader's port. */
    Updating,             /**< `embr::boot::Updater` runs (see
                               `DeckUpdateProgress::update`). */
    WaitingForApp,        /**< The new firmware is starting. */
    Done,                 /**< Finished (see the result). */
};

/** @brief A progress report from `DeckFirmwareUpdate::run()`. */
struct DeckUpdateProgress
{
    DeckUpdateStage stage = DeckUpdateStage::Touching; /**< Where it is. */
    /** @brief The updater's own stage and byte counts, while `Updating`. */
    embr::boot::UpdateProgress update;
};

/** @brief How a `DeckFirmwareUpdate` ended. */
struct DeckUpdateResult
{
    bool        bOk = false; /**< The deck runs the new firmware. */
    std::string message;     /**< What happened, for people. */
    /** @brief The updater's result, if it ran. */
    std::optional<embr::boot::UpdateResult> update;
    /** @brief The deck's app port afterwards, if it came back on one. */
    std::string appPort;
};

/** @brief What a `DeckFirmwareUpdate` works on, and how. */
struct DeckFirmwareUpdateConfig
{
    /**
     * @brief The deck's port: its app's serial port, a port already in update
     *        mode, or `tcp:HOST:PORT` (a bootloader behind a socket, as in
     *        emulation: no touch, no waiting).
     */
    std::string port;
    /** @brief Port lister; empty means the OS's. Tests replace it. */
    std::function<std::vector<vmxdeck::server_transport::SerialPortInfo>()>
        enumerator;
    /** @brief The touch; empty means `touchSerialPort()`. */
    std::function<
        vmxdeck::server_transport::SerialTouchResult(const std::string &)>
        touch;
    /** @brief Opens the bootloader's port; empty means
     *         `embr::boot::StreamTransport::open()`. */
    std::function<
        std::unique_ptr<embr::boot::ByteTransport>(const std::string &)>
        openTransport;
    /** @brief How long the bootloader's port may take to appear (Windows
     *         sets a new device up the first time). */
    std::chrono::milliseconds bootloaderTimeout{std::chrono::seconds(60)};
    /** @brief How long the new firmware may take to come back. */
    std::chrono::milliseconds appTimeout{std::chrono::seconds(60)};
    /** @brief How often ports are listed while waiting. */
    std::chrono::milliseconds pollInterval{std::chrono::milliseconds(100)};
    /** @brief Passed to `embr::boot::BootloaderClient` (an emulated deck
     *         needs longer response timeouts). */
    embr::boot::ClientOptions client;
    /** @brief Passed to `embr::boot::Updater`. */
    embr::boot::UpdaterOptions updater;
};

/**
 * @brief Updates one deck: touches its app's port, finds its bootloader by
 *        the same chip ID (`VXD-<UID>` becomes `VXB-<UID>`), runs
 *        `embr::boot::Updater`, then waits for the app to come back.
 *
 * The caller must have closed the deck's port first (`ClientHost` pauses its
 * serial source). A port another process holds is refused, not touched.
 */
class DeckFirmwareUpdate
{
  public:
    /** @brief Progress callback, on the thread that called `run()`. */
    using ProgressCallback = std::function<void(const DeckUpdateProgress &)>;

    /** @brief A job for @p config. */
    explicit DeckFirmwareUpdate(DeckFirmwareUpdateConfig config);

    /** @brief Runs the update to the end; blocks for up to a few minutes. */
    DeckUpdateResult
    run(const embr::boot::Package &package,
        const ProgressCallback    &onProgress = {});

    /** @brief Whether @p info is a deck's bootloader (its USB serial). */
    static bool
    isBootloaderPort(const vmxdeck::server_transport::SerialPortInfo &info);

    /** @brief The chip ID in a deck's or its bootloader's USB serial, or
     *         empty if @p serialNumber is neither. */
    static std::string deckUid(const std::string &serialNumber);

  private:
    std::vector<vmxdeck::server_transport::SerialPortInfo> listPorts() const;
    std::unique_ptr<embr::boot::ByteTransport>
    openBootloader(const std::string &port, std::string &error) const;
    std::optional<std::string> waitForPort(
        const std::string        &serialNumber,
        std::chrono::milliseconds timeout
    ) const;

    DeckFirmwareUpdateConfig m_config;
};

} // namespace vmxdeck::host_service
