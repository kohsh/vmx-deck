/**
 * @file UsbHostLink.h
 * @brief Client for the emulated USB host's command port in
 *        `sim/renode/EmbrUsbOtgFs.cs (Embr)`: the computer on the other end of
 *        the deck's USB-C cable (sleep and wake, the serial port, the
 *        1200-baud touch) and the board's reset and power.
 * @ingroup vmxdeck_client_front_panel_sim
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <atomic>
#include <cstdint>
#include <deque>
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

/** @brief A command for the emulated USB host (`EmbrUsbOtgFs.cs (Embr)`). */
enum class UsbHostCommand : uint8_t
{
    Suspend,    ///< The computer sleeps: it suspends the bus.
    Resume,     ///< The computer wakes.
    OpenPort,   ///< An app opens the serial port (DTR on).
    ClosePort,  ///< The app closes it (DTR off).
    Touch,      ///< The 1200-baud touch: open at 1200 baud, then close.
    Reset,      ///< The board's reset button.
    PowerCycle, ///< The board loses power and gets it back (RAM is lost).
};

/** @brief The command line for @p command, as the host's port takes it. */
[[nodiscard]] std::string_view usbHostCommandText(UsbHostCommand command);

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
 *        its state and sends commands (UsbHostCommand), in order.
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

    /**
     * @brief Queues @p command for the host.
     *
     * Sent on the worker thread's next turn, after any queued before it; lost
     * if the port isn't reachable then. `state()` shows the result.
     */
    void request(UsbHostCommand command);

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

    /** Commands waiting for the worker, oldest first. */
    mutable std::mutex         m_requestMutex;
    std::deque<UsbHostCommand> m_requests;
    std::atomic<bool>          m_bRequestPending{false};

    mutable std::mutex m_stateMutex;
    UsbHostState       m_state;
    std::string        m_rxLine;
};

/** @} */

} // namespace vmxdeck::client_front_panel_sim
