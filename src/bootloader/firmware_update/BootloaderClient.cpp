/**
 * @file BootloaderClient.cpp
 * @ingroup vmxdeck_firmware_update
 * @brief Bootloader requests with sequence matching, timeouts and retries.
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/firmware_update/BootloaderClient.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <optional>
#include <string>

namespace vmxdeck::firmware_update
{

/* ==== Forward Declarations ================================================ */

namespace
{

uint32_t
readU32
(
    std::span<const uint8_t> bytes,
    size_t                   offset
)
{
    return static_cast<uint32_t>(bytes[offset]) |
           (static_cast<uint32_t>(bytes[offset + 1]) << 8U) |
           (static_cast<uint32_t>(bytes[offset + 2]) << 16U) |
           (static_cast<uint32_t>(bytes[offset + 3]) << 24U);
}

vmxDeckBlStatus_t
statusOf
(
    const std::vector<uint8_t> &response
)
{
    if (response.empty())
    {
        throw BadResponse("empty response");
    }
    return static_cast<vmxDeckBlStatus_t>(response[0]);
}

} // namespace

/** @brief The decoder and the frame being waited for. */
struct BootloaderClient::Impl
{
    vmxDeckBlDecoder_t decoder{};
    uint8_t            seq      = 0;
    uint8_t            wantType = 0;
    uint8_t            wantSeq  = 0;

    std::vector<uint8_t> response;
    bool                 bHaveResponse = false;

    static void onFrame(
        const vmxDeckBlFrame_t *pFrame,
        void                   *pUser
    )
    {
        auto *self = static_cast<Impl *>(pUser);
        if (pFrame->type == self->wantType && pFrame->seq == self->wantSeq &&
            !self->bHaveResponse)
        {
            self->response.assign(
                pFrame->pPayload, pFrame->pPayload + pFrame->payloadLen
            );
            self->bHaveResponse = true;
        }
    }
};

/* ==== Public Function Implementations ===================================== */

BootloaderClient::BootloaderClient
(
    ByteTransport &transport,
    ClientOptions  options
)
: m_transport(transport), m_options(options), m_pImpl(std::make_unique<Impl>())
{
    vmxDeckBlDecoderInit(&m_pImpl->decoder);
}

BootloaderClient::~BootloaderClient() = default;

std::vector<uint8_t>
BootloaderClient::request
(
    uint8_t                   command,
    std::span<const uint8_t>  payload,
    std::chrono::milliseconds timeout,
    int                       attempts
)
{
    std::vector<uint8_t>     frame(VMXDECK_BL_MAX_ENCODED_FRAME);
    std::array<uint8_t, 512> buffer{};
    for (int attempt = 0; attempt < attempts; ++attempt)
    {
        Impl &impl    = *m_pImpl;
        impl.seq      = static_cast<uint8_t>(impl.seq + 1U);
        impl.wantType = static_cast<uint8_t>(command | VMXDECK_BL_RESPONSE_BIT);
        impl.wantSeq  = impl.seq;
        impl.response.clear();
        impl.bHaveResponse = false;

        size_t len = 0;
        if (!vmxDeckBlFrameEncode(
                command, impl.seq, payload.data(),
                static_cast<uint16_t>(payload.size()), frame.data(),
                frame.size(), &len
            ))
        {
            throw std::invalid_argument("request payload too large");
        }
        m_transport.write(std::span<const uint8_t>(frame.data(), len));

        // A read that returns 0 has used up its wait (real or simulated time);
        // bytes that aren't the awaited response (stale replies) don't extend
        // the wait past the deadline.
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (!impl.bHaveResponse)
        {
            const auto left =
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    deadline - std::chrono::steady_clock::now()
                );
            const size_t n = m_transport.read(
                buffer, left.count() > 0 ? left : std::chrono::milliseconds(1)
            );
            if (n == 0)
            {
                break;
            }
            vmxDeckBlDecoderFeed(
                &impl.decoder, buffer.data(), n, &Impl::onFrame, &impl
            );
        }
        if (impl.bHaveResponse)
        {
            return impl.response;
        }
    }
    throw ResponseTimeout("no response to command " + std::to_string(command));
}

