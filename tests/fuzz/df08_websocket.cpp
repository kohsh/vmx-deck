/**
 * @file df08_websocket.cpp
 * @brief DF-08 fuzzer: `WebSocketTransport` ordering, single disconnect report,
 *        no callback after `stop()`, and two-thread safety (TSan-clean).
 */

/* ==== Application Includes ================================================ */
#include "WebSocketTransport.h"

/* ==== Library Includes ==================================================== */
#include <crow/websocket.h>
#include <fuzzer/FuzzedDataProvider.h>

/* ==== Standard Library Includes =========================================== */
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <thread>
#include <vector>

namespace
{

using embr::link::TransportCallbacks;
using vmxdeck::web_service::WebSocketTransport;

class FakeCrowConnection final : public crow::websocket::connection
{
  public:
    void setTransport(
        WebSocketTransport *pTransport,
        bool                bCloseInline
    )
    {
        const std::scoped_lock lock(m_mutex);
        m_pTransport   = pTransport;
        m_bCloseInline = bCloseInline;
    }

    void markDetached()
    {
        const std::scoped_lock lock(m_mutex);
        m_bDetached = true;
    }

    void send_binary(
        std::string msg
    ) override
    {
        const std::scoped_lock lock(m_mutex);
        if (m_bDetached)
        {
            std::abort();
        }
        m_sent.push_back(std::move(msg));
    }

    void send_text(
        std::string /*msg*/
    ) override
    {
    }

    void send_ping(
        std::string /*msg*/
    ) override
    {
    }

    void send_pong(
        std::string /*msg*/
    ) override
    {
    }

    void close(
        std::string const &msg,
        uint16_t /*status_code*/
    ) override
    {
        WebSocketTransport *pTx     = nullptr;
        bool                bInline = false;
        {
            const std::scoped_lock lock(m_mutex);
            m_bClosed = true;
            pTx       = m_pTransport;
            bInline   = m_bCloseInline;
        }
        if (bInline && (pTx != nullptr))
        {
            pTx->onClosed(msg);
        }
    }

    std::string get_remote_ip() override
    {
        return "127.0.0.1";
    }

    uint16_t get_remote_port() override
    {
        return 12345U;
    }

    [[nodiscard]] std::string get_subprotocol() const override
    {
        return {};
    }

