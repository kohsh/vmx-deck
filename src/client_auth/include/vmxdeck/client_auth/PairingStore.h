/**
 * @file PairingStore.h
 * @brief The host's paired clients and its pairing code.
 *
 * @defgroup vmxdeck_client_auth Client Auth (C++20)
 * @brief `vmxdeck::client_auth::PairingStore`: pairing codes, the paired
 *        clients and their tokens (kept as SHA-256 hashes), so network
 *        clients must pair before they control the mixer.
 * @{
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_auth/PairingTypes.h>

/* ==== Standard Library Includes =========================================== */
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace vmxdeck::client_auth
{

/**
 * @brief Pairs clients, and recognizes them afterwards by their tokens.
 *
 * - `beginPairing()` makes a random six-digit code, valid for
 *   `kCodeLifetime`, which the host app shows (as digits and a QR code).
 *   Only one code is active; a new one replaces it.
 * - A client sends the code (`pair()`) and gets a random 256-bit token,
 *   which it keeps. The store keeps only the token's SHA-256 hash.
 * - On later connections the client presents the token (`authenticate()`).
 * - `kMaxCodeAttempts` wrong codes cancel the active code, so a code can't
 *   be guessed (at most 5 tries in a million).
 *
 * With a file, the paired devices persist across restarts (a small text
 * file, readable only by the user on macOS and Linux). Without one they
 * live in memory. Thread-safe.
 */
class PairingStore
{
  public:
    /** @brief How long a pairing code is valid. */
    static constexpr std::chrono::minutes kCodeLifetime{5};
    /** @brief Wrong codes allowed before the active code is cancelled. */
    static constexpr uint32_t kMaxCodeAttempts = 5U;
    /** @brief Paired devices kept; pairing another drops the least recently
     *         seen. */
    static constexpr size_t kMaxDevices = 64U;

    /** @brief Supplies the time; tests replace it. */
    using Clock = std::function<std::chrono::system_clock::time_point()>;

    /**
     * @brief Creates a store, loading @p file if it exists.
     * @param file  Where paired devices are kept; empty keeps them in memory
     *              only.
     * @param clock The time source; empty uses the system clock.
     */
    explicit PairingStore(std::filesystem::path file = {}, Clock clock = {});
    ~PairingStore();

    PairingStore(const PairingStore &)            = delete;
    PairingStore &operator=(const PairingStore &) = delete;
    PairingStore(PairingStore &&)                 = delete;
    PairingStore &operator=(PairingStore &&)      = delete;

    /**
     * @brief Switches to @p file (empty: memory only), loading the devices
     *        it holds in place of the current ones.
     */
    void setFile(std::filesystem::path file);

    /** @brief Makes a new pairing code, replacing any active one. Empty if
     *         the OS random generator failed. */
    std::optional<PairingCode> beginPairing();

    /** @brief Cancels the active pairing code, if any. */
    void cancelPairing();

    /** @brief The active, unexpired pairing code. */
    [[nodiscard]] std::optional<PairingCode> activeCode() const;

    /**
     * @brief Pairs a client that sent @p code, naming it @p name.
     * @return The new device and its token, or empty if the code is wrong,
     *         expired, or none is active. A success uses up the code.
     */
    std::optional<Pairing> pair(uint32_t code, std::string_view name);

    /**
     * @brief Pairs a client the user approved on this computer, without a
     *        code, naming it @p name.
     * @return The new device and its token; empty only if the random
     *         generator failed.
     */
    std::optional<Pairing> approve(std::string_view name);

    /**
     * @brief The device @p token belongs to, updating its last-seen time.
     * @return Empty for an unknown (or revoked) token.
     */
    std::optional<PairedDevice> authenticate(std::span<const uint8_t> token);

    /** @brief The paired devices, most recently paired first. */
    [[nodiscard]] std::vector<PairedDevice> devices() const;

    /** @brief Forgets the device @p id; its token stops working.
     *  @return False if there is no such device. */
    bool revoke(const std::string &id);

    /** @brief Forgets every device. */
    void revokeAll();

    /**
     * @brief Sets (or clears) the callback for changes to the devices or
     *        the active code. Called with no lock held, on the thread that
     *        made the change.
     */
    void setChangeCallback(std::function<void()> callback);

    /** @brief Why the file could not be read or written, if it could not. */
    [[nodiscard]] std::string lastError() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> m_pImpl;
};

} // namespace vmxdeck::client_auth

/** @} */
