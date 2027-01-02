/**
 * @file FrameTest.cpp
 * @brief Unit tests for wire_protocol COBS + CRC-16 streaming frame codec.
 */

/* ==== Library Includes ==================================================== */
#include <gtest/gtest.h>
#include <vmxdeck/wire_protocol/frame.h>

/* ==== Standard Library Includes =========================================== */
#include <array>
#include <cstdint>
#include <vector>

/* ==== Internal Types ====================================================== */

namespace
{

struct CaptureContext
{
    std::vector<std::vector<uint8_t>> packets;
};

/* ==== Static Function Implementations ===================================== */

void
onFrame
(
    const uint8_t *pPacket,
    size_t         packetLen,
    void          *pUserData
)
{
    auto *pCtx = static_cast<CaptureContext *>(pUserData);
    pCtx->packets.emplace_back(pPacket, pPacket + packetLen);
}

std::vector<uint8_t>
makeDummyPacket
(
    uint8_t seq,
    size_t  payloadLen
)
{
    std::vector<uint8_t> pkt(VMXDECK_HEADER_SIZE + payloadLen);
    pkt[0] = VMXDECK_PROTOCOL_VERSION;
    pkt[1] = static_cast<uint8_t>(VMXDECK_MSG_PING);
    pkt[2] = VMXDECK_FLAG_NONE;
    pkt[3] = seq;
    pkt[4] = static_cast<uint8_t>(payloadLen & 0xFFU);
    pkt[5] = static_cast<uint8_t>((payloadLen >> 8U) & 0xFFU);
    for (size_t i = 0U; i < payloadLen; ++i)
    {
        pkt[VMXDECK_HEADER_SIZE + i] = static_cast<uint8_t>((i * 7U) & 0xFFU);
    }
    return pkt;
}

void
expectNoErrors
(
    const vmxDeckFrameDecoder_t &dec
)
{
    EXPECT_EQ(dec.frame.crcErrors, 0U);
    EXPECT_EQ(dec.frame.cobsErrors, 0U);
    EXPECT_EQ(dec.frame.lengthErrors, 0U);
    EXPECT_EQ(dec.frame.overflowErrors, 0U);
}

void
appendEncodedFrame
(
    std::vector<uint8_t>       &stream,
    const std::vector<uint8_t> &packet
)
{
    std::array<uint8_t, VMXDECK_MAX_ENCODED_FRAME_SIZE> frame{};
    size_t                                              frameLen = 0U;
    ASSERT_TRUE(vmxDeckFrameEncode(
        packet.data(), packet.size(), frame.data(), frame.size(), &frameLen
    ));
    ASSERT_LE(frameLen, frame.size());
    for (size_t i = 0U; i < frameLen; ++i)
    {
        stream.push_back(frame[i]);
    }
}

} // namespace

/* ==== Tests =============================================================== */

TEST(
    FrameTest,
    EncodeDecodeRoundTripSingleByteStreaming
)
{
    const auto packet = makeDummyPacket(1U, 12U);

    std::array<uint8_t, VMXDECK_MAX_ENCODED_FRAME_SIZE> frame{};
    size_t                                              frameLen = 0U;
    ASSERT_TRUE(vmxDeckFrameEncode(
        packet.data(), packet.size(), frame.data(), frame.size(), &frameLen
    ));
    ASSERT_GT(frameLen, 0U);
    EXPECT_EQ(frame[frameLen - 1U], VMXDECK_FRAME_DELIMITER);

    vmxDeckFrameDecoder_t dec{};
    vmxDeckFrameDecoderInit(&dec);
    CaptureContext ctx;

    // Feed 1 byte at a time to stress streaming accumulation.
    for (size_t i = 0U; i < frameLen; ++i)
    {
        vmxDeckFrameDecoderFeed(&dec, &frame[i], 1U, &onFrame, &ctx);
    }

    EXPECT_EQ(dec.frame.framesOk, 1U);
    expectNoErrors(dec);
    ASSERT_EQ(ctx.packets.size(), 1U);
    EXPECT_EQ(ctx.packets[0], packet);
}

TEST(
    FrameTest,
    BackToBackFramesAndIdleZeroDelimiters
)
{
    const auto pkt1 = makeDummyPacket(10U, 0U);
    const auto pkt2 = makeDummyPacket(11U, VMXDECK_MAX_PAYLOAD_SIZE);

    std::vector<uint8_t> stream = {0x00U, 0x00U};
    appendEncodedFrame(stream, pkt1);
    stream.push_back(0x00U);
    appendEncodedFrame(stream, pkt2);
    stream.push_back(0x00U);

    vmxDeckFrameDecoder_t dec{};
    vmxDeckFrameDecoderInit(&dec);
    CaptureContext ctx;
    vmxDeckFrameDecoderFeed(&dec, stream.data(), stream.size(), &onFrame, &ctx);

    EXPECT_EQ(dec.frame.framesOk, 2U);
    EXPECT_EQ(dec.frame.crcErrors, 0U);
    ASSERT_EQ(ctx.packets.size(), 2U);
    EXPECT_EQ(ctx.packets[0], pkt1);
    EXPECT_EQ(ctx.packets[1], pkt2);
}