  private:
    std::mutex               m_mutex;
    WebSocketTransport      *m_pTransport   = nullptr;
    bool                     m_bCloseInline = false;
    bool                     m_bClosed      = false;
    bool                     m_bDetached    = false;
    std::vector<std::string> m_sent;
};

void
testPreStartOrdering
(
    FuzzedDataProvider &fdp
)
{
    FakeCrowConnection conn;
    const auto         transport = std::make_shared<WebSocketTransport>(
        &conn, "ws://127.0.0.1:12345", true
    );
    conn.setTransport(transport.get(), fdp.ConsumeBool());

    std::vector<uint8_t> expected;
    std::vector<uint8_t> actual;
    int                  connectCount    = 0;
    int                  disconnectCount = 0;
    bool                 bStopped        = false;

    transport->setCallbacks(
        TransportCallbacks{
            .onConnected =
                [&]
            {
                if (bStopped)
                {
                    std::abort();
                }
                ++connectCount;
            },
            .onDisconnected =
                [&](const std::string &)
            {
                if (bStopped || (connectCount == 0))
                {
                    std::abort();
                }
                ++disconnectCount;
            },
            .onBytesReceived =
                [&](std::span<const uint8_t> data)
            {
                if (bStopped || (connectCount == 0))
                {
                    std::abort();
                }
                actual.insert(actual.end(), data.begin(), data.end());
            },
        }
    );

    const auto preCount = fdp.ConsumeIntegralInRange<size_t>(0U, 5U);
    for (size_t i = 0U; i < preCount; ++i)
    {
        const auto len = fdp.ConsumeIntegralInRange<size_t>(0U, 24U);
        const auto raw = fdp.ConsumeBytes<uint8_t>(len);
        expected.insert(expected.end(), raw.begin(), raw.end());
        transport->onBinary(std::string(raw.begin(), raw.end()));
    }

    if (!actual.empty() || (connectCount != 0) || (disconnectCount != 0))
    {
        std::abort();
    }

    if (fdp.ConsumeBool())
    {
        // Stopped before it ever started: it must stay silent for good.
        transport->stop();
        bStopped = true;
        if (transport->start())
        {
            std::abort();
        }
        transport->onBinary("late");
        return;
    }

    if (!transport->start())
    {
        std::abort();
    }
    if ((connectCount != 1) || (actual != expected))
    {
        std::abort();
    }

    const auto postCount = fdp.ConsumeIntegralInRange<size_t>(0U, 4U);
    for (size_t i = 0U; i < postCount; ++i)
    {
        const auto len = fdp.ConsumeIntegralInRange<size_t>(0U, 24U);
        const auto raw = fdp.ConsumeBytes<uint8_t>(len);
        expected.insert(expected.end(), raw.begin(), raw.end());
        transport->onBinary(std::string(raw.begin(), raw.end()));
    }
    if (actual != expected)
    {
        std::abort();
    }

    const bool bClosedBeforeStop = fdp.ConsumeBool();
    if (bClosedBeforeStop)
    {
        transport->onClosed("peer gone");
        conn.markDetached();
        transport->onClosed("duplicate");
        if (disconnectCount != 1)
        {
            std::abort();
        }
    }

    transport->stop();
    bStopped = true;
    conn.markDetached();
    if (transport->start())
    {
        std::abort();
    }
    transport->onBinary("late");
    transport->onClosed("late");

    if (disconnectCount > 1)
    {
        std::abort();
    }
}

void
testConcurrentTwoThreads
(
    FuzzedDataProvider &fdp
)
{
    FakeCrowConnection conn;
    const auto         transport = std::make_shared<WebSocketTransport>(
        &conn, "ws://127.0.0.1:12345", true
    );
    conn.setTransport(transport.get(), fdp.ConsumeBool());

    std::atomic<bool> bStopReturned{false};
    std::atomic<bool> bViolation{false};
    std::atomic<int>  disconnectCount{0};

    const auto makeCallbacks = [&]
    {
        return TransportCallbacks{
            .onConnected =
                [&]
            {
                if (bStopReturned.load(std::memory_order_acquire))
                {
                    bViolation.store(true, std::memory_order_relaxed);
                }
            },
            .onDisconnected =
                [&](const std::string &)
            {
                disconnectCount.fetch_add(1, std::memory_order_relaxed);
                if (bStopReturned.load(std::memory_order_acquire))
                {
                    bViolation.store(true, std::memory_order_relaxed);
                }
            },
            .onBytesReceived =
                [&](std::span<const uint8_t>)
            {
                if (bStopReturned.load(std::memory_order_acquire))
                {
                    bViolation.store(true, std::memory_order_relaxed);
                }
            },
        };
    };

    transport->setCallbacks(makeCallbacks());

    const auto hostOps = fdp.ConsumeIntegralInRange<size_t>(1U, 16U);
    const std::vector<uint8_t> hostPlan = fdp.ConsumeBytes<uint8_t>(hostOps);
    const auto           ioOps  = fdp.ConsumeIntegralInRange<size_t>(1U, 16U);
    std::vector<uint8_t> ioPlan = fdp.ConsumeBytes<uint8_t>(ioOps);

    std::thread ioThread(
        [&]
        {
            for (const uint8_t op : ioPlan)
            {
                if ((op % 4U) == 0U)
                {
                    transport->onClosed("io closed");
                    conn.markDetached();
                    break;
                }
                const std::string payload(
                    static_cast<size_t>(op % 32U), static_cast<char>(op)
                );
                transport->onBinary(payload);
            }
        }
    );

    for (const uint8_t op : hostPlan)
    {
        switch (op % 5U)
        {
            case 0U: (void)transport->start(); break;
            case 1U:
            {
                const std::array<uint8_t, 4U> bytes = {op, 1U, 2U, 3U};
                (void)transport->send(bytes);
                break;
            }
            case 2U: (void)transport->isConnected(); break;
            case 3U: transport->disconnect("host disconnect"); break;
            default:
                if (!bStopReturned.load(std::memory_order_acquire))
                {
                    transport->setCallbacks(makeCallbacks());
                }
                break;
        }
    }
    transport->stop();
    bStopReturned.store(true, std::memory_order_release);
    ioThread.join();

    if (bViolation.load(std::memory_order_relaxed) ||
        (disconnectCount.load(std::memory_order_relaxed) > 1))
    {
        std::abort();
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput // NOLINT(readability-identifier-naming)
    (
        const uint8_t *pData,
        size_t         size
    )
{
    FuzzedDataProvider fdp(pData, size);
    testPreStartOrdering(fdp);
    testConcurrentTwoThreads(fdp);
    return 0;
}
