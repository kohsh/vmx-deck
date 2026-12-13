/**
 * @file FirmwareBench.cpp
 * @brief Firmware update jobs for the front panel, on a worker thread.
 * @ingroup vmxdeck_client_front_panel_sim
 */

/* ==== Library Includes ==================================================== */
#include <embr/boot/update/BootloaderClient.h>
#include <embr/boot/update/Package.h>
#include <embr/boot/update/StreamTransport.h>
#include <embr/boot/update/Updater.h>
#include <vmxdeck/client_front_panel_sim/FaultyTransport.h>
#include <vmxdeck/client_front_panel_sim/FirmwareBench.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <exception>
#include <utility>

namespace vmxdeck::client_front_panel_sim
{

namespace fu = embr::boot;

/* ==== Internal Types ====================================================== */

namespace
{

/// Time for the USB host to open the port before a job talks.
constexpr std::chrono::milliseconds kPortOpenWait{500};

/// Time for an app to restart into the bootloader after the touch, before
/// the first look: the emulator runs slower than real time.
constexpr std::chrono::milliseconds kRestartWait{4000};

/// Further looks for the bootloader, each after kRestartWait / 2.
constexpr int kRestartRetries = 6;

const char *
stageLabel
(
    fu::UpdateStage stage
)
{
    switch (stage)
    {
        case fu::UpdateStage::Checking: return "CHECKING";
        case fu::UpdateStage::WaitingForConsent:
            return "PRESS THE VOL KNOB TO ACCEPT";
        case fu::UpdateStage::Erasing: return "ERASING";
        case fu::UpdateStage::Writing: return "WRITING";
        case fu::UpdateStage::Verifying: return "VERIFYING";
        case fu::UpdateStage::Rebooting: return "RESTARTING";
        case fu::UpdateStage::Done: return "DONE";
    }
    return "";
}

std::string
hex
(
    uint32_t value
)
{
    char buf[16];
    (void)std::snprintf(buf, sizeof buf, "0x%X", static_cast<unsigned>(value));
    return buf;
}

std::vector<std::string>
infoLines
(
    const fu::BootloaderInfo &info
)
{
    const auto &p = info.prefix;
    return {
        "BOOTLOADER " + fu::Package::formatVersion(p.bootloaderVersion) +
            "  PROTOCOL " + std::to_string(p.protocolMajor) + "." +
            std::to_string(p.protocolMinor),
        std::string("REASON ") + fu::Updater::reasonName(p.entryReason) +
            "  STATE " + fu::Updater::stateName(p.state),
        "APP " + fu::Package::formatVersion(p.appVersion) + "  " +
            fu::Updater::appStatusName(p.appStatus & 0x0FU) + "  TRIALS " +
            std::to_string(p.appStatus >> 4U),
        "CRASHES " + std::to_string(info.crashCount) + "  LAST FAULT " +
            hex(info.lastFault),
        "OPTION BYTES " + hex(p.optionBytes) + "  UPLOAD " +
            std::to_string(p.uploadStatus),
    };
}

} // namespace

/* ==== Public Function Implementations ===================================== */

const char *
updateFaultLabel
(
    UpdateFault fault
)
{
    switch (fault)
    {
        case UpdateFault::None: return "NONE";
        case UpdateFault::ResetDevice: return "RESET";
        case UpdateFault::PowerCut: return "POWER CUT";
        case UpdateFault::DropLink: return "DROP LINK";
        case UpdateFault::HostSleep: return "HOST SLEEPS";
        case UpdateFault::CorruptFrame: return "CORRUPT FRAME";
        case UpdateFault::CorruptData: return "CORRUPT DATA";
    }
    return "";
}

FirmwareBench::FirmwareBench
(
    std::string transportSpec,
    HostAction  hostAction
)
: m_spec(std::move(transportSpec)), m_hostAction(std::move(hostAction))
{
}

FirmwareBench::~FirmwareBench()
{
    if (m_worker.joinable())
    {
        m_worker.join();
    }
}

bool
FirmwareBench::readInfo()
{
    return start("INFO", [this] { runInfo(); });
}

bool
FirmwareBench::update
(
    const std::filesystem::path &path,
    FaultPlan                    plan
)
{
    // NOLINTNEXTLINE(bugprone-exception-escape): start()'s worker catches
    return start("UPDATE", [this, path, plan] { runUpdate(path, plan); });
}

bool
FirmwareBench::reboot
(
    bool bStay
)
{
    return start("REBOOT", [this, bStay] { runReboot(bStay); });
}

BenchState
FirmwareBench::state() const
{
    const std::scoped_lock lock(m_mutex);
    return m_state;
}

std::vector<std::filesystem::path>
FirmwareBench::listPackages
(
    const std::filesystem::path &dir
)
{
    std::vector<std::filesystem::path> out;
    std::error_code                    ec;
    for (const auto &entry : std::filesystem::directory_iterator(dir, ec))
    {
        if (entry.is_regular_file() && entry.path().extension() == ".embr")
        {
            out.push_back(entry.path());
        }
    }
    std::ranges::sort(out);
    return out;
}

/* ==== Private Function Implementations ==================================== */

bool
FirmwareBench::start
(
    const char           *pJob,
    std::function<void()> work
)
{
    {
        const std::scoped_lock lock(m_mutex);
        if (m_state.bBusy)
        {
            return false;
        }
        m_state.bBusy   = true;
        m_state.job     = pJob;
        m_state.stage   = "";
        m_state.percent = -1;
        m_state.result  = "";
    }
    if (m_worker.joinable())
    {
        m_worker.join(); // the last job has finished
    }
    m_worker = std::thread(
        // NOLINTNEXTLINE(bugprone-exception-escape): the job catches; only reporting can throw
        [this, work = std::move(work)]
        {
            try
            {
                // An updater opens the serial port before it talks (DTR on);
                // the device may have re-enumerated since anyone last did.
                m_hostAction(UsbHostCommand::OpenPort);
                std::this_thread::sleep_for(kPortOpenWait);
                work();
            }
            catch (const std::exception &ex)
            {
                finish(false, ex.what());
            }
        }
    );
    return true;
}

void
FirmwareBench::finish
(
    bool        bOk,
    std::string result
)
{
    const std::scoped_lock lock(m_mutex);
    m_state.bBusy     = false;
    m_state.bResultOk = bOk;
    m_state.result    = std::move(result);
}

void
FirmwareBench::runInfo()
{
    const auto           transport = fu::StreamTransport::open(m_spec);
    fu::BootloaderClient client(*transport);
    const auto           reply = client.getInfo();
    if (!reply.ok())
    {
        finish(
            false, std::string("INFO: ") + fu::Updater::statusName(reply.status)
        );
        return;
    }
    {
        const std::scoped_lock lock(m_mutex);
        m_state.info = infoLines(reply.value);
    }
    finish(true, "BOOTLOADER ANSWERED");
}

void
FirmwareBench::enterBootloader
(
    fu::BootloaderClient &client
)
{
    // As an updater on a computer does: if an app answers rather than the
    // bootloader, ask it to restart into the bootloader (the 1200-baud
    // touch), then open the port it comes back on.
    bool bBootloader = false;
    try
    {
        bBootloader = client.getInfo().ok();
    }
    catch (const fu::ResponseTimeout &)
    {
        bBootloader = false; // an app, or nothing yet: touch it
    }
    if (bBootloader)
    {
        return;
    }
    {
        const std::scoped_lock lock(m_mutex);
        m_state.stage = "1200 TOUCH";
    }
    m_hostAction(UsbHostCommand::Touch);
    std::this_thread::sleep_for(kRestartWait);
    // The restart takes as long as the emulator does: open the port and ask
    // until the bootloader answers, or let the update fail on its own.
    for (int attempt = 0; attempt <= kRestartRetries; ++attempt)
    {
        m_hostAction(UsbHostCommand::OpenPort);
        std::this_thread::sleep_for(kPortOpenWait);
        try
        {
            if (client.getInfo().ok())
            {
                return;
            }
        }
        catch (const fu::ResponseTimeout &)
        {
            bBootloader = false; // not up yet
        }
        std::this_thread::sleep_for(kRestartWait / 2);
    }
}

void
FirmwareBench::runUpdate
(
    const std::filesystem::path &path,
    FaultPlan                    plan
)
{
    const fu::Package    package   = fu::Package::load(path);
    const auto           transport = fu::StreamTransport::open(m_spec);
    FaultyTransport      faulty(*transport);
    fu::BootloaderClient client(faulty);
    fu::UpdaterOptions   options;
    options.bSkipHostChecks = plan.bSkipHostChecks;
    fu::Updater updater(client, options);
    enterBootloader(client);

    bool       bFired     = plan.fault == UpdateFault::None;
    const auto onProgress = [&](const fu::UpdateProgress &progress)
    {
        const int percent =
            (progress.total > 0U)
                ? static_cast<int>(
                      (uint64_t{progress.done} * 100U) / progress.total
                  )
                : -1;
        {
            const std::scoped_lock lock(m_mutex);
            m_state.stage   = stageLabel(progress.stage);
            m_state.percent = percent;
        }
        if (bFired || progress.stage != fu::UpdateStage::Writing ||
            percent < plan.atPercent)
        {
            return;
        }
        bFired = true;
        switch (plan.fault)
        {
            case UpdateFault::ResetDevice:
                m_hostAction(UsbHostCommand::Reset);
                break;
            case UpdateFault::PowerCut:
                m_hostAction(UsbHostCommand::PowerCycle);
                break;
            case UpdateFault::HostSleep:
                m_hostAction(UsbHostCommand::Suspend);
                break;
            case UpdateFault::DropLink: faulty.dropLink(); break;
            case UpdateFault::CorruptFrame: faulty.corruptNextWrite(); break;
            case UpdateFault::CorruptData: faulty.corruptNextWriteData(); break;
            case UpdateFault::None: break;
        }
    };

    const fu::UpdateResult result = updater.run(package, onProgress);
    std::string            text   = result.message;
    if (!result.ok() && result.deviceStatus != 0U)
    {
        text += std::string(" (") +
                fu::Updater::statusName(result.deviceStatus) + ")";
    }
    if (plan.fault != UpdateFault::None)
    {
        text = std::string(bFired ? "AFTER " : "WITHOUT ") +
               updateFaultLabel(plan.fault) + ": " + text;
    }
    if (result.bResumed)
    {
        text += " (RESUMED)";
    }
    finish(result.ok(), text);
}

void
FirmwareBench::runReboot
(
    bool bStay
)
{
    const auto             transport = fu::StreamTransport::open(m_spec);
    fu::BootloaderClient   client(*transport);
    const embrBootStatus_t status =
        client.reboot(bStay ? EMBR_BOOT_REBOOT_STAY : EMBR_BOOT_REBOOT_APP);
    finish(
        status == EMBR_BOOT_OK, std::string(
                                    bStay ? "RESTARTING INTO THE BOOTLOADER: "
                                          : "RESTARTING INTO THE APP: "
                                ) + fu::Updater::statusName(status)
    );
}

} // namespace vmxdeck::client_front_panel_sim