TEST(
    FrameTest,
    RejectsCorruptedCrcAndRecoversOnNextFrame
)
{
    const auto pkt = makeDummyPacket(20U, 8U);

    std::array<uint8_t, VMXDECK_MAX_ENCODED_FRAME_SIZE> goodFrame{};
    size_t                                              frameLen = 0U;
    ASSERT_TRUE(vmxDeckFrameEncode(
        pkt.data(), pkt.size(), goodFrame.data(), goodFrame.size(), &frameLen
    ));

    auto badFrame = goodFrame;
    // Flip a bit in a non-code payload byte without introducing 0x00.
    badFrame[2] ^= 0x01U;
    if (badFrame[2] == 0x00U)
    {
        badFrame[2] = 0x02U;
    }

    vmxDeckFrameDecoder_t dec{};
    vmxDeckFrameDecoderInit(&dec);
    CaptureContext ctx;

    vmxDeckFrameDecoderFeed(&dec, badFrame.data(), frameLen, &onFrame, &ctx);
    vmxDeckFrameDecoderFeed(&dec, goodFrame.data(), frameLen, &onFrame, &ctx);

    EXPECT_EQ(dec.frame.crcErrors + dec.frame.cobsErrors, 1U);
    EXPECT_EQ(dec.frame.framesOk, 1U);
    ASSERT_EQ(ctx.packets.size(), 1U);
    EXPECT_EQ(ctx.packets[0], pkt);
}

TEST(
    FrameTest,
    RecoversFromOversizeGarbageBurst
)
{
    const auto pkt = makeDummyPacket(30U, 4U);

    std::vector<uint8_t> stream;
    stream.reserve(VMXDECK_MAX_ENCODED_FRAME_SIZE + 256U);
    stream.assign(VMXDECK_MAX_ENCODED_FRAME_SIZE + 100U, 0x55U);
    stream.push_back(VMXDECK_FRAME_DELIMITER);
    appendEncodedFrame(stream, pkt);

    vmxDeckFrameDecoder_t dec{};
    vmxDeckFrameDecoderInit(&dec);
    CaptureContext ctx;
    vmxDeckFrameDecoderFeed(&dec, stream.data(), stream.size(), &onFrame, &ctx);

    EXPECT_EQ(dec.frame.overflowErrors, 1U);
    EXPECT_EQ(dec.frame.framesOk, 1U);
    ASSERT_EQ(ctx.packets.size(), 1U);
    EXPECT_EQ(ctx.packets[0], pkt);
}

TEST(
    FrameTest,
    RejectsTooShortEncodedPacket
)
{
    // Valid COBS of 4 bytes (< VMXDECK_HEADER_SIZE + VMXDECK_CRC_SIZE)
    const std::array<uint8_t, 6U> shortFrame = {
        0x05U, 0x01U, 0x02U, 0x03U, 0x04U, 0x00U,
    };

    vmxDeckFrameDecoder_t dec{};
    vmxDeckFrameDecoderInit(&dec);
    CaptureContext ctx;
    vmxDeckFrameDecoderFeed(
        &dec, shortFrame.data(), shortFrame.size(), &onFrame, &ctx
    );

    EXPECT_EQ(dec.frame.lengthErrors, 1U);
    EXPECT_EQ(dec.frame.framesOk, 0U);
    EXPECT_TRUE(ctx.packets.empty());
}

TEST(
    FrameTest,
    EncodeRejectsOutOfRangeLengthAndInvalidArgs
)
{
    const auto validPacket = makeDummyPacket(40U, 4U);
    std::array<uint8_t, VMXDECK_MAX_ENCODED_FRAME_SIZE> frame{};
    size_t                                              frameLen = 0U;

    // Packet shorter than VMXDECK_HEADER_SIZE
    EXPECT_FALSE(vmxDeckFrameEncode(
        validPacket.data(), 0U, frame.data(), frame.size(), &frameLen
    ));
    EXPECT_FALSE(vmxDeckFrameEncode(
        validPacket.data(), VMXDECK_HEADER_SIZE - 1U, frame.data(),
        frame.size(), &frameLen
    ));

    // Packet longer than VMXDECK_HEADER_SIZE + VMXDECK_MAX_PAYLOAD_SIZE
    const std::vector<uint8_t> oversizePacket(
        VMXDECK_HEADER_SIZE + VMXDECK_MAX_PAYLOAD_SIZE + 1U, 0x11U
    );
    EXPECT_FALSE(vmxDeckFrameEncode(
        oversizePacket.data(), oversizePacket.size(), frame.data(),
        frame.size(), &frameLen
    ));

    // NULL arguments and insufficient output buffer capacity
    EXPECT_FALSE(vmxDeckFrameEncode(
        nullptr, validPacket.size(), frame.data(), frame.size(), &frameLen
    ));
    EXPECT_FALSE(vmxDeckFrameEncode(
        validPacket.data(), validPacket.size(), nullptr, frame.size(), &frameLen
    ));
    EXPECT_FALSE(vmxDeckFrameEncode(
        validPacket.data(), validPacket.size(), frame.data(), frame.size(),
        nullptr
    ));
    EXPECT_FALSE(vmxDeckFrameEncode(
        validPacket.data(), validPacket.size(), frame.data(), 0U, &frameLen
    ));
    EXPECT_FALSE(vmxDeckFrameEncode(
        validPacket.data(), validPacket.size(), frame.data(), 4U, &frameLen
    ));
}