Reply<BootloaderInfo>
BootloaderClient::getInfo()
{
    const auto response = request(
        VMXDECK_BL_CMD_GET_INFO, {}, m_options.responseTimeout,
        m_options.attempts
    );
    Reply<BootloaderInfo> reply;
    reply.status = statusOf(response);
    if (!reply.ok())
    {
        return reply;
    }
    const std::span<const uint8_t> body(
        response.data() + 1, response.size() - 1
    );
    if (!vmxDeckBlInfoDecode(body.data(), body.size(), &reply.value.prefix))
    {
        throw BadResponse("INFO too short");
    }
    BootloaderInfo      &info = reply.value;
    std::vector<uint8_t> lo;
    std::vector<uint8_t> hi;
    struct Ctx
    {
        BootloaderInfo       *pInfo;
        std::vector<uint8_t> *pLo;
        std::vector<uint8_t> *pHi;
    } ctx{.pInfo = &info, .pLo = &lo, .pHi = &hi};
    (void)vmxDeckBlInfoForEachTlv(
        body.data(), body.size(),
        [](uint8_t type, const uint8_t *pData, uint8_t len, void *pUser)
        {
            auto const                    *c = static_cast<Ctx *>(pUser);
            const std::span<const uint8_t> data(pData, len);
            switch (type)
            {
                case VMXDECK_BL_TLV_KEY_IDS:
                    c->pInfo->keyIds.assign(data.begin(), data.end());
                    break;
                case VMXDECK_BL_TLV_CRASH:
                    if (len >= 5)
                    {
                        c->pInfo->crashCount = data[0];
                        c->pInfo->lastFault  = readU32(data, 1);
                    }
                    break;
                case VMXDECK_BL_TLV_RESET_FLAGS:
                    if (len >= 4)
                    {
                        c->pInfo->resetCause = readU32(data, 0);
                    }
                    break;
                case VMXDECK_BL_TLV_SLOT_HEADER_LO:
                    c->pLo->assign(data.begin(), data.end());
                    break;
                case VMXDECK_BL_TLV_SLOT_HEADER_HI:
                    c->pHi->assign(data.begin(), data.end());
                    break;
                default: break;
            }
        },
        &ctx
    );
    if (lo.size() == 128 && hi.size() == 128)
    {
        info.slotHeader = std::move(lo);
        info.slotHeader.insert(info.slotHeader.end(), hi.begin(), hi.end());
    }
    return reply;
}

Reply<bool>
BootloaderClient::begin
(
    std::span<const uint8_t, 256> header,
    uint8_t                       flags
)
{
    std::vector<uint8_t> payload(header.begin(), header.end());
    payload.push_back(flags);
    const auto response =
        request(VMXDECK_BL_CMD_BEGIN, payload, m_options.responseTimeout, 1);
    Reply<bool> reply;
    reply.status = statusOf(response);
    reply.value  = reply.ok() && response.size() >= 2 && response[1] != 0;
    return reply;
}

Reply<uint32_t>
BootloaderClient::write
(
    uint32_t                 offset,
    std::span<const uint8_t> data
)
{
    std::vector<uint8_t> payload(4 + data.size());
    payload[0] = static_cast<uint8_t>(offset & 0xFFU);
    payload[1] = static_cast<uint8_t>((offset >> 8U) & 0xFFU);
    payload[2] = static_cast<uint8_t>((offset >> 16U) & 0xFFU);
    payload[3] = static_cast<uint8_t>(offset >> 24U);
    std::ranges::copy(data, payload.begin() + 4);
    const auto response = request(
        VMXDECK_BL_CMD_WRITE, payload, m_options.responseTimeout,
        m_options.attempts
    );
    Reply<uint32_t> reply;
    reply.status = statusOf(response);
    reply.value  = response.size() >= 5 ? readU32(response, 1) : 0;
    return reply;
}

Reply<uint8_t>
BootloaderClient::finish()
{
    const auto response = request(
        VMXDECK_BL_CMD_FINISH, {}, m_options.finishTimeout, m_options.attempts
    );
    Reply<uint8_t> reply;
    reply.status = statusOf(response);
    reply.value  = response.size() >= 2 ? response[1] : 0;
    return reply;
}

Reply<BootloaderStatus>
BootloaderClient::status()
{
    const auto response = request(
        VMXDECK_BL_CMD_STATUS, {}, m_options.responseTimeout, m_options.attempts
    );
    Reply<BootloaderStatus> reply;
    reply.status = statusOf(response);
    if (reply.ok())
    {
        if (response.size() < VMXDECK_BL_STATUS_RESPONSE_SIZE)
        {
            throw BadResponse("STATUS too short");
        }
        reply.value.state     = static_cast<vmxDeckBlState_t>(response[1]);
        reply.value.operation = static_cast<vmxDeckBlOperation_t>(response[2]);
        reply.value.done      = readU32(response, 3);
        reply.value.total     = readU32(response, 7);
        reply.value.lastError = static_cast<vmxDeckBlStatus_t>(response[11]);
    }
    return reply;
}

vmxDeckBlStatus_t
BootloaderClient::abort()
{
    return statusOf(request(
        VMXDECK_BL_CMD_ABORT, {}, m_options.responseTimeout, m_options.attempts
    ));
}

vmxDeckBlStatus_t
BootloaderClient::reboot
(
    uint8_t mode
)
{
    const uint8_t payload[1] = {mode};
    return statusOf(
        request(VMXDECK_BL_CMD_REBOOT, payload, m_options.responseTimeout, 1)
    );
}

} // namespace vmxdeck::firmware_update
