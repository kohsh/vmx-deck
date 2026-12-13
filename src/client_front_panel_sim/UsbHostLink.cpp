/**
 * @file UsbHostLink.cpp
 * @brief Command-port client for the emulated USB host (sleep and wake).
 * @ingroup vmxdeck_client_front_panel_sim
 */

/* ==== Application Includes ================================================ */
#include "BridgeSocket.h"

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_front_panel_sim/UsbHostLink.h>

/* ==== Standard Library Includes =========================================== */
#include <array>
#include <chrono>
#include <cstddef>
#include <utility>

namespace vmxdeck::client_front_panel_sim
{

/* ==== Internal Types ====================================================== */

namespace
{
namespace sock = bridge_socket;

constexpr int kPollMs         = 250;  ///< Gap between state polls.
constexpr int kReplyTimeoutMs = 6000; ///< The host answers within 5 s.

/** Value of the word `key=<0|1>` in @p line; -1 if absent. */
int
flagValue
(
    std::string_view line,
    std::string_view key
)
{
    for (size_t pos = line.find(key); pos != std::string_view::npos;
         pos        = line.find(key, pos + 1U))
    {
        const size_t eq         = pos + key.size();
        const bool   bWordStart = (pos == 0U) || (line[pos - 1U] == ' ');
        if (bWordStart && eq + 1U < line.size() && line[eq] == '=' &&
            (line[eq + 1U] == '0' || line[eq + 1U] == '1'))
        {
            return line[eq + 1U] - '0';
        }
    }
    return -1;
}
} // namespace

/* ==== Public Function Implementations ===================================== */

bool
parseUsbHostState
(
    std::string_view line,
    UsbHostState    &out
)
{
    const int configured = flagValue(line, "configured");
    const int dtr        = flagValue(line, "dtr");
    const int suspended  = flagValue(line, "suspended");
    if (configured < 0 || dtr < 0 || suspended < 0)
    {
        return false;
    }
    out.bConfigured = configured == 1;
    out.bDtr        = dtr == 1;
    out.bSuspended  = suspended == 1;
    return true;
}

UsbHostLink::UsbHostLink
(
    std::string host,
    uint16_t    port
)
: m_host(std::move(host)), m_port(port)
{
    sock::initSocketLibrary();
}

UsbHostLink::~UsbHostLink()
{
    try
    {
        stop();
    }
    catch (...) // NOLINT(bugprone-empty-catch)
    {
        // Destructor must never propagate exceptions.
    }
}

std::string_view
usbHostCommandText
(
    UsbHostCommand command
)
{
    switch (command)
    {
        case UsbHostCommand::Suspend: return "suspend";
        case UsbHostCommand::Resume: return "resume";
        case UsbHostCommand::OpenPort: return "open";
        case UsbHostCommand::ClosePort: return "close";
        case UsbHostCommand::Touch: return "touch";
        case UsbHostCommand::Reset: return "reset";
        case UsbHostCommand::PowerCycle: return "powercycle";
    }
    return "state";
}

void
UsbHostLink::start()
{
    if (m_bRunning.exchange(true))
    {
        return;
    }
    m_worker = std::thread(&UsbHostLink::workerLoop, this);
}

void
UsbHostLink::stop()
{
    m_bRunning.store(false);
    if (m_worker.joinable())
    {
        m_worker.join();
    }
}

void
UsbHostLink::requestSleep
(
    bool bAsleep
)
{
    request(bAsleep ? UsbHostCommand::Suspend : UsbHostCommand::Resume);
}

void
UsbHostLink::request
(
    UsbHostCommand command
)
{
    const std::scoped_lock lock(m_requestMutex);
    m_requests.push_back(command);
    m_bRequestPending.store(true);
}

UsbHostState
UsbHostLink::state() const
{
    const std::scoped_lock lock(m_stateMutex);
    return m_state;
}

/* ==== Private Function Implementations ==================================== */

void
UsbHostLink::sleepInterruptibleMs
(
    int totalMs
) const
{
    constexpr int kStepMs = 20;
    for (int slept = 0; slept < totalMs && m_bRunning.load(); slept += kStepMs)
    {
        if (m_bRequestPending.load())
        {
            return; // Send a request without waiting for the next poll.
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(kStepMs));
    }
}

bool
UsbHostLink::exchange
(
    std::intptr_t    sockHandle,
    std::string_view cmd
)
{
    std::string line(cmd);
    line.push_back('\n');
    if (!sock::sendAll(
            sockHandle, reinterpret_cast<const uint8_t *>(line.data()),
            line.size()
        ))
    {
        return false;
    }

    m_rxLine.clear();
    std::array<uint8_t, 128> buf{};
    int                      waitedMs = 0;
    while (m_bRunning.load() && waitedMs < kReplyTimeoutMs)
    {
        const int sel = sock::waitReadable(sockHandle, 50);
        if (sel < 0)
        {
            return false;
        }
        if (sel == 0)
        {
            waitedMs += 50;
            continue;
        }
        const std::ptrdiff_t n =
            sock::receiveSome(sockHandle, buf.data(), buf.size());
        if (n <= 0)
        {
            return false;
        }
        for (std::ptrdiff_t i = 0; i < n; ++i)
        {
            const auto ch = static_cast<char>(buf[static_cast<size_t>(i)]);
            if (ch == '\n')
            {
                UsbHostState parsed = state();
                if (parseUsbHostState(m_rxLine, parsed))
                {
                    parsed.bConnected = true;
                    const std::scoped_lock lock(m_stateMutex);
                    m_state = parsed;
                }
                return true;
            }
            if (ch != '\r')
            {
                m_rxLine.push_back(ch);
            }
        }
    }
    return false;
}

void
UsbHostLink::workerLoop()
{
    while (m_bRunning.load())
    {
        const sock::SocketHandle conn = sock::openTcpSocket();
        if (conn == sock::kInvalidSocket ||
            !sock::connectTcp(conn, m_host, m_port))
        {
            sock::closeSocket(conn);
            sleepInterruptibleMs(500);
            continue;
        }
        sock::setNoDelay(conn);

        while (m_bRunning.load())
        {
            std::string_view cmd = "state";
            {
                const std::scoped_lock lock(m_requestMutex);
                if (!m_requests.empty())
                {
                    cmd = usbHostCommandText(m_requests.front());
                    m_requests.pop_front();
                }
                m_bRequestPending.store(!m_requests.empty());
            }
            if (!exchange(conn, cmd))
            {
                break;
            }
            sleepInterruptibleMs(kPollMs);
        }

        sock::closeSocket(conn);
        const std::scoped_lock lock(m_stateMutex);
        m_state = UsbHostState{};
    }
}

} // namespace vmxdeck::client_front_panel_sim
