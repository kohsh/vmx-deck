/**
 * @file AppVolumeMemory.h
 * @brief Remembers each app's volume and restores it when the app plays again.
 *
 * @defgroup vmxdeck_volume_memory Volume Memory (C++20)
 * @brief Each app's last volume, kept across runs of the app and of VMX Deck,
 * and put back on the app's session when it appears.
 * @{
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmxdeck/mixer_host/MixerHost.h>

/* ==== Standard Library Includes =========================================== */
#include <chrono>
#include <filesystem>
#include <memory>
#include <string>

namespace vmxdeck::volume_memory
{

/**
 * @brief Remembers each app's session volume and restores it when the app's
 *        session appears again.
 *
 * It watches the shared mixer with its own
 * `vmxdeck::local_mixer::LocalMixerObserver` on a thread of its own:
 *
 * - When a session first appears with full control (or gains it later, as
 *   macOS sessions do once audio recording is allowed), the volume remembered
 *   for its app (`appVolumeKey()`) is set on it.
 * - After that, each volume change, from the deck, a web mixer, the app's own
 *   panel or the OS, is remembered for that app.
 * - The volumes are written to the file a moment after they change, and when
 *   it stops.
 *
 * Mute is not remembered: an app that starts silent is more surprising than
 * one that starts at its last volume.
 */
class AppVolumeMemory
{
  public:
    /** @brief How long after a change the file is written, by default. */
    static constexpr std::chrono::milliseconds kDefaultSaveDelay{1000};

    /**
     * @brief Makes a stopped memory for @p pHost's mixer.
     * @throws std::invalid_argument when @p pHost is null.
     */
    explicit AppVolumeMemory(
        std::shared_ptr<vmxdeck::mixer_host::MixerHost> pHost
    );

    /** @brief Stops (and so saves). */
    ~AppVolumeMemory();

    AppVolumeMemory(const AppVolumeMemory &)            = delete;
    AppVolumeMemory &operator=(const AppVolumeMemory &) = delete;
    AppVolumeMemory(AppVolumeMemory &&)                 = delete;
    AppVolumeMemory &operator=(AppVolumeMemory &&)      = delete;

    /**
     * @brief Loads @p file and starts remembering and restoring. A running
     *        memory is stopped (and saved) first.
     * @param file Where volumes are kept; empty keeps them for this run only.
     * @param saveDelay How long after a change the file is written.
     */
    void start(
        const std::filesystem::path &file,
        std::chrono::milliseconds    saveDelay = kDefaultSaveDelay
    );

    /** @brief Stops watching and writes any unsaved volumes. Idempotent. */
    void stop();

    /** @brief True between `start()` and `stop()`. */
    [[nodiscard]] bool isRunning() const;

    /** @brief The file in use (empty when stopped or kept in memory). */
    [[nodiscard]] std::filesystem::path file() const;

    /** @brief The last problem reading or writing the file, or empty. */
    [[nodiscard]] std::string lastError() const;

  private:
    struct Impl;

    std::shared_ptr<vmxdeck::mixer_host::MixerHost> m_pHost;
    std::unique_ptr<Impl>                           m_pImpl;
};

} // namespace vmxdeck::volume_memory

/** @} */
