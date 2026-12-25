/**
 * @file df01_decode.cpp
 * @brief DF-01 fuzzer: `vmxDeckDecodePacket()` on raw, mutated, and
 *        out-of-range wire packets.
 */

/* ==== Application Includes ================================================ */
#include "WireFuzzSupport.h"

/* ==== Library Includes ==================================================== */
#include <fuzzer/FuzzedDataProvider.h>
#include <vmxdeck/wire_protocol/codec.h>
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
appendU16
(
    std::vector<uint8_t> &buf,
    uint16_t              val
)
{
    buf.push_back(static_cast<uint8_t>(val & 0xFFU));
    buf.push_back(
        static_cast<uint8_t>((static_cast<unsigned int>(val) >> 8U) & 0xFFU)
    );
}

void
syncPayloadLen
(
    std::vector<uint8_t> &pkt
)
{
    if (pkt.size() < VMXDECK_HEADER_SIZE)
    {
        return;
    }
    const auto declared =
        static_cast<uint16_t>(pkt.size() - VMXDECK_HEADER_SIZE);
    pkt[4] = static_cast<uint8_t>(declared & 0xFFU);
    pkt[5] = static_cast<uint8_t>(
        (static_cast<unsigned int>(declared) >> 8U) & 0xFFU
    );
}

void
verifyPacket
(
    const std::vector<uint8_t> &pkt
)
{
    vmxDeckMessage_t msg{};
    const auto       status = vmxDeckDecodePacket(
        pkt.empty() ? nullptr : pkt.data(), pkt.size(), &msg
    );
    if (status != VMXDECK_STATUS_OK)
    {
        return;
    }

    vmxdeck::fuzz::checkDecodedInvariants(msg, pkt.size());

    std::array<uint8_t, VMXDECK_HEADER_SIZE + VMXDECK_MAX_PAYLOAD_SIZE> reEnc{};
    size_t reEncLen = 0U;
    if (vmxDeckEncodePacket(&msg, reEnc.data(), reEnc.size(), &reEncLen) !=
        VMXDECK_STATUS_OK)
    {
        std::abort();
    }
    if ((reEncLen != pkt.size()) ||
        !std::equal(pkt.begin(), pkt.end(), reEnc.begin()))
    {
        std::abort();
    }

    vmxDeckMessage_t msg2{};
    if ((vmxDeckDecodePacket(reEnc.data(), reEncLen, &msg2) !=
         VMXDECK_STATUS_OK) ||
        !vmxdeck::fuzz::messagesEqual(msg, msg2))
    {
        std::abort();
    }
}

void
testMutatedValidPacket
(
    FuzzedDataProvider &fdp
)
{
    const auto msg = vmxdeck::fuzz::buildFuzzedMessage(fdp, true);
    std::array<uint8_t, VMXDECK_HEADER_SIZE + VMXDECK_MAX_PAYLOAD_SIZE> raw{};
    size_t rawLen = 0U;
    if (vmxDeckEncodePacket(&msg, raw.data(), raw.size(), &rawLen) !=
        VMXDECK_STATUS_OK)
    {
        return;
    }
    std::vector<uint8_t> pkt(
        raw.begin(), raw.begin() + static_cast<std::ptrdiff_t>(rawLen)
    );

    const auto muts = fdp.ConsumeIntegralInRange<size_t>(0U, 4U);
    for (size_t i = 0U; (i < muts) && (fdp.remaining_bytes() > 0U); ++i)
    {
        const auto kind = fdp.ConsumeIntegralInRange<uint8_t>(0U, 2U);
        if ((kind == 0U) && !pkt.empty())
        {
            const auto idx =
                fdp.ConsumeIntegralInRange<size_t>(0U, pkt.size() - 1U);
            pkt[idx] = fdp.ConsumeIntegral<uint8_t>();
        }
        else if (kind == 1U)
        {
            const auto newLen = fdp.ConsumeIntegralInRange<size_t>(
                0U, VMXDECK_HEADER_SIZE + VMXDECK_MAX_PAYLOAD_SIZE + 8U
            );
            const auto fillByte = fdp.ConsumeIntegral<uint8_t>();
            pkt.resize(newLen, fillByte);
            if (fdp.ConsumeBool())
            {
                syncPayloadLen(pkt);
            }
        }
        else if (pkt.size() >= VMXDECK_HEADER_SIZE)
        {
            const auto declared = fdp.ConsumeIntegral<uint16_t>();
            pkt[4]              = static_cast<uint8_t>(declared & 0xFFU);
            pkt[5]              = static_cast<uint8_t>(
                (static_cast<unsigned int>(declared) >> 8U) & 0xFFU
            );
        }
    }
    verifyPacket(pkt);
}

