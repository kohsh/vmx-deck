/**
 * @file UsbHostLink.h
 * @brief Client for the emulated USB host's command port in
 *        `sim/renode/VmxDeckUsbOtgFs.cs`: puts the computer on the other end
 *        of the deck's USB-C cable to sleep and wakes it again.
 * @ingroup vmxdeck_client_front_panel_sim
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>

namespace vmxdeck::client_front_panel_sim
{

/**
 * @addtogroup vmxdeck_client_front_panel_sim
 * @{
 */

/** @brief What the emulated USB host last reported. */
struct UsbHostState
{
    bool bConnected  = false; ///< The command port is reachable.
    bool bConfigured = false; ///< The host has configured the deck.
    bool bDtr        = false; ///< An app has the serial port open.
    bool bSuspended  = false; ///< The host has suspended the bus (asleep).
};

/**
 * @brief Parses a state line, `configured=<0|1> dtr=<0|1> suspended=<0|1>`.
 *
 * @param line  The line, without its newline.
 * @param[out] out Updated with the three flags (`bConnected` is untouched).
 * @return False (and @p out untouched) unless all three flags are present.
 */
[[nodiscard]] bool parseUsbHostState(std::string_view line, UsbHostState &out);

/**
 * @brief Keeps a connection to the emulated USB host's command port, polls
 *        its state and sends sleep (suspend) and wake (resume) requests.
 *
 * A background thread does all socket work, so the UI thread never blocks.
 */
class UsbHostLink
{
  public:
    /**
     * @param host IPv4 literal of the Renode host (usually `"127.0.0.1"`).
     * @param port The command port the `.resc` gave `StartSockets`.
     */
    UsbHostLink(std::string host, uint16_t port);

    /// Stops the worker thread.
    ~UsbHostLink();

    UsbHostLink(const UsbHostLink &)            = delete;
    UsbHostLink &operator=(const UsbHostLink &) = delete;

    /// Starts the auto-reconnecting worker thread (idempotent).
    void start();

    /// Stops and joins the worker thread (idempotent).
    void stop();

    /**
     * @brief Asks the host to suspend (@p bAsleep) or resume the bus.
     *
     * Sent on the worker thread's next turn; `state()` shows the result.
     */
    void requestSleep(bool bAsleep);

    /// Latest state reported by the host.
    [[nodiscard]] UsbHostState state() const;

  private:
    void workerLoop();
    bool exchange(std::intptr_t sock, std::string_view cmd);
    void sleepInterruptibleMs(int totalMs) const;

    std::string       m_host;
    uint16_t          m_port = 0U;
    std::atomic<bool> m_bRunning{false};
    std::thread       m_worker;

    /** 0: nothing to send, 1: suspend, 2: resume. */
    std::atomic<int> m_request{0};

    mutable std::mutex m_stateMutex;
    UsbHostState       m_state;
    std::string        m_rxLine;
};

/** @} */

} // namespace vmxdeck::client_front_panel_sim
