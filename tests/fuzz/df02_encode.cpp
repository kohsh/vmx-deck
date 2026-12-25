/**
 * @file df02_encode.cpp
 * @brief DF-02 fuzzer: `vmxDeckEncodePacket()`, `vmxDeckEncodeMessage()`,
 *        and `vmxDeckCopyName()`.
 */

/* ==== Application Includes ================================================ */
#include "WireFuzzSupport.h"

/* ==== Library Includes ==================================================== */
#include <fuzzer/FuzzedDataProvider.h>
#include <vmxdeck/wire_protocol/codec.h>
#include <vmxdeck/wire_protocol/frame.h>
#include <vmxdeck/wire_protocol/vmx_serial_if.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace
{

constexpr uint8_t kCanaryByte   = 0xA5U;
constexpr size_t  kCanaryMargin = 16U;

void
checkCanaries
(
    const std::vector<uint8_t> &buf,
    size_t                      cap
)
{
    for (size_t i = cap; i < buf.size(); ++i)
    {
        if (buf[i] != kCanaryByte)
        {
            std::abort();
        }
    }
}

void
testCopyName
(
    FuzzedDataProvider &fdp
)
{
    const auto rawLen =
        fdp.ConsumeIntegralInRange<size_t>(0U, VMXDECK_MAX_NAME_LEN + 32U);
    const auto raw = fdp.ConsumeBytes<char>(rawLen);

    std::vector<char> dst(VMXDECK_MAX_NAME_LEN + 1U + kCanaryMargin, 'Z');
    uint8_t           outLen = 0xFFU;
    vmxDeckCopyName(
        dst.data(), &outLen, raw.empty() ? nullptr : raw.data(), raw.size()
    );

    for (size_t i = VMXDECK_MAX_NAME_LEN + 1U; i < dst.size(); ++i)
    {
        if (dst[i] != 'Z')
        {
            std::abort();
        }
    }
    if ((static_cast<size_t>(outLen) > VMXDECK_MAX_NAME_LEN) ||
        (dst[outLen] != '\0') || (outLen > raw.size()) ||
        ((outLen > 0U) && (std::memcmp(dst.data(), raw.data(), outLen) != 0)))
    {
        std::abort();
    }

    if (raw.size() <= VMXDECK_MAX_NAME_LEN)
    {
        if (outLen != raw.size())
        {
            std::abort();
        }
    }
    else if ((outLen > 0U) &&
             ((static_cast<uint8_t>(raw[outLen]) & 0xC0U) == 0x80U))
    {
        // Truncation stopped inside a UTF-8 continuation sequence.
        std::abort();
    }
}

void
verifyRoundTrippedMsg
(
    const vmxDeckMessage_t &expected,
    const vmxDeckMessage_t &decoded
)
{
    vmxDeckMessage_t norm  = expected;
    norm.header.version    = (expected.header.version != 0U)
                                 ? expected.header.version
                                 : VMXDECK_PROTOCOL_VERSION;
    norm.header.payloadLen = decoded.header.payloadLen;
    if (norm.header.msgType == VMXDECK_MSG_PAIR_REQUEST)
    {
        norm.body.pair.code = 0U;
    }
    if ((norm.header.msgType == VMXDECK_MSG_SET_DEVICE_MUTE) ||
        (norm.header.msgType == VMXDECK_MSG_SET_SESSION_MUTE))
    {
        norm.body.setMute.bIsMuted =
            (norm.body.setMute.bIsMuted != 0U) ? 1U : 0U;
    }
    if (!vmxdeck::fuzz::messagesEqual(norm, decoded))
    {
        std::abort();
    }
}

void
testEncodePacket
(
    FuzzedDataProvider     &fdp,
    const vmxDeckMessage_t &msg
)
{
    const auto cap = fdp.ConsumeIntegralInRange<size_t>(
        0U, VMXDECK_HEADER_SIZE + VMXDECK_MAX_PAYLOAD_SIZE + 8U
    );
    std::vector<uint8_t> buf(cap + kCanaryMargin, kCanaryByte);
    size_t               outLen = 0U;
    const auto           status = vmxDeckEncodePacket(
        &msg, (cap == 0U) ? nullptr : buf.data(), cap, &outLen
    );
    checkCanaries(buf, cap);

    if (status != VMXDECK_STATUS_OK)
    {
        return;
    }
    if ((outLen < VMXDECK_HEADER_SIZE) || (outLen > cap) ||
        (outLen > (VMXDECK_HEADER_SIZE + VMXDECK_MAX_PAYLOAD_SIZE)))
    {
        std::abort();
    }

    vmxDeckMessage_t decoded{};
    const auto decStatus = vmxDeckDecodePacket(buf.data(), outLen, &decoded);
    if ((msg.header.version != 0U) &&
        (msg.header.version != VMXDECK_PROTOCOL_VERSION))
    {
        if (decStatus != VMXDECK_STATUS_ERR_VERSION_MISMATCH)
        {
            std::abort();
        }
        return;
    }
    if (decStatus != VMXDECK_STATUS_OK)
    {
        std::abort();
    }
    verifyRoundTrippedMsg(msg, decoded);
}

void
testEncodeMessage
(
    FuzzedDataProvider     &fdp,
    const vmxDeckMessage_t &msg
)
{
    const auto cap = fdp.ConsumeIntegralInRange<size_t>(
        0U, VMXDECK_MAX_ENCODED_FRAME_SIZE + 8U
    );
    std::vector<uint8_t> frame(cap + kCanaryMargin, kCanaryByte);
    size_t               frameLen = 0U;
    const auto           status   = vmxDeckEncodeMessage(
        &msg, (cap == 0U) ? nullptr : frame.data(), cap, &frameLen
    );
    checkCanaries(frame, cap);

    if (status != VMXDECK_STATUS_OK)
    {
        return;
    }
    if ((frameLen < 2U) || (frameLen > cap) ||
        (frame[frameLen - 1U] != VMXDECK_FRAME_DELIMITER))
    {
        std::abort();
    }

    if ((msg.header.version != 0U) &&
        (msg.header.version != VMXDECK_PROTOCOL_VERSION))
    {
        return;
    }

    struct Capture
    {
        vmxDeckMessage_t msg{};
        vmxDeckStatus_t  status = VMXDECK_STATUS_ERR_BAD_PAYLOAD;
        size_t           count  = 0U;
    } capCtx;

    vmxDeckFrameDecoder_t dec{};
    vmxDeckFrameDecoderInit(&dec);
    vmxDeckFrameDecoderFeed(
        &dec, frame.data(), frameLen,
        [](const uint8_t *pPkt, size_t pktLen, void *pUd)
        {
            auto *pCap   = static_cast<Capture *>(pUd);
            pCap->status = vmxDeckDecodePacket(pPkt, pktLen, &pCap->msg);
            pCap->count++;
        },
        &capCtx
    );
    if ((capCtx.count != 1U) || (dec.frame.framesOk != 1U) ||
        (capCtx.status != VMXDECK_STATUS_OK))
    {
        std::abort();
    }
    verifyRoundTrippedMsg(msg, capCtx.msg);
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput // NOLINT(readability-identifier-naming)
    (
        const uint8_t *pData,
        size_t         size
    )
{
    FuzzedDataProvider fdp(pData, size);
    testCopyName(fdp);
    const auto msg = vmxdeck::fuzz::buildFuzzedMessage(fdp, false);
    testEncodePacket(fdp, msg);
    testEncodeMessage(fdp, msg);
    return 0;
}
