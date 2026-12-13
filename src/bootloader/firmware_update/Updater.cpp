/**
 * @file Updater.cpp
 * @ingroup vmxdeck_firmware_update
 * @brief The update procedure: check, BEGIN, WRITE, FINISH, REBOOT.
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/firmware_update/Updater.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <cstring>
#include <iterator>
#include <optional>

namespace vmxdeck::firmware_update
{

/* ==== Forward Declarations ================================================ */

namespace
{

/** @brief Bytes before the body in the slot: header and state words. */
constexpr uint32_t kSlotReserved = 0x200;

UpdateResult
fail
(
    UpdateError       error,
    vmxDeckBlStatus_t status,
    std::string       message
)
{
    UpdateResult result;
    result.error        = error;
    result.deviceStatus = status;
    result.message      = std::move(message);
    return result;
}

UpdateError
errorForStatus
(
    vmxDeckBlStatus_t status,
    UpdateError       fallback
)
{
    switch (status)
    {
        case VMXDECK_BL_ERR_WRONG_BOARD: return UpdateError::WrongBoard;
        case VMXDECK_BL_ERR_TOO_LARGE: return UpdateError::TooLarge;
        case VMXDECK_BL_ERR_NEEDS_NEWER_BOOTLOADER:
            return UpdateError::NeedsNewerBootloader;
        case VMXDECK_BL_ERR_BAD_SIGNATURE: return UpdateError::BadSignature;
        case VMXDECK_BL_ERR_CONSENT_DENIED: return UpdateError::ConsentDenied;
        case VMXDECK_BL_ERR_UNSAFE_POWER: return UpdateError::UnsafePower;
        default: return fallback;
    }
}

} // namespace

/* ==== Public Function Implementations ===================================== */

Updater::Updater
(
    BootloaderClient &client,
    UpdaterOptions    options
)
: m_client(client), m_options(options)
{
}

