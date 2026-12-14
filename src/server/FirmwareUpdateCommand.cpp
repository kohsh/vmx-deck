/**
 * @file FirmwareUpdateCommand.cpp
 * @ingroup vmxdeck_server
 * @brief `server --update-firmware`, over `DeckFirmwareUpdate`.
 */

/* ==== Application Includes ================================================ */
#include "FirmwareUpdateCommand.h"

/* ==== Library Includes ==================================================== */
#include <embr/boot/update/Package.h>
#include <fmt/core.h>
#include <vmxdeck/host_service/DeckFirmwareUpdate.h>
#include <vmxdeck/server_transport/SerialDiscovery.h>

/* ==== Standard Library Includes =========================================== */
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <optional>

namespace vmxdeck::server
{

/* ==== Forward Declarations ================================================ */

namespace
{

std::optional<std::string> findDeckPort();
const char                *stageText(const host_service::DeckUpdateProgress &p);

} // namespace

/* ==== Public Function Implementations ===================================== */

int
runFirmwareUpdate
(
    const std::string &packagePath,
    const std::string &port,
    uint32_t           responseTimeoutMs
)
{
    using vmxdeck::host_service::DeckFirmwareUpdate;
    using vmxdeck::host_service::DeckFirmwareUpdateConfig;
    using vmxdeck::host_service::DeckUpdateProgress;

    std::optional<embr::boot::Package> package;
    try
    {
        package = embr::boot::Package::load(packagePath);
    }
    catch (const std::exception &e)
    {
        fmt::print(stderr, "Cannot read {}: {}\n", packagePath, e.what());
        return EXIT_FAILURE;
    }

    DeckFirmwareUpdateConfig cfg;
    cfg.port                   = port;
    cfg.client.responseTimeout = std::chrono::milliseconds(responseTimeoutMs);
    if (cfg.port.empty())
    {
        const auto found = findDeckPort();
        if (!found)
        {
            fmt::print(
                stderr, "No VMX Deck found; plug one in or name its port with "
                        "--serial\n"
            );
            return EXIT_FAILURE;
        }
        cfg.port = *found;
    }
    fmt::print(
        "Installing firmware {} on the deck at {}\n", package->versionString(),
        cfg.port
    );
    (void)std::fflush(stdout);

    const char        *pLastStage  = nullptr;
    uint32_t           lastPercent = 0U;
    DeckFirmwareUpdate job(cfg);
    const auto         result = job.run(
        *package,
        [&pLastStage, &lastPercent](const DeckUpdateProgress &progress)
        {
            const char *pStage = stageText(progress);
            if (pStage != pLastStage)
            {
                fmt::print("  {}\n", pStage);
                pLastStage  = pStage;
                lastPercent = 0U;
            }
            if ((progress.update.stage == embr::boot::UpdateStage::Writing) &&
                (progress.update.total > 0U))
            {
                const uint32_t percent =
                    (100U * progress.update.done) / progress.update.total;
                if (percent >= lastPercent + 10U)
                {
                    fmt::print("    {}%\n", percent);
                    lastPercent = percent;
                }
            }
            (void)std::fflush(stdout);
        }
    );
    if (!result.bOk)
    {
        fmt::print(stderr, "{}\n", result.message);
        return EXIT_FAILURE;
    }
    fmt::print(
        "{}{}\n", result.message,
        result.appPort.empty() ? "" : " (running on " + result.appPort + ")"
    );
    return EXIT_SUCCESS;
}

/* ==== Private Function Implementations ==================================== */

namespace
{

std::optional<std::string>
findDeckPort()
{
    using vmxdeck::host_service::DeckFirmwareUpdate;
    const auto ports = vmxdeck::server_transport::enumerateSerialPorts();
    // A deck's app first; else one already in update mode.
    for (const bool bBootloader : {false, true})
    {
        for (const auto &info : ports)
        {
            if (!DeckFirmwareUpdate::deckUid(info.serialNumber).empty() &&
                (DeckFirmwareUpdate::isBootloaderPort(info) == bBootloader))
            {
                return info.port;
            }
        }
    }
    return std::nullopt;
}

const char *
stageText
(
    const host_service::DeckUpdateProgress &progress
)
{
    using host_service::DeckUpdateStage;
    switch (progress.stage)
    {
        case DeckUpdateStage::Touching: return "Restarting into update mode";
        case DeckUpdateStage::WaitingForBootloader:
            return "Waiting for the bootloader";
        case DeckUpdateStage::WaitingForApp:
            return "Waiting for the new firmware to start";
        case DeckUpdateStage::Done: return "Done";
        case DeckUpdateStage::Updating:
        default: break;
    }
    switch (progress.update.stage)
    {
        case embr::boot::UpdateStage::WaitingForConsent:
            return "Press the deck's button to allow the update";
        case embr::boot::UpdateStage::Erasing: return "Erasing";
        case embr::boot::UpdateStage::Writing: return "Writing";
        case embr::boot::UpdateStage::Verifying: return "Verifying";
        case embr::boot::UpdateStage::Rebooting:
        case embr::boot::UpdateStage::Done: return "Restarting the deck";
        case embr::boot::UpdateStage::Checking:
        default: return "Checking the package";
    }
}

} // namespace

} // namespace vmxdeck::server