TEST(
    FrameTest,
    DecoderNullPointersAreNoOps
)
{
    const std::array<uint8_t, 4U> bytes = {0x01U, 0x02U, 0x03U, 0x00U};
    CaptureContext                ctx;

    vmxDeckFrameDecoderInit(nullptr);
    vmxDeckFrameDecoderReset(nullptr);
    vmxDeckFrameDecoderFeed(
        nullptr, bytes.data(), bytes.size(), &onFrame, &ctx
    );

    EXPECT_TRUE(ctx.packets.empty());
}

TEST(
    FrameTest,
    DecoderResetDropsPartialFrameAndKeepsCounters
)
{
    const auto pkt1 = makeDummyPacket(50U, 6U);
    const auto pkt2 = makeDummyPacket(51U, 8U);

    std::array<uint8_t, VMXDECK_MAX_ENCODED_FRAME_SIZE> frame1{};
    size_t                                              frame1Len = 0U;
    ASSERT_TRUE(vmxDeckFrameEncode(
        pkt1.data(), pkt1.size(), frame1.data(), frame1.size(), &frame1Len
    ));

    std::array<uint8_t, VMXDECK_MAX_ENCODED_FRAME_SIZE> frame2{};
    size_t                                              frame2Len = 0U;
    ASSERT_TRUE(vmxDeckFrameEncode(
        pkt2.data(), pkt2.size(), frame2.data(), frame2.size(), &frame2Len
    ));

    vmxDeckFrameDecoder_t dec{};
    vmxDeckFrameDecoderInit(&dec);
    CaptureContext ctx;

    // Receive one good frame, then start a second frame without its delimiter.
    vmxDeckFrameDecoderFeed(&dec, frame1.data(), frame1Len, &onFrame, &ctx);
    ASSERT_EQ(dec.frame.framesOk, 1U);
    ASSERT_EQ(ctx.packets.size(), 1U);

    vmxDeckFrameDecoderFeed(
        &dec, frame2.data(), frame2Len / 2U, &onFrame, &ctx
    );
    vmxDeckFrameDecoderReset(&dec);

    // Counters stay intact; a delimiter after reset must not emit an error.
    EXPECT_EQ(dec.frame.framesOk, 1U);
    expectNoErrors(dec);

    const uint8_t delimiter = VMXDECK_FRAME_DELIMITER;
    vmxDeckFrameDecoderFeed(&dec, &delimiter, 1U, &onFrame, &ctx);
    EXPECT_EQ(dec.frame.framesOk, 1U);
    expectNoErrors(dec);

    // A complete frame after reset decodes cleanly.
    vmxDeckFrameDecoderFeed(&dec, frame2.data(), frame2Len, &onFrame, &ctx);
    EXPECT_EQ(dec.frame.framesOk, 2U);
    expectNoErrors(dec);
    ASSERT_EQ(ctx.packets.size(), 2U);
    EXPECT_EQ(ctx.packets[0], pkt1);
    EXPECT_EQ(ctx.packets[1], pkt2);
}

TEST(
    FrameTest,
    DecoderNullCallbackStillCountsFrames
)
{
    const auto packet = makeDummyPacket(60U, 4U);

    std::array<uint8_t, VMXDECK_MAX_ENCODED_FRAME_SIZE> frame{};
    size_t                                              frameLen = 0U;
    ASSERT_TRUE(vmxDeckFrameEncode(
        packet.data(), packet.size(), frame.data(), frame.size(), &frameLen
    ));

    vmxDeckFrameDecoder_t dec{};
    vmxDeckFrameDecoderInit(&dec);
    vmxDeckFrameDecoderFeed(&dec, frame.data(), frameLen, nullptr, nullptr);

    EXPECT_EQ(dec.frame.framesOk, 1U);
    expectNoErrors(dec);
}