void
testUncheckedWireArrays
(
    FuzzedDataProvider &fdp
)
{
    std::vector<uint8_t> pkt;
    pkt.push_back(VMXDECK_PROTOCOL_VERSION);
    const bool bPeak = fdp.ConsumeBool();
    pkt.push_back(
        bPeak ? static_cast<uint8_t>(VMXDECK_MSG_PEAK_BATCH)
              : static_cast<uint8_t>(VMXDECK_MSG_PAIR)
    );
    pkt.push_back(0U);
    pkt.push_back(fdp.ConsumeIntegral<uint8_t>());
    pkt.push_back(0U);
    pkt.push_back(0U);

    if (bPeak)
    {
        const auto cnt = fdp.ConsumeIntegralInRange<uint8_t>(
            0U, static_cast<uint8_t>(VMXDECK_MAX_PEAK_BATCH_ENTRIES + 4U)
        );
        pkt.push_back(cnt);
        for (uint8_t i = 0U; i < cnt; ++i)
        {
            pkt.push_back(fdp.ConsumeBool() ? 1U : 0U);
            appendU16(pkt, fdp.ConsumeIntegral<uint16_t>());
            appendU16(
                pkt, fdp.ConsumeIntegralInRange<uint16_t>(
                         0U, static_cast<uint16_t>(VMXDECK_UQ1_15_ONE + 16U)
                     )
            );
        }
    }
    else
    {
        appendU16(pkt, fdp.ConsumeIntegral<uint16_t>());
        appendU16(pkt, fdp.ConsumeIntegral<uint16_t>());
        const auto nameLen = fdp.ConsumeIntegralInRange<uint8_t>(
            0U, static_cast<uint8_t>(VMXDECK_MAX_NAME_LEN + 8U)
        );
        pkt.push_back(nameLen);
        const auto bytes = fdp.ConsumeBytes<uint8_t>(nameLen);
        pkt.insert(pkt.end(), bytes.begin(), bytes.end());
        pkt.resize(VMXDECK_HEADER_SIZE + 5U + nameLen, 'a');
    }
    syncPayloadLen(pkt);
    verifyPacket(pkt);
}

void
testEncodeDecodeRoundTrip
(
    FuzzedDataProvider &fdp
)
{
    const auto msg = vmxdeck::fuzz::buildFuzzedMessage(fdp, false);
    std::array<uint8_t, VMXDECK_HEADER_SIZE + VMXDECK_MAX_PAYLOAD_SIZE> raw{};
    size_t rawLen = 0U;
    if (vmxDeckEncodePacket(&msg, raw.data(), raw.size(), &rawLen) !=
        VMXDECK_STATUS_OK)
    {
        return;
    }

    if ((msg.header.version == 0U) ||
        (msg.header.version == VMXDECK_PROTOCOL_VERSION))
    {
        vmxDeckMessage_t decoded{};
        if (vmxDeckDecodePacket(raw.data(), rawLen, &decoded) !=
            VMXDECK_STATUS_OK)
        {
            std::abort();
        }
        vmxdeck::fuzz::checkDecodedInvariants(decoded, rawLen);
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput // NOLINT(readability-identifier-naming)
    (
        const uint8_t *pData,
        size_t         size
    )
{
    // Treat the raw input directly as a packet first so hand-made seeds and
    // raw bytes reach the decoder without header overhead.
    verifyPacket(std::vector<uint8_t>(pData, pData + size));

    // Also test a length-consistent slice so raw size mutations reach
    // message-specific payload bounds without failing the outer length check.
    if ((size >= VMXDECK_HEADER_SIZE) &&
        (size <= (VMXDECK_HEADER_SIZE + VMXDECK_MAX_PAYLOAD_SIZE)))
    {
        std::vector<uint8_t> sized(pData, pData + size);
        syncPayloadLen(sized);
        verifyPacket(sized);
    }

    FuzzedDataProvider fdp(pData, size);
    testMutatedValidPacket(fdp);
    FuzzedDataProvider arrayFdp(pData, size);
    testUncheckedWireArrays(arrayFdp);
    FuzzedDataProvider roundTripFdp(pData, size);
    testEncodeDecodeRoundTrip(roundTripFdp);
    return 0;
}
