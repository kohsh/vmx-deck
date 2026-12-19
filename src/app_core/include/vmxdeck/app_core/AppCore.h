/**
 * @file AppCore.h
 * @brief The one object a native host app (macOS, Windows) binds to.
 *
 * @defgroup vmxdeck_app_core App Core (C++20)
 * @brief `vmxdeck::app_core::AppCore`: the shared mixer, the app UI's
 *        `vmxdeck::mixer_model::MixerModel` and the
 *        `vmxdeck::host_service::ClientHost`, behind one binding-friendly handle.
 * @{
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmxdeck/app_core/AppFirmware.h>
#include <vmxdeck/app_core/AppPairing.h>
#include <vmxdeck/app_core/AppSettings.h>
#include <vmxdeck/host_service/ClientHostStatus.h>
#include <vmxdeck/mixer_model/MixerModelTypes.h>

/* ==== Standard Library Includes =========================================== */
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace vmxdeck::app_core
{

/**
 * @brief Everything a host app needs, behind a copyable handle.
 *
 * Shaped for language bindings: Swift's C++ interop cannot call
 * `std::function` or catch C++ exceptions, and C++/CLI is simplest with
 * plain values. So:
 * - copies share one core (the handle holds a `shared_ptr`), and an empty
 *   handle (`isValid()` false) answers every call harmlessly;
 * - nothing throws: failures come back as `false`, a status, or
 *   `lastError()`;
 * - the wake callback is a C function pointer with a context pointer.
 *
 * The wake fires (on a background thread) when mixer or client changes are
 * queued; the app then hops to its UI thread and calls `takeMixerEvents()` /
 * `takeClientEvents()`. Peaks are polled with `takePeaks()` at display rate.
 */
class AppCore
{
  public:
    /** @brief Called on a background thread when events are queued. */
    using WakeFn = void (*)(void *pContext);

    /** @brief An empty handle. */
    AppCore() = default;

    /**
     * @brief Creates a core on the system mixer, or on the synthetic mock
     *        mixer when @p bMockMixer is set. Returns an empty handle (and
     *        sets `lastCreateError()`) if the mixer cannot be created.
     * @param bMockMixer     Use the synthetic mock mixer.
     * @param appVolumesFile Where the system mixer remembers each app's volume,
     *                       to restore when the app plays again
     *                       (`vmx::VolumeMixerOptions::volumeMemoryFile`);
     *                       empty doesn't remember them. Only macOS needs it:
     *                       Windows remembers app volumes itself. A problem
     *                       with the file shows in `lastError()` on `start()`.
     */
    static AppCore
    create(bool bMockMixer, const std::string &appVolumesFile = {}) noexcept;

    /** @brief Why the last `create()` failed. */
    static std::string lastCreateError() noexcept;

    /** @brief True if this handle holds a core. */
    [[nodiscard]] bool isValid() const noexcept;

    // ---- Lifecycle ----

    /**
     * @brief Starts observing the mixer and the client sources in
     *        @p settings.
     * @return False if a source failed (see `lastError()`); the rest run.
     */
    bool start(const AppSettings &settings) noexcept;

    /** @brief Stops the sources and the mixer observer. */
    void stop() noexcept;

    /** @brief True between `start()` and `stop()`. */
    [[nodiscard]] bool isRunning() const noexcept;

    /**
     * @brief Applies new settings, restarting only the sources that changed.
     * @return False if a source failed (see `lastError()`).
     */
    bool applySettings(const AppSettings &settings) noexcept;

    /** @brief The settings last applied. */
    [[nodiscard]] AppSettings settings() const noexcept;

    /** @brief The last failure, for showing to the user. */
    [[nodiscard]] std::string lastError() const noexcept;

    /** @brief Sets (or, with null, clears) the wake callback. */
    void setWakeHandler(WakeFn pFn, void *pContext) noexcept;

    // ---- Mixer ----

    /** @brief The full mixer model. */
    [[nodiscard]] vmxdeck::mixer_model::Snapshot mixerSnapshot() const noexcept;
    /** @brief Mixer changes since the last call. */
    std::vector<vmxdeck::mixer_model::Event> takeMixerEvents() noexcept;
    /** @brief The latest peak per device and session since the last call. */
    std::vector<vmxdeck::mixer_model::Peak> takePeaks() noexcept;
    /** @brief Peak sampling for the UI; 0 stops it (e.g. panel closed). */
    void setPeakPeriodMs(uint32_t periodMs) noexcept;

    vmxdeck::mixer_model::CommandStatus
    setDeviceVolume(const std::string &deviceId, float volume) noexcept;
    vmxdeck::mixer_model::CommandStatus
    setDeviceMute(const std::string &deviceId, bool bMuted) noexcept;
    vmxdeck::mixer_model::CommandStatus setSessionVolume(
        const std::string &deviceId,
        const std::string &sessionId,
        float              volume
    ) noexcept;
    vmxdeck::mixer_model::CommandStatus setSessionMute(
        const std::string &deviceId,
        const std::string &sessionId,
        bool               bMuted
    ) noexcept;

    // ---- Clients ----

    /** @brief The client sources and connected clients. */
    [[nodiscard]] vmxdeck::host_service::ClientHostSnapshot
    clientSnapshot() const noexcept;
    /** @brief Client changes since the last call. */
    std::vector<vmxdeck::host_service::ClientHostEvent>
    takeClientEvents() noexcept;

    // ---- Pairing ----

    /**
     * @brief Makes a new pairing code (replacing any active one), with the
     *        web mixer's pairing link and QR code while it serves. Pairing
     *        changes come as `ClientHostEventKind::PairingChanged`.
     */
    PairingOffer beginPairing() noexcept;
    /** @brief Withdraws the active pairing code. */
    void cancelPairing() noexcept;
    /** @brief The paired network clients, most recently paired first. */
    [[nodiscard]] std::vector<PairedClient> pairedClients() const noexcept;
    /**
     * @brief Forgets paired client @p id and disconnects it.
     * @return False if there is no such client.
     */
    bool revokePairedClient(const std::string &id) noexcept;
    /**
     * @brief Approves client @p clientId (a `ClientStatus::id`), which asked
     *        to pair without a code: it is paired under the name it gave and
     *        let in.
     * @return False if there is no such client or it has not asked.
     */
    bool approveClient(uint64_t clientId) noexcept;
    /**
     * @brief The host key's fingerprint (hex), which pairing links carry and
     *        network clients pin; empty before the first `start()`.
     */
    [[nodiscard]] std::string hostKeyFingerprint() const noexcept;

    // ---- Deck firmware ----

    /**
     * @brief Loads every valid firmware package (`*.embr`) in @p dirPath,
     *        indexed by `boardId` (clearing any previously loaded packages).
     * @return True if at least one valid package was loaded; false if
     *         @p dirPath does not exist or contains no valid `.embr` files.
     */
    bool setFirmwareDirectory(const std::string &dirPath) noexcept;
    /**
     * @brief Adds or replaces the firmware package (`.embr`) for its board
     *        (`header().boardId`) in the bundled package map.
     * @return False if @p path can't be read as a package (clearing all
     *         bundled packages).
     */
    bool setFirmwarePackage(const std::string &path) noexcept;
    /** @brief The sole bundled package's version (major << 24 | minor << 16 |
     *         patch); 0 when none or multiple boards are loaded. */
    [[nodiscard]] uint32_t firmwarePackageVersion() const noexcept;
    /**
     * @brief Whether @p client is a deck whose board has a bundled package
     *        newer than its running firmware: on serial, under its bootloader,
     *        and running older firmware than the matching package, with no
     *        update running.
     */
    [[nodiscard]] bool canUpdateFirmware(
        const vmxdeck::host_service::ClientStatus &client
    ) const noexcept;
    /**
     * @brief Installs the matching bundled package on deck @p clientId in the
     *        background (`vmxdeck::host_service::ClientHost::updateFirmware()`);
     *        watch `clientSnapshot().firmwareUpdate` and
     *        `ClientHostEventKind::FirmwareUpdateChanged`. Refuses cross-board
     *        or cross-ISA installs.
     * @return False with no matching package, or if the host refused (not
     *         running, an update already running, no such serial deck).
     */
    bool updateFirmware(uint64_t clientId) noexcept;
    /** @brief The first or sole bundled package's details (`bValid` false with
     *         none). */
    [[nodiscard]] FirmwarePackageInfo bundledFirmware() const noexcept;
    /**
     * @brief The bundled package's details for @p boardId (`bValid` false when
     *        none matches). When @p boardId is 0 (legacy pre-board-ID deck),
     *        returns the sole bundled package if exactly one is loaded.
     */
    [[nodiscard]] FirmwarePackageInfo
    bundledFirmwareForBoard(uint32_t boardId) const noexcept;
    /**
     * @brief Whether @p client is a deck that can take a package at all: on
     *        serial and under its bootloader, with no update running. Unlike
     *        `canUpdateFirmware()`, the version doesn't matter: it may be a
     *        reinstall or a downgrade.
     */
    [[nodiscard]] bool canInstallFirmware(
        const vmxdeck::host_service::ClientStatus &client
    ) const noexcept;
    /**
     * @brief Whether @p package is for @p client's board: the board IDs
     *        match, or the deck didn't report one (its bootloader still
     *        refuses another board's image).
     */
    [[nodiscard]] static bool firmwareFitsClient(
        const FirmwarePackageInfo                 &package,
        const vmxdeck::host_service::ClientStatus &client
    ) noexcept;
    /** @brief What installing @p packageVersion on @p client would be. */
    [[nodiscard]] static FirmwareInstallKind firmwareInstallKind(
        const vmxdeck::host_service::ClientStatus &client,
        uint32_t                                   packageVersion
    ) noexcept;
    /**
     * @brief Installs the package at @p path (a release the app downloaded)
     *        on deck @p clientId, like `updateFirmware()` with the bundled
     *        one.
     * @return False if @p path isn't a package, it isn't for the deck's board,
     *         or the host refused.
     */
    bool installFirmware(uint64_t clientId, const std::string &path) noexcept;
    /** @brief Reads the package at @p path (`bValid` false if it isn't one). */
    [[nodiscard]] static FirmwarePackageInfo
    inspectFirmwarePackage(const std::string &path) noexcept;
    /** @brief A readable name for a deck's board ID
     *         (`vmxdeck::host_service::boardName()`). */
    [[nodiscard]] static std::string boardName(uint32_t boardId) noexcept;
    /** @brief The tag @p boardId's firmware carries in release asset names
     *         (`vmxdeck::host_service::boardReleaseTag()`); empty if unknown. */
    [[nodiscard]] static std::string boardReleaseTag(uint32_t boardId) noexcept;
    /** @brief "major.minor.patch" for a packed version (0 is "unknown"). */
    static std::string formatFirmwareVersion(uint32_t version) noexcept;
    /**
     * @brief Parses a GitHub "list releases" JSON response for VMX Deck
     *        firmware packages (`embr::boot::ReleaseCatalog`), newest first.
     */
    [[nodiscard]] static FirmwareReleaseListResult
    parseGitHubFirmwareReleases(const std::string &releasesJson) noexcept;
    /**
     * @brief Returns the releases in @p releases targeting @p boardTag,
     *        excluding @p excludeVersionCode when non-zero, preserving order.
     */
    [[nodiscard]] static std::vector<FirmwareReleaseInfo>
    filterFirmwareReleasesForBoard(
        const std::vector<FirmwareReleaseInfo> &releases,
        const std::string                      &boardTag,
        uint32_t                                excludeVersionCode = 0U
    ) noexcept;
    /**
     * @brief Verifies downloaded package bytes against a release's
     *        `SHA256SUMS` (`embr::boot::ReleaseCatalog::verifyDownload()`).
     */
    [[nodiscard]] static FirmwareChecksumStatus verifyFirmwareDownload(
        const std::string &assetName,
        const std::string &sumsText,
        const uint8_t     *pPayload,
        size_t             payloadSize
    ) noexcept;

  private:
    struct Impl;
    explicit AppCore(std::shared_ptr<Impl> pImpl);

    std::shared_ptr<Impl> m_pImpl;
};

} // namespace vmxdeck::app_core

/** @} */