namespace
{

using Report = std::function<void(UpdateStage, uint32_t, uint32_t)>;

/** @brief Checks the package against what the bootloader reported. */
std::optional<UpdateResult>
checkCompatible
(
    const BootloaderInfo &info,
    const Package        &package
)
{
    const vmxDeckBlInfo_t   &prefix = info.prefix;
    const vmxDeckFwHeader_t &header = package.header();
    if (header.boardId != prefix.boardId)
    {
        return fail(
            UpdateError::WrongBoard, VMXDECK_BL_OK,
            "the package is for another board"
        );
    }
    if (header.loadAddress != prefix.slotAddress + kSlotReserved)
    {
        return fail(
            UpdateError::WrongLoadAddress, VMXDECK_BL_OK,
            "the package is linked for another address"
        );
    }
    if (header.bodySize > prefix.slotSize - kSlotReserved)
    {
        return fail(
            UpdateError::TooLarge, VMXDECK_BL_OK,
            "the package doesn't fit the slot"
        );
    }
    if (header.minProtocolMinor > prefix.protocolMinor)
    {
        return fail(
            UpdateError::NeedsNewerBootloader, VMXDECK_BL_OK,
            "the package needs a newer bootloader"
        );
    }
    return std::nullopt;
}

/**
 * @brief Polls `STATUS` through consent and the erase until the device
 *        receives. Sets @p bConsentSeen if it asked for consent.
 */
std::optional<UpdateResult>
waitUntilReceiving
(
    BootloaderClient     &client,
    const UpdaterOptions &options,
    const Report         &report,
    bool                 &bConsentSeen
)
{
    const auto consentPolls = options.consentTimeout / options.pollInterval;
    const auto erasePolls   = options.eraseTimeout / options.pollInterval;
    long       polls        = 0;
    while (true)
    {
        const auto status = client.status();
        if (!status.ok())
        {
            return fail(UpdateError::Protocol, status.status, "STATUS refused");
        }
        const BootloaderStatus &s = status.value;
        if (s.state == VMXDECK_BL_STATE_RECEIVING ||
            s.state == VMXDECK_BL_STATE_FINISHED)
        {
            return std::nullopt;
        }
        if (s.state == VMXDECK_BL_STATE_IDLE)
        {
            const UpdateError fallback = (s.lastError == VMXDECK_BL_ERR_FLASH)
                                             ? UpdateError::EraseFailed
                                             : UpdateError::Protocol;
            return fail(
                errorForStatus(s.lastError, fallback), s.lastError,
                "the upload stopped before writing"
            );
        }
        ++polls;
        if (s.state == VMXDECK_BL_STATE_CONSENT)
        {
            bConsentSeen = true;
            report(UpdateStage::WaitingForConsent, 0, 0);
            if (polls > consentPolls)
            {
                (void)client.abort();
                return fail(
                    UpdateError::ConsentDenied, VMXDECK_BL_ERR_CONSENT_DENIED,
                    "no consent"
                );
            }
        }
        else
        {
            report(UpdateStage::Erasing, s.done, s.total);
            if (polls > consentPolls + erasePolls)
            {
                return fail(
                    UpdateError::EraseFailed, VMXDECK_BL_OK,
                    "the erase took too long"
                );
            }
        }
        client.transport().sleep(options.pollInterval);
    }
}

/**
 * @brief Sends the whole body. Writes are idempotent, so a resumed upload
 *        simply sends everything again: bits already programmed stay.
 * @return The failed reply's status, or OK.
 */
vmxDeckBlStatus_t
writeBody
(
    BootloaderClient &client,
    const Package    &package,
    const Report     &report
)
{
    const std::span<const uint8_t> body  = package.body();
    const auto                     total = static_cast<uint32_t>(body.size());
    for (uint32_t offset = 0; offset < total;)
    {
        const uint32_t n =
            std::min<uint32_t>(VMXDECK_BL_MAX_WRITE_DATA, total - offset);
        const auto written = client.write(offset, body.subspan(offset, n));
        if (!written.ok() || written.value != n)
        {
            return written.ok() ? VMXDECK_BL_ERR_FLASH : written.status;
        }
        offset += n;
        report(UpdateStage::Writing, offset, total);
    }
    return VMXDECK_BL_OK;
}

/** @brief One attempt; @p bRestart is set when a resumed upload must start afresh. */
UpdateResult
runOnce
(
    BootloaderClient     &client,
    const UpdaterOptions &options,
    const Package        &package,
    const Report         &report,
    bool                 &bRestart
)
{
    report(UpdateStage::Checking, 0, 0);
    const auto info = client.getInfo();
    if (!info.ok() ||
        info.value.prefix.protocolMajor != VMXDECK_BL_PROTOCOL_MAJOR)
    {
        return fail(
            UpdateError::NotABootloader, info.status,
            "not a protocol 1 bootloader"
        );
    }
    if (auto refused = options.bSkipHostChecks
                           ? std::nullopt
                           : checkCompatible(info.value, package))
    {
        return *refused;
    }

    // A device left mid-erase or waiting for consent by an earlier run.
    (void)client.abort();

    const uint8_t flags =
        options.bForceErase ? VMXDECK_BL_BEGIN_ERASE_ANYWAY : 0;
    const auto begun = client.begin(package.headerBytes(), flags);
    if (!begun.ok())
    {
        return fail(
            errorForStatus(begun.status, UpdateError::Protocol), begun.status,
            "BEGIN refused"
        );
    }
    UpdateResult result;
    result.bResumed   = begun.value;
    bool bConsentSeen = false;
    if (auto stopped =
            waitUntilReceiving(client, options, report, bConsentSeen))
    {
        return *stopped;
    }

    const vmxDeckBlStatus_t written = writeBody(client, package, report);
    // A resumed slot that holds something else after all: start afresh.
    const bool bMayRestart = result.bResumed && !options.bForceErase;
    if (written != VMXDECK_BL_OK)
    {
        bRestart = bMayRestart && written == VMXDECK_BL_ERR_NOT_ERASED;
        return fail(
            errorForStatus(written, UpdateError::WriteFailed), written,
            "WRITE failed"
        );
    }

    const auto total = static_cast<uint32_t>(package.body().size());
    report(UpdateStage::Verifying, total, total);
    const auto finished = client.finish();
    if (!finished.ok())
    {
        bRestart =
            bMayRestart && finished.status == VMXDECK_BL_ERR_HASH_MISMATCH;
        return fail(
            errorForStatus(finished.status, UpdateError::VerifyFailed),
            finished.status, "FINISH failed"
        );
    }
    result.bConsented =
        bConsentSeen || finished.value == VMXDECK_BL_POLICY_CONSENTED;

    if (options.bReboot)
    {
        report(UpdateStage::Rebooting, total, total);
        (void)client.reboot(VMXDECK_BL_REBOOT_APP);
    }
    report(UpdateStage::Done, total, total);
    result.message = "updated to " + package.versionString();
    return result;
}

} // namespace

