/**
 * @file df03_frames.cpp
 * @brief DF-03 fuzzer: `vmxDeckFrameDecoderFeed()` chunking invariance and
 *        delimiter recovery.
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
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace
{

void
onPacket
(
    const uint8_t *pPacket,
    size_t         packetLen,
    void          *pUserData
)
{
    auto *pPackets =
        static_cast<std::vector<std::vector<uint8_t>> *>(pUserData);
    pPackets->emplace_back(pPacket, pPacket + packetLen);
}

std::vector<uint8_t>
encodeValidFrame
(
    const vmxDeckMessage_t &msg
)
{
    std::array<uint8_t, VMXDECK_MAX_ENCODED_FRAME_SIZE> frame{};
    size_t                                              frameLen = 0U;
    if (vmxDeckEncodeMessage(&msg, frame.data(), frame.size(), &frameLen) !=
        VMXDECK_STATUS_OK)
    {
        return {};
    }
    return {frame.begin(),
            frame.begin() + static_cast<std::ptrdiff_t>(frameLen)};
}

std::vector<uint8_t>
buildFuzzedStream
(
    FuzzedDataProvider &fdp,
    vmxDeckMessage_t   &outFinalMsg
)
{
    std::vector<uint8_t> stream;
    const auto           segments = fdp.ConsumeIntegralInRange<size_t>(0U, 8U);
    for (size_t i = 0U; (i < segments) && (fdp.remaining_bytes() > 0U); ++i)
    {
        if (fdp.ConsumeBool())
        {
            const auto msg    = vmxdeck::fuzz::buildFuzzedMessage(fdp, true);
            auto       framed = encodeValidFrame(msg);
            // Damage roughly one in eight valid frames.
            if (!framed.empty() &&
                (fdp.ConsumeIntegralInRange<uint8_t>(0U, 7U) == 0U))
            {
                const auto idx =
                    fdp.ConsumeIntegralInRange<size_t>(0U, framed.size() - 1U);
                framed[idx] ^= fdp.ConsumeIntegralInRange<uint8_t>(1U, 0xFFU);
            }
            stream.insert(stream.end(), framed.begin(), framed.end());
        }
        else
        {
            const auto junkLen = fdp.ConsumeIntegralInRange<size_t>(0U, 128U);
            const auto junk    = fdp.ConsumeBytes<uint8_t>(junkLen);
            stream.insert(stream.end(), junk.begin(), junk.end());
        }
    }

    // Delimiter followed by a guaranteed-good frame.
    stream.push_back(VMXDECK_FRAME_DELIMITER);
    outFinalMsg = vmxdeck::fuzz::buildFuzzedMessage(fdp, true);
    if (outFinalMsg.header.version == 0U)
    {
        outFinalMsg.header.version = VMXDECK_PROTOCOL_VERSION;
    }
    auto finalFrame = encodeValidFrame(outFinalMsg);
    if (finalFrame.empty())
    {
        outFinalMsg                = {};
        outFinalMsg.header.version = VMXDECK_PROTOCOL_VERSION;
        outFinalMsg.header.msgType = VMXDECK_MSG_PING;
        finalFrame                 = encodeValidFrame(outFinalMsg);
    }
    stream.insert(stream.end(), finalFrame.begin(), finalFrame.end());
    return stream;
}

void
feedAndCheckStream
(
    const std::vector<uint8_t> &stream,
    FuzzedDataProvider         &fdp,
    const vmxDeckMessage_t     *pExpectedFinal
)
{
    vmxDeckFrameDecoder_t             decA{};
    std::vector<std::vector<uint8_t>> pktsA;
    vmxDeckFrameDecoderInit(&decA);
    for (const uint8_t b : stream)
    {
        vmxDeckFrameDecoderFeed(&decA, &b, 1U, onPacket, &pktsA);
    }

    vmxDeckFrameDecoder_t             decB{};
    std::vector<std::vector<uint8_t>> pktsB;
    vmxDeckFrameDecoderInit(&decB);
    size_t pos = 0U;
    while (pos < stream.size())
    {
        const auto chunk = fdp.ConsumeIntegralInRange<size_t>(
            0U, std::min<size_t>(64U, stream.size() - pos)
        );
        vmxDeckFrameDecoderFeed(&decB, &stream[pos], chunk, onPacket, &pktsB);
        pos += chunk;
        if ((chunk == 0U) && (fdp.remaining_bytes() == 0U))
        {
            vmxDeckFrameDecoderFeed(
                &decB, &stream[pos], stream.size() - pos, onPacket, &pktsB
            );
            break;
        }
    }

    if ((pktsA != pktsB) || (decA.frame.framesOk != decB.frame.framesOk) ||
        (decA.frame.crcErrors != decB.frame.crcErrors) ||
        (decA.frame.cobsErrors != decB.frame.cobsErrors) ||
        (decA.frame.lengthErrors != decB.frame.lengthErrors) ||
        (decA.frame.overflowErrors != decB.frame.overflowErrors))
    {
        std::abort();
    }

    for (const auto &pkt : pktsA)
    {
        if ((pkt.size() < VMXDECK_HEADER_SIZE) ||
            (pkt.size() > (VMXDECK_HEADER_SIZE + VMXDECK_MAX_PAYLOAD_SIZE)))
        {
            std::abort();
        }
        std::array<uint8_t, VMXDECK_MAX_ENCODED_FRAME_SIZE> reEnc{};
        size_t                                              reEncLen = 0U;
        if (!vmxDeckFrameEncode(
                pkt.data(), pkt.size(), reEnc.data(), reEnc.size(), &reEncLen
            ))
        {
            std::abort();
        }
    }

    if (pExpectedFinal != nullptr)
    {
        if (pktsA.empty())
        {
            std::abort();
        }
        vmxDeckMessage_t decoded{};
        if (vmxDeckDecodePacket(
                pktsA.back().data(), pktsA.back().size(), &decoded
            ) != VMXDECK_STATUS_OK)
        {
            std::abort();
        }
        vmxDeckMessage_t norm  = *pExpectedFinal;
        norm.header.payloadLen = decoded.header.payloadLen;
        if (norm.header.msgType == VMXDECK_MSG_PAIR_REQUEST)
        {
            norm.body.pair.code = 0U;
        }
        if (!vmxdeck::fuzz::messagesEqual(norm, decoded))
        {
            std::abort();
        }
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

    // Raw stream chunking invariance.
    const auto rawLen = fdp.ConsumeIntegralInRange<size_t>(
        0U, VMXDECK_MAX_ENCODED_FRAME_SIZE * 2U
    );
    const auto rawStream = fdp.ConsumeBytes<uint8_t>(rawLen);
    feedAndCheckStream(rawStream, fdp, nullptr);

    // Structured stream with ~1/8 damaged frames + trailing good frame.
    vmxDeckMessage_t finalMsg{};
    const auto       stream = buildFuzzedStream(fdp, finalMsg);
    feedAndCheckStream(stream, fdp, &finalMsg);
    return 0;
}
