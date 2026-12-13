/**
 * @file Updater.h
 * @ingroup vmxdeck_firmware_update
 * @brief The update procedure for a deck already in update mode: check,
 *        `BEGIN` (consent, erase), `WRITE` every chunk, `FINISH`, `REBOOT`.
 *
 * Running it again after any interruption resumes or restarts the upload, so
 * it converges (plan invariant I-6). Getting the deck into update mode and
 * finding its port are the caller's job.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmxdeck/firmware_update/BootloaderClient.h>
#include <vmxdeck/firmware_update/Package.h>

/* ==== Standard Library Includes =========================================== */
#include <chrono>
#include <cstdint>
#include <functional>
#include <string>

namespace vmxdeck::firmware_update
{

/** @brief Where the update is. */
enum class UpdateStage
{
    Checking,
    WaitingForConsent,
    Erasing,
    Writing,
    Verifying,
    Rebooting,
    Done,
};

/** @brief A progress event. */
struct UpdateProgress
{
    UpdateStage stage = UpdateStage::Checking;
    uint32_t    done  = 0;
    uint32_t    total = 0;
};

/** @brief Why an update failed. */
enum class UpdateError
{
    None,
    /** @brief The device stopped answering or went away. */
    Transport,
    /** @brief It isn't a protocol 1 bootloader. */
    NotABootloader,
    WrongBoard,
    TooLarge,
    WrongLoadAddress,
    NeedsNewerBootloader,
    /** @brief The bootloader refused the image's signature. */
    BadSignature,
    /** @brief Nobody pressed the knob for an unsigned image. */
    ConsentDenied,
    /** @brief The bootloader won't write: BOR is not set. */
    UnsafePower,
    /** @brief Erasing failed. */
    EraseFailed,
    /** @brief Writing failed. */
    WriteFailed,
    /** @brief The final check failed after a fresh upload. */
    VerifyFailed,
    /** @brief The device answered something unexpected. */
    Protocol,
};

/** @brief How an update ended. */
struct UpdateResult
{
    UpdateError error = UpdateError::None;
    /** @brief The device's status code behind the error, if any. */
    vmxDeckBlStatus_t deviceStatus = VMXDECK_BL_OK;
    /** @brief The upload resumed instead of starting afresh. */
    bool bResumed = false;
    /** @brief The image was unsigned (or by an unknown key) and the user consented. */
    bool bConsented = false;
    /** @brief A description for people. */
    std::string message;

    [[nodiscard]] bool ok() const
    {
        return error == UpdateError::None;
    }
};

/** @brief Options. */
struct UpdaterOptions
{
    /** @brief Erase even if the upload could resume. */
    bool bForceErase = false;
    /**
     * @brief Skip the computer's own checks (board, address, size, protocol)
     *        and let the device refuse: for testing the device's checks.
     */
    bool bSkipHostChecks = false;
    /** @brief Send `REBOOT` at the end (tests may want to stay). */
    bool bReboot = true;
    /** @brief How long to wait for the consent press. */
    std::chrono::milliseconds consentTimeout{70000};
    /** @brief How long the erase may take. */
    std::chrono::milliseconds eraseTimeout{30000};
    /** @brief Pause between `STATUS` polls. */
    std::chrono::milliseconds pollInterval{50};
};

/** @brief Runs updates against one bootloader. */
class Updater
{
  public:
    using ProgressCallback = std::function<void(const UpdateProgress &)>;

    explicit Updater(BootloaderClient &client, UpdaterOptions options = {});

    /** @brief Updates the device to @p package. Never throws for device or transport errors. */
    UpdateResult
    run(const Package &package, const ProgressCallback &onProgress = {});

    /** @brief A short name for @p error. */
    static const char *errorName(UpdateError error);

    /** @brief A short name for a device status. */
    static const char *statusName(vmxDeckBlStatus_t status);

    /** @brief A short name for a session state (#vmxDeckBlState_t). */
    static const char *stateName(uint8_t state);

    /** @brief A short name for why the device is in update mode (#vmxDeckBlEntryReason_t). */
    static const char *reasonName(uint8_t reason);

    /** @brief A short name for the installed app's status (#vmxDeckBlAppStatus_t). */
    static const char *appStatusName(uint8_t status);

  private:
    BootloaderClient &m_client;
    UpdaterOptions    m_options;
};

} // namespace vmxdeck::firmware_update
