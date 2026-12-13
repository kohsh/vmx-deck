/**
 * @file FaultyTransport.cpp
 * @brief A byte transport that fails on request.
 * @ingroup vmxdeck_client_front_panel_sim
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_front_panel_sim/FaultyTransport.h>

/* ==== Standard Library Includes =========================================== */
#include <vector>

namespace vmxdeck::client_front_panel_sim
{

/* ==== Public Function Implementations ===================================== */

FaultyTransport::FaultyTransport
(
    firmware_update::ByteTransport &inner
)
: m_inner(inner)
{
}

void
FaultyTransport::dropLink()
{
    m_bDropped.store(true);
}

void
FaultyTransport::corruptNextWrite()
{
    m_bCorruptNext.store(true);
}

int
FaultyTransport::corruptedWrites() const
{
    return m_corrupted.load();
}

void
FaultyTransport::write
(
    std::span<const uint8_t> data
)
{
    throwIfDropped();
    if (!data.empty() && m_bCorruptNext.exchange(false))
    {
        std::vector<uint8_t> damaged(data.begin(), data.end());
        damaged[damaged.size() / 2U] ^= 0x10U;
        m_corrupted.fetch_add(1);
        m_inner.write(damaged);
        return;
    }
    m_inner.write(data);
}

size_t
FaultyTransport::read
(
    std::span<uint8_t>        buffer,
    std::chrono::milliseconds timeout
)
{
    throwIfDropped();
    return m_inner.read(buffer, timeout);
}

void
FaultyTransport::sleep
(
    std::chrono::milliseconds duration
)
{
    m_inner.sleep(duration);
}

/* ==== Private Function Implementations ==================================== */

void
FaultyTransport::throwIfDropped() const
{
    if (m_bDropped.load())
    {
        throw firmware_update::TransportClosed("the link was dropped");
    }
}

} // namespace vmxdeck::client_front_panel_sim
