/**
 * @file FirmwareBench.h
 * @brief The computer's side of firmware updates, for the front panel: asks
 *        the bootloader what it holds, updates it, and injects faults on
 *        the way, through the firmware_update library the host apps use.
 * @ingroup vmxdeck_client_front_panel_sim
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_front_panel_sim/UsbHostLink.h>
#include <vmxdeck/firmware_update/BootloaderClient.h>

/* ==== Standard Library Includes =========================================== */
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace vmxdeck::client_front_panel_sim
{

/**
 * @addtogroup vmxdeck_client_front_panel_sim
 * @{
 */

/** @brief Something to go wrong while an update writes the image. */
enum class UpdateFault : uint8_t
{
    None,         ///< Nothing goes wrong.
    ResetDevice,  ///< The reset button is pressed.
    PowerCut,     ///< The board loses power (RAM too).
    DropLink,     ///< The computer's end of the link goes away.
    HostSleep,    ///< The computer goes to sleep (USB suspend).
    CorruptFrame, ///< One frame is damaged on its way to the device.
    CorruptData,  ///< One write's data is changed, in a well-formed frame.
};

/** @brief How many UpdateFault values there are. */
inline constexpr int kUpdateFaultCount = 7;

/** @brief A short upper-case label for @p fault. */
[[nodiscard]] const char *updateFaultLabel(UpdateFault fault);

/** @brief When and how an update is disturbed. */
struct FaultPlan
{
    UpdateFault fault = UpdateFault::None;
    /** @brief Once this share of the image (0–100) is written. */
    int atPercent = 50;
    /**
     * @brief Skip the computer's checks of the image, so the device's own
     *        checks (board, address, size, protocol) refuse it.
     */
    bool bSkipHostChecks = false;
};

/** @brief What the bench is doing and what it last found. */
struct BenchState
{
    bool        bBusy = false; ///< A job is running.
    std::string job;           ///< The running (or last) job's name.
    std::string stage;         ///< The update's stage, while updating.
    int         percent = -1;  ///< Progress 0–100, or -1 for none.
    std::string result;        ///< The last job's outcome, for people.
    bool        bResultOk = false;
    /** @brief The last `INFO`, a line per item (empty if none yet). */
    std::vector<std::string> info;
};

/**
 * @brief Runs one job at a time against the bootloader, on its own thread.
 *
 * Each job opens the serial port (DTR, through @p hostAction) and the data
 * port (taking the port over from whoever has it, as an updater on a
 * computer would), and closes the data port when done.
 * Faults that need the board or the USB host (resets, power, sleep) go
 * through @p hostAction.
 */
class FirmwareBench
{
  public:
    /** @brief Sends a command to the emulated USB host. */
    using HostAction = std::function<void(UsbHostCommand)>;

    /**
     * @param transportSpec Where the bootloader is (`tcp:HOST:PORT`, or a
     *        serial port), as firmware_update::StreamTransport::open takes it.
     * @param hostAction    Carries out resets, power cuts and sleep.
     */
    FirmwareBench(std::string transportSpec, HostAction hostAction);

    /// Waits for the running job.
    ~FirmwareBench();
    FirmwareBench(const FirmwareBench &)            = delete;
    FirmwareBench &operator=(const FirmwareBench &) = delete;

    /** @brief Reads `INFO`. False if a job is running. */
    bool readInfo();

    /** @brief Updates to the package at @p path, disturbed by @p plan. */
    bool update(const std::filesystem::path &path, FaultPlan plan);

    /** @brief Restarts the device: into the app, or (@p bStay) the bootloader. */
    bool reboot(bool bStay);

    /** @brief A snapshot of the state. */
    [[nodiscard]] BenchState state() const;

    /** @brief The `.vxfw` packages in @p dir, by name. */
    [[nodiscard]] static std::vector<std::filesystem::path>
    listPackages(const std::filesystem::path &dir);

  private:
    /// Touches the device into its bootloader if an app answers instead.
    void enterBootloader(firmware_update::BootloaderClient &client);

    bool start(const char *pJob, std::function<void()> work);
    void finish(bool bOk, std::string result);
    void runInfo();
    void runUpdate(const std::filesystem::path &path, FaultPlan plan);
    void runReboot(bool bStay);

    std::string        m_spec;
    HostAction         m_hostAction;
    mutable std::mutex m_mutex;
    BenchState         m_state;
    std::thread        m_worker;
};

/** @} */

} // namespace vmxdeck::client_front_panel_sim
