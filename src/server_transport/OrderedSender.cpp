/**
 * @file OrderedSender.cpp
 * @ingroup vmxdeck_server_transport
 * @brief Queues bytes in order and sends them with no lock held.
 */

/* ==== Application Includes ================================================ */
#include "OrderedSender.h"

/* ==== Standard Library Includes =========================================== */
#include <utility>

namespace vmxdeck::server_transport
{

/* ==== Public Function Implementations ===================================== */

OrderedSender::OrderedSender
(
    std::shared_ptr<embr::link::ITransport> pInner
)
: m_pInner(std::move(pInner))
{
}

void
OrderedSender::queue
(
    std::span<const uint8_t> data
)
{
    const std::scoped_lock lock(m_queueMutex);
    m_queue.insert(m_queue.end(), data.begin(), data.end());
}

void
OrderedSender::drain()
{
    for (;;)
    {
        {
            const std::unique_lock drainLock(m_drainMutex, std::try_to_lock);
            if (!drainLock.owns_lock())
            {
                return; // The drainer sends these too.
            }
            for (;;)
            {
                std::vector<uint8_t> chunk;
                {
                    const std::scoped_lock lock(m_queueMutex);
                    chunk.swap(m_queue);
                }
                if (chunk.empty())
                {
                    break;
                }
                (void)m_pInner->send(chunk);
            }
        }
        // Bytes queued while another caller gave up on the drain lock.
        const std::scoped_lock lock(m_queueMutex);
        if (m_queue.empty())
        {
            return;
        }
    }
}

void
OrderedSender::clear()
{
    const std::scoped_lock lock(m_queueMutex);
    m_queue.clear();
}

} // namespace vmxdeck::server_transport
