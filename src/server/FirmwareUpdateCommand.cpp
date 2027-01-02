/**
 * @file FirmwareUpdateCommand.cpp
 * @ingroup vmxdeck_server
 * @brief `server --update-firmware`, over `DeckFirmwareUpdate`.
 */

/* ==== Application Includes ================================================ */
#include "FirmwareUpdateCommand.h"

/* ==== Library Includes ==================================================== */
#include <embr/boot/update/Package.h>
#include <embr/link/serial/SerialDiscovery.h>
#include <fmt/format.h>
#include <vmxdeck/host_service/DeckFirmwareUpdate.h>

/* ==== Standard Library Includes =========================================== */
#include <chrono>
#include <cstdlib>
#include <exception>
#include <functional>
#include <iostream>
#include <optional>
#include <ostream>
#include <vector>

namespace vmxdeck::server
{

/* ==== Forward Declarations ================================================ */

namespace
{

std::optional<std::string> findDeckPort(
    const std::function<std::vector<embr::link::SerialPortInfo>()> &enumerator
);
const char *stageText(const host_service::DeckUpdateProgress &progress);

} // namespace

/* ==== Public Function Implementations ===================================== */

int
runFirmwareUpdate
(
    const std::string                &packagePath,
    const std::string                &port,
    uint32_t                          responseTimeoutMs,
    const FirmwareUpdateCommandHooks &hooks
)
{
    using vmxdeck::host_service::DeckFirmwareUpdate;
    using vmxdeck::host_service::DeckFirmwareUpdateConfig;
    using vmxdeck::host_service::DeckUpdateProgress;

    std::ostream &out = (hooks.pOut != nullptr) ? *hooks.pOut : std::cout;
    std::ostream &err = (hooks.pErr != nullptr) ? *hooks.pErr : std::cerr;

    std::optional<embr::boot::Package> package;
    try
    {
        package = embr::boot::Package::load(packagePath);
    }
    catch (const std::exception &e)
    {
        err << fmt::format("Cannot read {}: {}\n", packagePath, e.what());
        return EXIT_FAILURE;
    }

    DeckFirmwareUpdateConfig cfg = hooks.updater;
    cfg.port                     = port;
    cfg.client.responseTimeout   = std::chrono::milliseconds(responseTimeoutMs);
    if (cfg.port.empty())
    {
        const auto found = findDeckPort(cfg.enumerator);
        if (!found)
        {
            err << "No VMX Deck found; plug one in or name its port with "
                   "--serial\n";
            return EXIT_FAILURE;
        }
        cfg.port = *found;
    }
    out << fmt::format(
        "Installing firmware {} on the deck at {}\n", package->versionString(),
        cfg.port
    );
    out.flush();

    const char        *pLastStage  = nullptr;
    uint32_t           lastPercent = 0U;
    DeckFirmwareUpdate job(cfg);
    const auto         result = job.run(
        *package,
        [&out, &pLastStage, &lastPercent](const DeckUpdateProgress &progress)
        {
            const char *pStage = stageText(progress);
            if (pStage != pLastStage)
            {
                out << fmt::format("  {}\n", pStage);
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
                    out << fmt::format("    {}%\n", percent);
                    lastPercent = percent;
                }
            }
            out.flush();
        }
    );
    if (!result.bOk)
    {
        err << fmt::format("{}\n", result.message);
        return EXIT_FAILURE;
    }
    out << fmt::format(
        "{}{}\n", result.message,
        result.appPort.empty() ? "" : " (running on " + result.appPort + ")"
    );
    return EXIT_SUCCESS;
}

/* ==== Private Function Implementations ==================================== */

namespace
{

std::optional<std::string>
findDeckPort
(
    const std::function<std::vector<embr::link::SerialPortInfo>()> &enumerator
)
{
    const auto ports =
        enumerator ? enumerator() : embr::link::enumerateSerialPorts();
    return vmxdeck::host_service::DeckFirmwareUpdate::findDeckPort(ports);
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