UpdateResult
Updater::run
(
    const Package          &package,
    const ProgressCallback &onProgress
)
{
    const Report report = [&](UpdateStage stage, uint32_t done, uint32_t total)
    {
        if (onProgress)
        {
            onProgress(
                UpdateProgress{.stage = stage, .done = done, .total = total}
            );
        }
    };

    UpdaterOptions options = m_options;
    try
    {
        bool         bRestart = false;
        UpdateResult result =
            runOnce(m_client, options, package, report, bRestart);
        if (bRestart)
        {
            options.bForceErase = true;
            bRestart            = false;
            result = runOnce(m_client, options, package, report, bRestart);
        }
        return result;
    }
    catch (const std::exception &e)
    {
        return fail(UpdateError::Transport, VMXDECK_BL_OK, e.what());
    }
}

const char *
Updater::errorName
(
    UpdateError error
)
{
    switch (error)
    {
        case UpdateError::None: return "none";
        case UpdateError::Transport: return "transport";
        case UpdateError::NotABootloader: return "not-a-bootloader";
        case UpdateError::WrongBoard: return "wrong-board";
        case UpdateError::TooLarge: return "too-large";
        case UpdateError::WrongLoadAddress: return "wrong-load-address";
        case UpdateError::NeedsNewerBootloader: return "needs-newer-bootloader";
        case UpdateError::BadSignature: return "bad-signature";
        case UpdateError::ConsentDenied: return "consent-denied";
        case UpdateError::UnsafePower: return "unsafe-power";
        case UpdateError::EraseFailed: return "erase-failed";
        case UpdateError::WriteFailed: return "write-failed";
        case UpdateError::VerifyFailed: return "verify-failed";
        case UpdateError::Protocol: return "protocol";
    }
    return "unknown";
}

const char *
Updater::statusName
(
    vmxDeckBlStatus_t status
)
{
    switch (status)
    {
        case VMXDECK_BL_OK: return "OK";
        case VMXDECK_BL_ERR_BAD_FRAME: return "BAD_FRAME";
        case VMXDECK_BL_ERR_UNSUPPORTED: return "UNSUPPORTED";
        case VMXDECK_BL_ERR_BAD_STATE: return "BAD_STATE";
        case VMXDECK_BL_ERR_BAD_HEADER: return "BAD_HEADER";
        case VMXDECK_BL_ERR_WRONG_BOARD: return "WRONG_BOARD";
        case VMXDECK_BL_ERR_TOO_LARGE: return "TOO_LARGE";
        case VMXDECK_BL_ERR_NEEDS_NEWER_BOOTLOADER:
            return "NEEDS_NEWER_BOOTLOADER";
        case VMXDECK_BL_ERR_BAD_SIGNATURE: return "BAD_SIGNATURE";
        case VMXDECK_BL_ERR_CONSENT_DENIED: return "CONSENT_DENIED";
        case VMXDECK_BL_ERR_UNSAFE_POWER: return "UNSAFE_POWER";
        case VMXDECK_BL_ERR_OUT_OF_RANGE: return "OUT_OF_RANGE";
        case VMXDECK_BL_ERR_NOT_ERASED: return "NOT_ERASED";
        case VMXDECK_BL_ERR_FLASH: return "FLASH";
        case VMXDECK_BL_ERR_HASH_MISMATCH: return "HASH_MISMATCH";
        default: return "UNKNOWN";
    }
}

const char *
Updater::stateName
(
    uint8_t state
)
{
    static const char *const kNames[] = {
        "idle", "consent", "erasing", "receiving", "finished",
    };
    return state < std::size(kNames) ? kNames[state] : "?";
}

const char *
Updater::reasonName
(
    uint8_t reason
)
{
    static const char *const kNames[] = {
        "none",       "requested", "button",        "no-app",
        "unfinished", "corrupt",   "failed-trials", "crash-loop",
    };
    return reason < std::size(kNames) ? kNames[reason] : "?";
}

const char *
Updater::appStatusName
(
    uint8_t status
)
{
    static const char *const kNames[] = {
        "none",       "confirmed", "unconfirmed", "failed-trials",
        "crash-loop", "corrupt",   "unfinished",
    };
    return status < std::size(kNames) ? kNames[status] : "?";
}

} // namespace vmxdeck::firmware_update
