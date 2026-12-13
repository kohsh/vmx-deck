/**
 * @file FaultyTransport.cpp
 * @brief A byte transport that fails on request.
 * @ingroup vmxdeck_client_front_panel_sim
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_front_panel_sim/FaultyTransport.h>

/* ==== Library Includes ==================================================== */
#include <vmxdeck/bootloader_protocol/bl_frame.h>
#include <vmxdeck/bootloader_protocol/bl_protocol.h>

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

void
FaultyTransport::corruptNextWriteData()
{
    m_bCorruptDataNext.store(true);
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
    if (m_bCorruptDataNext.load())
    {
        const std::vector<uint8_t> changed = withDataChanged(data);
        if (!changed.empty())
        {
            m_bCorruptDataNext.store(false);
            m_corrupted.fetch_add(1);
            m_inner.write(changed);
            return;
        }
    }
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

std::vector<uint8_t>
FaultyTransport::withDataChanged
(
    std::span<const uint8_t> data
)
{
    struct Caught
    {
        bool                 bWrite = false;
        uint8_t              seq    = 0;
        std::vector<uint8_t> payload;
    } caught;
    vmxDeckBlDecoder_t decoder;
    vmxDeckBlDecoderInit(&decoder);
    vmxDeckBlDecoderFeed(
        &decoder, data.data(), data.size(),
        [](const vmxDeckBlFrame_t *pFrame, void *pUser)
        {
            auto &c = *static_cast<Caught *>(pUser);
            if (!c.bWrite && pFrame->type == VMXDECK_BL_CMD_WRITE &&
                pFrame->payloadLen > VMXDECK_BL_WRITE_HEADER_SIZE)
            {
                c.bWrite = true;
                c.seq    = pFrame->seq;
                c.payload.assign(
                    pFrame->pPayload, pFrame->pPayload + pFrame->payloadLen
                );
            }
        },
        &caught
    );
    if (!caught.bWrite)
    {
        return {};
    }
    const size_t dataLen = caught.payload.size() - VMXDECK_BL_WRITE_HEADER_SIZE;
    caught.payload[VMXDECK_BL_WRITE_HEADER_SIZE + (dataLen / 2U)] ^= 0x01U;
    std::vector<uint8_t> out(VMXDECK_BL_MAX_ENCODED_FRAME);
    size_t               outLen = 0;
    if (!vmxDeckBlFrameEncode(
            VMXDECK_BL_CMD_WRITE, caught.seq, caught.payload.data(),
            static_cast<uint16_t>(caught.payload.size()), out.data(),
            out.size(), &outLen
        ))
    {
        return {};
    }
    out.resize(outLen);
    return out;
}

} // namespace vmxdeck::client_front_panel_sim
