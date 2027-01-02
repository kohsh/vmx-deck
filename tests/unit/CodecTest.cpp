/**
 * @file CodecTest.cpp
 * @brief Unit tests for wire_protocol packet serialization, deserialization,
 *        UQ1.15 fixed-point conversion, and UTF-8 name truncation.
 */

/* ==== Library Includes ==================================================== */
#include <gtest/gtest.h>
#include <vmxdeck/wire_protocol/codec.h>
#include <vmxdeck/wire_protocol/frame.h>
#include <vmxdeck/wire_protocol/usb_identity.h>

/* ==== Standard Library Includes =========================================== */
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

/* ==== Static Function Implementations ===================================== */

namespace
{

vmxDeckMessage_t
roundTripViaFrame
(
    const vmxDeckMessage_t &input
)
{
    std::array<uint8_t, VMXDECK_MAX_ENCODED_FRAME_SIZE> frame{};
    size_t                                              frameLen = 0U;
    EXPECT_EQ(
        vmxDeckEncodeMessage(&input, frame.data(), frame.size(), &frameLen),
        VMXDECK_STATUS_OK
    );

    struct RxState
    {
        vmxDeckMessage_t msg{};
        vmxDeckStatus_t  status = VMXDECK_STATUS_ERR_BAD_PAYLOAD;
        size_t           count  = 0U;
    } rx;

    vmxDeckFrameDecoder_t dec{};
    vmxDeckFrameDecoderInit(&dec);

    vmxDeckFrameDecoderFeed(
        &dec, frame.data(), frameLen,
        [](const uint8_t *pPkt, size_t pktLen, void *pUd)
        {
            auto *pSt   = static_cast<RxState *>(pUd);
            pSt->status = vmxDeckDecodePacket(pPkt, pktLen, &pSt->msg);
            pSt->count++;
        },
        &rx
    );

    EXPECT_EQ(dec.frame.framesOk, 1U);
    EXPECT_EQ(rx.count, 1U);
    EXPECT_EQ(rx.status, VMXDECK_STATUS_OK);
    return rx.msg;
}

void
verifyUq115Clamping()
{
    EXPECT_EQ(vmxDeckUq115FromFloat(0.0F), VMXDECK_UQ1_15_ZERO);
    EXPECT_EQ(vmxDeckUq115FromFloat(0.5F), static_cast<vmxDeckUq115_t>(16384U));
    EXPECT_EQ(vmxDeckUq115FromFloat(1.0F), VMXDECK_UQ1_15_ONE);

    // Out-of-range and NaN clamping
    EXPECT_EQ(vmxDeckUq115FromFloat(-0.25F), VMXDECK_UQ1_15_ZERO);
    EXPECT_EQ(vmxDeckUq115FromFloat(1.5F), VMXDECK_UQ1_15_ONE);
    EXPECT_EQ(vmxDeckVolumeFromFloat(1.0F), VMXDECK_UQ1_15_ONE);
    EXPECT_EQ(vmxDeckVolumeFromFloat(1.5F), VMXDECK_VOLUME_LIMIT_ABOVE_ONE);
    EXPECT_EQ(vmxDeckVolumeFromFloat(9.0F), 0xFFFFU);
    EXPECT_EQ(vmxDeckVolumeFromFloat(-1.0F), VMXDECK_UQ1_15_ZERO);
    EXPECT_EQ(vmxDeckVolumeFromFloat(std::nanf("")), VMXDECK_UQ1_15_ZERO);
    EXPECT_FLOAT_EQ(vmxDeckVolumeToFloat(VMXDECK_VOLUME_LIMIT_ABOVE_ONE), 1.5F);
    EXPECT_EQ(
        vmxDeckUq115FromFloat(std::numeric_limits<float>::quiet_NaN()),
        VMXDECK_UQ1_15_ZERO
    );
    EXPECT_EQ(
        vmxDeckUq115FromFloat(-std::numeric_limits<float>::infinity()),
        VMXDECK_UQ1_15_ZERO
    );
    EXPECT_EQ(
        vmxDeckUq115FromFloat(std::numeric_limits<float>::infinity()),
        VMXDECK_UQ1_15_ONE
    );
}

void
verifyUq115FloatRoundTrip()
{
    // Exact round-trip at endpoints and 0.5
    EXPECT_FLOAT_EQ(vmxDeckUq115ToFloat(VMXDECK_UQ1_15_ZERO), 0.0F);
    EXPECT_FLOAT_EQ(vmxDeckUq115ToFloat(16384U), 0.5F);
    EXPECT_FLOAT_EQ(vmxDeckUq115ToFloat(VMXDECK_UQ1_15_ONE), 1.0F);
    EXPECT_FLOAT_EQ(vmxDeckUq115ToFloat(0xFFFFU), 1.0F);

    // Precision check: worst-case quantization error <= 0.5 LSB = 1/65536
    for (int i = 0; i <= 1000; ++i)
    {
        const float f  = static_cast<float>(i) / 1000.0F;
        const float rt = vmxDeckUq115ToFloat(vmxDeckUq115FromFloat(f));
        EXPECT_NEAR(rt, f, (1.0F / 65536.0F) + 1e-6F);
    }
}

void
verifyHelloMessagesRoundTrip()
{
    {
        vmxDeckMessage_t tx{};
        tx.header.msgType                = VMXDECK_MSG_CLIENT_HELLO;
        tx.header.seq                    = 1U;
        tx.body.clientHello.maxFrameSize = VMXDECK_MAX_ENCODED_FRAME_SIZE;
        tx.body.clientHello.requestedPeakPeriodMs = 125U;
        tx.body.clientHello.capabilities          = 0xCAFEBABEU;

        const auto rx = roundTripViaFrame(tx);
        EXPECT_EQ(rx.header.version, VMXDECK_PROTOCOL_VERSION);
        EXPECT_EQ(rx.header.msgType, VMXDECK_MSG_CLIENT_HELLO);
        EXPECT_EQ(rx.header.seq, 1U);
        EXPECT_EQ(
            rx.body.clientHello.maxFrameSize, VMXDECK_MAX_ENCODED_FRAME_SIZE
        );
        EXPECT_EQ(rx.body.clientHello.requestedPeakPeriodMs, 125U);
        EXPECT_EQ(rx.body.clientHello.capabilities, 0xCAFEBABEU);
    }

    {
        vmxDeckMessage_t tx{};
        tx.header.msgType                      = VMXDECK_MSG_SERVER_HELLO;
        tx.header.seq                          = 2U;
        tx.body.serverHello.maxFrameSize       = VMXDECK_MAX_ENCODED_FRAME_SIZE;
        tx.body.serverHello.activePeakPeriodMs = 50U;
        tx.body.serverHello.sessionEpoch       = 42U;
        tx.body.serverHello.capabilities       = 0x00000003U;

        const auto rx = roundTripViaFrame(tx);
        EXPECT_EQ(
            rx.body.serverHello.maxFrameSize, VMXDECK_MAX_ENCODED_FRAME_SIZE
        );
        EXPECT_EQ(rx.body.serverHello.activePeakPeriodMs, 50U);
        EXPECT_EQ(rx.body.serverHello.sessionEpoch, 42U);
        EXPECT_EQ(rx.body.serverHello.capabilities, 0x00000003U);
    }

    {
        vmxDeckMessage_t tx{};
        tx.header.msgType                    = VMXDECK_MSG_CLIENT_INFO;
        tx.header.seq                        = 3U;
        tx.body.clientInfo.firmwareVersion   = 0x00050002U;
        tx.body.clientInfo.bootloaderVersion = 0x01000000U;
        tx.body.clientInfo.capabilities =
            VMXDECK_CLIENT_CAP_BOOTLOADER | VMXDECK_CLIENT_CAP_CONFIRMED;

        const auto rx = roundTripViaFrame(tx);
        EXPECT_EQ(rx.header.msgType, VMXDECK_MSG_CLIENT_INFO);
        EXPECT_EQ(rx.header.payloadLen, 12U);
        EXPECT_EQ(rx.body.clientInfo.firmwareVersion, 0x00050002U);
        EXPECT_EQ(rx.body.clientInfo.bootloaderVersion, 0x01000000U);
        EXPECT_EQ(
            rx.body.clientInfo.capabilities,
            VMXDECK_CLIENT_CAP_BOOTLOADER | VMXDECK_CLIENT_CAP_CONFIRMED
        );
        EXPECT_FALSE(rx.body.clientInfo.bHasBoardInfo);

        // The long form, for a server with VMXDECK_SERVER_CAP_CLIENT_BOARD.
        tx.body.clientInfo.bHasBoardInfo = true;
        tx.body.clientInfo.boardId       = 0x0F411B01U;
        const auto rxLong                = roundTripViaFrame(tx);
        EXPECT_EQ(rxLong.header.payloadLen, 16U);
        EXPECT_TRUE(rxLong.body.clientInfo.bHasBoardInfo);
        EXPECT_EQ(rxLong.body.clientInfo.boardId, 0x0F411B01U);
        EXPECT_EQ(rxLong.body.clientInfo.firmwareVersion, 0x00050002U);
    }
}

void
verifyPingAndEmptyControlRoundTrip()
{
    const std::array<uint8_t, 2U> pingTypes = {
        static_cast<uint8_t>(VMXDECK_MSG_PING),
        static_cast<uint8_t>(VMXDECK_MSG_PONG),
    };
    for (const uint8_t msgType : pingTypes)
    {
        vmxDeckMessage_t tx{};
        tx.header.msgType            = msgType;
        tx.header.seq                = 3U;
        tx.body.pingPong.timestampMs = 0x12345678U;

        const auto rx = roundTripViaFrame(tx);
        EXPECT_EQ(rx.header.msgType, msgType);
        EXPECT_EQ(rx.body.pingPong.timestampMs, 0x12345678U);
    }

    {
        vmxDeckMessage_t tx{};
        tx.header.msgType = VMXDECK_MSG_REQUEST_SNAPSHOT;
        tx.header.seq     = 4U;
        const auto rx     = roundTripViaFrame(tx);
        EXPECT_EQ(rx.header.msgType, VMXDECK_MSG_REQUEST_SNAPSHOT);
        EXPECT_EQ(rx.header.payloadLen, 0U);
    }

    {
        vmxDeckMessage_t tx{};
        tx.header.msgType = VMXDECK_MSG_SERVER_GOODBYE;
        tx.header.seq     = 9U;
        const auto rx     = roundTripViaFrame(tx);
        EXPECT_EQ(rx.header.msgType, VMXDECK_MSG_SERVER_GOODBYE);
        EXPECT_EQ(rx.header.payloadLen, 0U);
    }
}

void
verifySnapshotAndAckRoundTrip()
{
    {
        vmxDeckMessage_t tx{};
        tx.header.msgType                  = VMXDECK_MSG_SNAPSHOT_BEGIN;
        tx.header.seq                      = 5U;
        tx.body.snapshotBegin.snapshotId   = 7U;
        tx.body.snapshotBegin.deviceCount  = 3U;
        tx.body.snapshotBegin.sessionCount = 11U;
        const auto rx                      = roundTripViaFrame(tx);
        EXPECT_EQ(rx.body.snapshotBegin.snapshotId, 7U);
        EXPECT_EQ(rx.body.snapshotBegin.deviceCount, 3U);
        EXPECT_EQ(rx.body.snapshotBegin.sessionCount, 11U);
    }

    {
        vmxDeckMessage_t tx{};
        tx.header.msgType              = VMXDECK_MSG_SNAPSHOT_END;
        tx.header.seq                  = 6U;
        tx.body.snapshotEnd.snapshotId = 7U;
        const auto rx                  = roundTripViaFrame(tx);
        EXPECT_EQ(rx.body.snapshotEnd.snapshotId, 7U);
    }

    const std::array<uint8_t, 2U> ackTypes = {
        static_cast<uint8_t>(VMXDECK_MSG_ACK),
        static_cast<uint8_t>(VMXDECK_MSG_NACK),
    };
    for (const uint8_t msgType : ackTypes)
    {
        vmxDeckMessage_t tx{};
        tx.header.msgType      = msgType;
        tx.header.seq          = 7U;
        tx.body.ack.refSeq     = 99U;
        tx.body.ack.refMsgType = VMXDECK_MSG_SET_SESSION_VOLUME;
        tx.body.ack.status     = static_cast<uint8_t>(
            (msgType == VMXDECK_MSG_ACK) ? VMXDECK_STATUS_OK
                                         : VMXDECK_STATUS_ERR_NOT_FOUND
        );

        const auto rx = roundTripViaFrame(tx);
        EXPECT_EQ(rx.header.msgType, msgType);
        EXPECT_EQ(rx.body.ack.refSeq, 99U);
        EXPECT_EQ(rx.body.ack.refMsgType, VMXDECK_MSG_SET_SESSION_VOLUME);
        EXPECT_EQ(rx.body.ack.status, tx.body.ack.status);
    }
}

void
verifyVolumeCommandsRoundTrip()
{
    const std::array<uint8_t, 2U> volTypes = {
        static_cast<uint8_t>(VMXDECK_MSG_SET_DEVICE_VOLUME),
        static_cast<uint8_t>(VMXDECK_MSG_SET_SESSION_VOLUME),
    };
    for (const uint8_t msgType : volTypes)
    {
        vmxDeckMessage_t tx{};
        tx.header.msgType        = msgType;
        tx.header.flags          = VMXDECK_FLAG_ACK_REQUESTED;
        tx.body.setVolume.handle = 7U;
        tx.body.setVolume.volume = 20000U;

        const auto rx = roundTripViaFrame(tx);
        EXPECT_EQ(rx.header.msgType, msgType);
        EXPECT_EQ(rx.header.flags, VMXDECK_FLAG_ACK_REQUESTED);
        EXPECT_EQ(rx.body.setVolume.handle, 7U);
        EXPECT_EQ(rx.body.setVolume.volume, 20000U);
    }
}

void
verifyMuteAndPeakCommandsRoundTrip()
{
    const std::array<uint8_t, 2U> muteTypes = {
        static_cast<uint8_t>(VMXDECK_MSG_SET_DEVICE_MUTE),
        static_cast<uint8_t>(VMXDECK_MSG_SET_SESSION_MUTE),
    };
    for (const uint8_t msgType : muteTypes)
    {
        vmxDeckMessage_t tx{};
        tx.header.msgType        = msgType;
        tx.body.setMute.handle   = 9U;
        tx.body.setMute.bIsMuted = 1U;

        const auto rx = roundTripViaFrame(tx);
        EXPECT_EQ(rx.header.msgType, msgType);
        EXPECT_EQ(rx.body.setMute.handle, 9U);
        EXPECT_EQ(rx.body.setMute.bIsMuted, 1U);
    }

    vmxDeckMessage_t tx{};
    tx.header.msgType              = VMXDECK_MSG_SET_PEAK_PERIOD;
    tx.body.setPeakPeriod.periodMs = 60U;

    const auto rx = roundTripViaFrame(tx);
    EXPECT_EQ(rx.body.setPeakPeriod.periodMs, 60U);
}

std::vector<uint8_t>
encodePacketToVector
(
    const vmxDeckMessage_t &msg
)
{
    std::array<uint8_t, VMXDECK_HEADER_SIZE + VMXDECK_MAX_PAYLOAD_SIZE> buf{};
    size_t outLen = 0U;
    EXPECT_EQ(
        vmxDeckEncodePacket(&msg, buf.data(), buf.size(), &outLen),
        VMXDECK_STATUS_OK
    );
    return {buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(outLen)};
}

std::vector<vmxDeckMessage_t>
makeControlAndAuthMessages()
{
    std::vector<vmxDeckMessage_t> msgs;

    {
        vmxDeckMessage_t msg{};
        msg.header.msgType                = VMXDECK_MSG_CLIENT_HELLO;
        msg.body.clientHello.maxFrameSize = VMXDECK_MAX_ENCODED_FRAME_SIZE;
        msg.body.clientHello.capabilities = VMXDECK_CLIENT_CAP_BOOTLOADER;
        msg.body.clientHello.requestedPeakPeriodMs = 50U;
        msgs.push_back(msg);
    }
    {
        vmxDeckMessage_t msg{};
        msg.header.msgType                = VMXDECK_MSG_SERVER_HELLO;
        msg.body.serverHello.maxFrameSize = VMXDECK_MAX_ENCODED_FRAME_SIZE;
        msg.body.serverHello.activePeakPeriodMs = 50U;
        msg.body.serverHello.sessionEpoch       = 1U;
        msg.body.serverHello.capabilities = VMXDECK_SERVER_CAP_CLIENT_INFO;
        msgs.push_back(msg);
    }
    {
        vmxDeckMessage_t msg{};
        msg.header.msgType                    = VMXDECK_MSG_CLIENT_INFO;
        msg.body.clientInfo.firmwareVersion   = 0x00010203U;
        msg.body.clientInfo.bootloaderVersion = 0x00010000U;
        msg.body.clientInfo.capabilities      = VMXDECK_CLIENT_CAP_BOOTLOADER;
        msg.body.clientInfo.bHasBoardInfo     = false;
        msgs.push_back(msg);

        msg.body.clientInfo.bHasBoardInfo = true;
        msg.body.clientInfo.boardId       = 0x0F411B01U;
        msgs.push_back(msg);
    }
    constexpr std::array<uint8_t, 2U> kPingTypes = {
        static_cast<uint8_t>(VMXDECK_MSG_PING),
        static_cast<uint8_t>(VMXDECK_MSG_PONG),
    };
    for (const uint8_t msgType : kPingTypes)
    {
        vmxDeckMessage_t msg{};
        msg.header.msgType            = msgType;
        msg.body.pingPong.timestampMs = 0x11223344U;
        msgs.push_back(msg);
    }
    {
        vmxDeckMessage_t msg{};
        msg.header.msgType                  = VMXDECK_MSG_SNAPSHOT_BEGIN;
        msg.body.snapshotBegin.snapshotId   = 1U;
        msg.body.snapshotBegin.deviceCount  = 2U;
        msg.body.snapshotBegin.sessionCount = 3U;
        msgs.push_back(msg);
    }
    {
        vmxDeckMessage_t msg{};
        msg.header.msgType              = VMXDECK_MSG_SNAPSHOT_END;
        msg.body.snapshotEnd.snapshotId = 1U;
        msgs.push_back(msg);
    }
    constexpr std::array<uint8_t, 2U> kAckTypes = {
        static_cast<uint8_t>(VMXDECK_MSG_ACK),
        static_cast<uint8_t>(VMXDECK_MSG_NACK),
    };
    for (const uint8_t msgType : kAckTypes)
    {
        vmxDeckMessage_t msg{};
        msg.header.msgType      = msgType;
        msg.body.ack.refSeq     = 4U;
        msg.body.ack.refMsgType = VMXDECK_MSG_PING;
        msg.body.ack.status     = VMXDECK_STATUS_OK;
        msgs.push_back(msg);
    }
    {
        vmxDeckMessage_t msg{};
        msg.header.msgType = VMXDECK_MSG_AUTH;
        std::memset(msg.body.auth.token, 0x5AU, VMXDECK_TOKEN_SIZE);
        msgs.push_back(msg);
    }
    {
        vmxDeckMessage_t msg{};
        msg.header.msgType = VMXDECK_MSG_PAIR;
        msg.body.pair.code = 123456U;
        vmxDeckCopyName(msg.body.pair.name, &msg.body.pair.nameLen, "Deck", 4U);
        msgs.push_back(msg);
    }
    {
        vmxDeckMessage_t msg{};
        msg.header.msgType = VMXDECK_MSG_PAIR_REQUEST;
        vmxDeckCopyName(msg.body.pair.name, &msg.body.pair.nameLen, "Deck", 4U);
        msgs.push_back(msg);
    }
    {
        vmxDeckMessage_t msg{};
        msg.header.msgType         = VMXDECK_MSG_AUTH_RESULT;
        msg.body.authResult.status = VMXDECK_STATUS_OK;
        std::memset(msg.body.authResult.token, 0xA5U, VMXDECK_TOKEN_SIZE);
        msgs.push_back(msg);
    }

    return msgs;
}

std::vector<vmxDeckMessage_t>
makeStateAndCommandMessages()
{
    std::vector<vmxDeckMessage_t> msgs;

    {
        vmxDeckMessage_t msg{};
        msg.header.msgType                = VMXDECK_MSG_DEVICE_ADDED;
        msg.body.deviceAdded.deviceHandle = 1U;
        msg.body.deviceAdded.state        = VMXDECK_DEVICE_STATE_ACTIVE;
        msg.body.deviceAdded.bIsDefault   = 1U;
        msg.body.deviceAdded.volume       = VMXDECK_UQ1_15_ONE;
        msg.body.deviceAdded.bIsMuted     = 0U;
        vmxDeckCopyName(
            msg.body.deviceAdded.name, &msg.body.deviceAdded.nameLen, "Spk", 3U
        );
        msgs.push_back(msg);
    }
    {
        vmxDeckMessage_t msg{};
        msg.header.msgType                  = VMXDECK_MSG_DEVICE_REMOVED;
        msg.body.deviceRemoved.deviceHandle = 1U;
        msgs.push_back(msg);
    }
    {
        vmxDeckMessage_t msg{};
        msg.header.msgType                  = VMXDECK_MSG_DEVICE_UPDATED;
        msg.body.deviceUpdated.deviceHandle = 1U;
        msg.body.deviceUpdated.fieldMask    = VMXDECK_DEV_FIELD_ALL_VALID;
        msg.body.deviceUpdated.state        = VMXDECK_DEVICE_STATE_DISABLED;
        msg.body.deviceUpdated.bIsDefault   = 1U;
        msg.body.deviceUpdated.volume       = 16384U;
        msg.body.deviceUpdated.bIsMuted     = 1U;
        vmxDeckCopyName(
            msg.body.deviceUpdated.name, &msg.body.deviceUpdated.nameLen, "DAC",
            3U
        );
        msgs.push_back(msg);
    }
    {
        vmxDeckMessage_t msg{};
        msg.header.msgType                      = VMXDECK_MSG_SESSION_ADDED;
        msg.body.sessionAdded.sessionHandle     = 10U;
        msg.body.sessionAdded.deviceHandle      = 1U;
        msg.body.sessionAdded.processId         = 4321U;
        msg.body.sessionAdded.state             = VMXDECK_SESSION_STATE_ACTIVE;
        msg.body.sessionAdded.controlCapability = VMXDECK_CONTROL_FULL;
        msg.body.sessionAdded.bIsSystemSounds   = 1U;
        msg.body.sessionAdded.volume            = 20000U;
        msg.body.sessionAdded.bIsMuted          = 0U;
        vmxDeckCopyName(
            msg.body.sessionAdded.name, &msg.body.sessionAdded.nameLen, "App",
            3U
        );
        msgs.push_back(msg);
    }
    {
        vmxDeckMessage_t msg{};
        msg.header.msgType                    = VMXDECK_MSG_SESSION_REMOVED;
        msg.body.sessionRemoved.sessionHandle = 10U;
        msgs.push_back(msg);
    }
    {
        vmxDeckMessage_t msg{};
        msg.header.msgType                    = VMXDECK_MSG_SESSION_UPDATED;
        msg.body.sessionUpdated.sessionHandle = 10U;
        msg.body.sessionUpdated.fieldMask     = VMXDECK_SESS_FIELD_ALL_VALID;
        msg.body.sessionUpdated.state         = VMXDECK_SESSION_STATE_EXPIRED;
        msg.body.sessionUpdated.controlCapability =
            VMXDECK_CONTROL_PENDING_AUTH;
        msg.body.sessionUpdated.volume   = 10000U;
        msg.body.sessionUpdated.bIsMuted = 1U;
        vmxDeckCopyName(
            msg.body.sessionUpdated.name, &msg.body.sessionUpdated.nameLen,
            "Music", 5U
        );
        msgs.push_back(msg);
    }
    {
        vmxDeckMessage_t msg{};
        msg.header.msgType                   = VMXDECK_MSG_PEAK_BATCH;
        msg.body.peakBatch.count             = 2U;
        msg.body.peakBatch.entries[0].kind   = VMXDECK_PEAK_TARGET_DEVICE;
        msg.body.peakBatch.entries[0].handle = 1U;
        msg.body.peakBatch.entries[0].peak   = 16384U;
        msg.body.peakBatch.entries[1].kind   = VMXDECK_PEAK_TARGET_SESSION;
        msg.body.peakBatch.entries[1].handle = 10U;
        msg.body.peakBatch.entries[1].peak   = VMXDECK_UQ1_15_ONE;
        msgs.push_back(msg);
    }
    constexpr std::array<uint8_t, 2U> kVolTypes = {
        static_cast<uint8_t>(VMXDECK_MSG_SET_DEVICE_VOLUME),
        static_cast<uint8_t>(VMXDECK_MSG_SET_SESSION_VOLUME),
    };
    for (const uint8_t msgType : kVolTypes)
    {
        vmxDeckMessage_t msg{};
        msg.header.msgType        = msgType;
        msg.body.setVolume.handle = 2U;
        msg.body.setVolume.volume = 32768U;
        msgs.push_back(msg);
    }
    constexpr std::array<uint8_t, 2U> kMuteTypes = {
        static_cast<uint8_t>(VMXDECK_MSG_SET_DEVICE_MUTE),
        static_cast<uint8_t>(VMXDECK_MSG_SET_SESSION_MUTE),
    };
    for (const uint8_t msgType : kMuteTypes)
    {
        vmxDeckMessage_t msg{};
        msg.header.msgType        = msgType;
        msg.body.setMute.handle   = 2U;
        msg.body.setMute.bIsMuted = 1U;
        msgs.push_back(msg);
    }
    {
        vmxDeckMessage_t msg{};
        msg.header.msgType              = VMXDECK_MSG_SET_PEAK_PERIOD;
        msg.body.setPeakPeriod.periodMs = 33U;
        msgs.push_back(msg);
    }

    return msgs;
}

void
expectEncodeFailsForShortCaps
(
    const vmxDeckMessage_t &msg
)
{
    const auto fullPkt = encodePacketToVector(msg);
    ASSERT_GT(fullPkt.size(), VMXDECK_HEADER_SIZE);

    std::array<uint8_t, VMXDECK_HEADER_SIZE + VMXDECK_MAX_PAYLOAD_SIZE> buf{};
    size_t outLen = 0U;

    for (size_t cap = VMXDECK_HEADER_SIZE; cap < fullPkt.size(); ++cap)
    {
        EXPECT_EQ(
            vmxDeckEncodePacket(&msg, buf.data(), cap, &outLen),
            VMXDECK_STATUS_ERR_BAD_PAYLOAD
        ) << "msgType="
          << static_cast<unsigned>(msg.header.msgType) << " cap=" << cap;
    }

    EXPECT_EQ(
        vmxDeckEncodePacket(&msg, buf.data(), fullPkt.size(), &outLen),
        VMXDECK_STATUS_OK
    );
    EXPECT_EQ(outLen, fullPkt.size());
}

void
expectDecodeFailsForTruncationsAndTrailing
(
    const vmxDeckMessage_t &msg
)
{
    const auto   fullPkt        = encodePacketToVector(msg);
    const size_t fullPayloadLen = fullPkt.size() - VMXDECK_HEADER_SIZE;
    const bool   bIsLongClientInfo =
        (msg.header.msgType == VMXDECK_MSG_CLIENT_INFO) &&
        msg.body.clientInfo.bHasBoardInfo;

    for (size_t truncPayload = 0U; truncPayload < fullPayloadLen;
         ++truncPayload)
    {
        std::vector<uint8_t> trunc(
            fullPkt.begin(),
            fullPkt.begin() +
                static_cast<std::ptrdiff_t>(VMXDECK_HEADER_SIZE + truncPayload)
        );
        trunc[4] = static_cast<uint8_t>(truncPayload & 0xFFU);
        trunc[5] = static_cast<uint8_t>((truncPayload >> 8U) & 0xFFU);

        vmxDeckMessage_t out{};
        const auto       status =
            vmxDeckDecodePacket(trunc.data(), trunc.size(), &out);
        if (bIsLongClientInfo && (truncPayload == 12U))
        {
            EXPECT_EQ(status, VMXDECK_STATUS_OK);
            EXPECT_FALSE(out.body.clientInfo.bHasBoardInfo);
        }
        else
        {
            EXPECT_EQ(status, VMXDECK_STATUS_ERR_BAD_PAYLOAD)
                << "msgType=" << static_cast<unsigned>(msg.header.msgType)
                << " truncPayload=" << truncPayload;
        }
    }

    if (fullPayloadLen < VMXDECK_MAX_PAYLOAD_SIZE)
    {
        auto extended = fullPkt;
        extended.push_back(0x00U);
        const size_t newPayloadLen = fullPayloadLen + 1U;
        extended[4] = static_cast<uint8_t>(newPayloadLen & 0xFFU);
        extended[5] = static_cast<uint8_t>((newPayloadLen >> 8U) & 0xFFU);

        vmxDeckMessage_t out{};
        EXPECT_EQ(
            vmxDeckDecodePacket(extended.data(), extended.size(), &out),
            VMXDECK_STATUS_ERR_BAD_PAYLOAD
        );
    }
}

void
verifyEncodeInvalidDeviceFields()
{
    std::array<uint8_t, VMXDECK_HEADER_SIZE + VMXDECK_MAX_PAYLOAD_SIZE> buf{};
    size_t len = 0U;

    vmxDeckMessage_t badDevAdd{};
    badDevAdd.header.msgType           = VMXDECK_MSG_DEVICE_ADDED;
    badDevAdd.body.deviceAdded.state   = VMXDECK_DEVICE_STATE_UNPLUGGED + 1U;
    badDevAdd.body.deviceAdded.nameLen = 0U;
    EXPECT_EQ(
        vmxDeckEncodePacket(&badDevAdd, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );

    badDevAdd.body.deviceAdded.state = VMXDECK_DEVICE_STATE_ACTIVE;
    badDevAdd.body.deviceAdded.nameLen =
        static_cast<uint8_t>(VMXDECK_MAX_NAME_LEN + 1U);
    EXPECT_EQ(
        vmxDeckEncodePacket(&badDevAdd, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );

    vmxDeckMessage_t devUpd{};
    devUpd.header.msgType                  = VMXDECK_MSG_DEVICE_UPDATED;
    devUpd.body.deviceUpdated.deviceHandle = 1U;
    devUpd.body.deviceUpdated.fieldMask    = 0x20U;
    EXPECT_EQ(
        vmxDeckEncodePacket(&devUpd, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );

    devUpd.body.deviceUpdated.fieldMask =
        static_cast<uint8_t>(VMXDECK_DEV_FIELD_VOLUME | 0x80U);
    EXPECT_EQ(
        vmxDeckEncodePacket(&devUpd, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );

    devUpd.body.deviceUpdated.fieldMask = VMXDECK_DEV_FIELD_STATE;
    devUpd.body.deviceUpdated.state     = VMXDECK_DEVICE_STATE_UNPLUGGED + 1U;
    EXPECT_EQ(
        vmxDeckEncodePacket(&devUpd, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );

    devUpd.body.deviceUpdated.fieldMask = VMXDECK_DEV_FIELD_NAME;
    devUpd.body.deviceUpdated.nameLen =
        static_cast<uint8_t>(VMXDECK_MAX_NAME_LEN + 1U);
    EXPECT_EQ(
        vmxDeckEncodePacket(&devUpd, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );

    // Unmasked invalid fields are ignored on encode.
    devUpd.body.deviceUpdated.fieldMask = VMXDECK_DEV_FIELD_VOLUME;
    devUpd.body.deviceUpdated.volume    = 1234U;
    EXPECT_EQ(
        vmxDeckEncodePacket(&devUpd, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_OK
    );
}

void
verifyEncodeInvalidSessionFields()
{
    std::array<uint8_t, VMXDECK_HEADER_SIZE + VMXDECK_MAX_PAYLOAD_SIZE> buf{};
    size_t len = 0U;

    vmxDeckMessage_t badSessAdd{};
    badSessAdd.header.msgType          = VMXDECK_MSG_SESSION_ADDED;
    badSessAdd.body.sessionAdded.state = VMXDECK_SESSION_STATE_EXPIRED + 1U;
    badSessAdd.body.sessionAdded.controlCapability = VMXDECK_CONTROL_FULL;
    EXPECT_EQ(
        vmxDeckEncodePacket(&badSessAdd, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );

    badSessAdd.body.sessionAdded.state = VMXDECK_SESSION_STATE_ACTIVE;
    badSessAdd.body.sessionAdded.controlCapability = VMXDECK_CONTROL_FULL + 1U;
    EXPECT_EQ(
        vmxDeckEncodePacket(&badSessAdd, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );

    badSessAdd.body.sessionAdded.controlCapability = VMXDECK_CONTROL_FULL;
    badSessAdd.body.sessionAdded.nameLen =
        static_cast<uint8_t>(VMXDECK_MAX_NAME_LEN + 1U);
    EXPECT_EQ(
        vmxDeckEncodePacket(&badSessAdd, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );

    vmxDeckMessage_t sessUpd{};
    sessUpd.header.msgType                    = VMXDECK_MSG_SESSION_UPDATED;
    sessUpd.body.sessionUpdated.sessionHandle = 1U;
    sessUpd.body.sessionUpdated.fieldMask     = 0U;
    EXPECT_EQ(
        vmxDeckEncodePacket(&sessUpd, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );

    sessUpd.body.sessionUpdated.fieldMask = 0x20U;
    EXPECT_EQ(
        vmxDeckEncodePacket(&sessUpd, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );

    sessUpd.body.sessionUpdated.fieldMask = VMXDECK_SESS_FIELD_STATE;
    sessUpd.body.sessionUpdated.state     = VMXDECK_SESSION_STATE_EXPIRED + 1U;
    EXPECT_EQ(
        vmxDeckEncodePacket(&sessUpd, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );

    sessUpd.body.sessionUpdated.fieldMask =
        VMXDECK_SESS_FIELD_CONTROL_CAPABILITY;
    sessUpd.body.sessionUpdated.controlCapability = VMXDECK_CONTROL_FULL + 1U;
    EXPECT_EQ(
        vmxDeckEncodePacket(&sessUpd, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );

    sessUpd.body.sessionUpdated.fieldMask = VMXDECK_SESS_FIELD_NAME;
    sessUpd.body.sessionUpdated.nameLen =
        static_cast<uint8_t>(VMXDECK_MAX_NAME_LEN + 1U);
    EXPECT_EQ(
        vmxDeckEncodePacket(&sessUpd, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );
}

void
verifyEncodeInvalidPairAndPeakFields()
{
    std::array<uint8_t, VMXDECK_HEADER_SIZE + VMXDECK_MAX_PAYLOAD_SIZE> buf{};
    size_t len = 0U;

    vmxDeckMessage_t badPair{};
    badPair.header.msgType    = VMXDECK_MSG_PAIR;
    badPair.body.pair.nameLen = static_cast<uint8_t>(VMXDECK_MAX_NAME_LEN + 1U);
    EXPECT_EQ(
        vmxDeckEncodePacket(&badPair, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );

    badPair.header.msgType = VMXDECK_MSG_PAIR_REQUEST;
    EXPECT_EQ(
        vmxDeckEncodePacket(&badPair, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );

    vmxDeckMessage_t badPeak{};
    badPeak.header.msgType = VMXDECK_MSG_PEAK_BATCH;
    badPeak.body.peakBatch.count =
        static_cast<uint8_t>(VMXDECK_MAX_PEAK_BATCH_ENTRIES + 1U);
    EXPECT_EQ(
        vmxDeckEncodePacket(&badPeak, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );

    badPeak.body.peakBatch.count           = 1U;
    badPeak.body.peakBatch.entries[0].kind = VMXDECK_PEAK_TARGET_SESSION + 1U;
    badPeak.body.peakBatch.entries[0].peak = 0U;
    EXPECT_EQ(
        vmxDeckEncodePacket(&badPeak, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );
}

void
expectMutatedByteRejected
(
    const vmxDeckMessage_t &validMsg,
    size_t                  packetOffset,
    uint8_t                 badValue
)
{
    auto pkt = encodePacketToVector(validMsg);
    ASSERT_LT(packetOffset, pkt.size());
    pkt[packetOffset] = badValue;

    vmxDeckMessage_t out{};
    EXPECT_EQ(
        vmxDeckDecodePacket(pkt.data(), pkt.size(), &out),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );
}

void
verifyDecodeInvalidDeviceFields()
{
    vmxDeckMessage_t devAdd{};
    devAdd.header.msgType                = VMXDECK_MSG_DEVICE_ADDED;
    devAdd.body.deviceAdded.deviceHandle = 1U;
    devAdd.body.deviceAdded.state        = VMXDECK_DEVICE_STATE_ACTIVE;
    vmxDeckCopyName(
        devAdd.body.deviceAdded.name, &devAdd.body.deviceAdded.nameLen, "A", 1U
    );

    expectMutatedByteRejected(devAdd, 8U, VMXDECK_DEVICE_STATE_UNPLUGGED + 1U);
    expectMutatedByteRejected(devAdd, 9U, 2U);
    expectMutatedByteRejected(devAdd, 12U, 2U);
    expectMutatedByteRejected(
        devAdd, 13U, static_cast<uint8_t>(VMXDECK_MAX_NAME_LEN + 1U)
    );

    // DEVICE_UPDATED: empty mask and unknown mask bits
    vmxDeckMessage_t devUpd{};
    devUpd.header.msgType                  = VMXDECK_MSG_DEVICE_UPDATED;
    devUpd.body.deviceUpdated.deviceHandle = 1U;
    devUpd.body.deviceUpdated.fieldMask    = VMXDECK_DEV_FIELD_MUTE;
    expectMutatedByteRejected(devUpd, 8U, 0U);
    expectMutatedByteRejected(devUpd, 8U, 0x20U);
    expectMutatedByteRejected(devUpd, 9U, 2U);

    devUpd.body.deviceUpdated.fieldMask = VMXDECK_DEV_FIELD_STATE;
    devUpd.body.deviceUpdated.state     = VMXDECK_DEVICE_STATE_ACTIVE;
    expectMutatedByteRejected(devUpd, 9U, VMXDECK_DEVICE_STATE_UNPLUGGED + 1U);

    devUpd.body.deviceUpdated.fieldMask  = VMXDECK_DEV_FIELD_DEFAULT;
    devUpd.body.deviceUpdated.bIsDefault = 1U;
    expectMutatedByteRejected(devUpd, 9U, 2U);

    devUpd.body.deviceUpdated.fieldMask = VMXDECK_DEV_FIELD_NAME;
    vmxDeckCopyName(
        devUpd.body.deviceUpdated.name, &devUpd.body.deviceUpdated.nameLen, "A",
        1U
    );
    expectMutatedByteRejected(
        devUpd, 9U, static_cast<uint8_t>(VMXDECK_MAX_NAME_LEN + 1U)
    );
}

void
verifyDecodeInvalidSessionFields()
{
    vmxDeckMessage_t sessAdd{};
    sessAdd.header.msgType                      = VMXDECK_MSG_SESSION_ADDED;
    sessAdd.body.sessionAdded.sessionHandle     = 2U;
    sessAdd.body.sessionAdded.deviceHandle      = 1U;
    sessAdd.body.sessionAdded.state             = VMXDECK_SESSION_STATE_ACTIVE;
    sessAdd.body.sessionAdded.controlCapability = VMXDECK_CONTROL_FULL;
    vmxDeckCopyName(
        sessAdd.body.sessionAdded.name, &sessAdd.body.sessionAdded.nameLen, "A",
        1U
    );

    expectMutatedByteRejected(sessAdd, 14U, VMXDECK_SESSION_STATE_EXPIRED + 1U);
    expectMutatedByteRejected(sessAdd, 15U, VMXDECK_CONTROL_FULL + 1U);
    expectMutatedByteRejected(sessAdd, 16U, 2U);
    expectMutatedByteRejected(sessAdd, 19U, 2U);
    expectMutatedByteRejected(
        sessAdd, 20U, static_cast<uint8_t>(VMXDECK_MAX_NAME_LEN + 1U)
    );

    // SESSION_UPDATED: empty mask, unknown mask bit, invalid fields
    vmxDeckMessage_t sessUpd{};
    sessUpd.header.msgType                    = VMXDECK_MSG_SESSION_UPDATED;
    sessUpd.body.sessionUpdated.sessionHandle = 2U;
    sessUpd.body.sessionUpdated.fieldMask     = VMXDECK_SESS_FIELD_MUTE;
    expectMutatedByteRejected(sessUpd, 8U, 0U);
    expectMutatedByteRejected(sessUpd, 8U, 0x20U);
    expectMutatedByteRejected(sessUpd, 9U, 2U);

    sessUpd.body.sessionUpdated.fieldMask = VMXDECK_SESS_FIELD_STATE;
    sessUpd.body.sessionUpdated.state     = VMXDECK_SESSION_STATE_ACTIVE;
    expectMutatedByteRejected(sessUpd, 9U, VMXDECK_SESSION_STATE_EXPIRED + 1U);

    sessUpd.body.sessionUpdated.fieldMask =
        VMXDECK_SESS_FIELD_CONTROL_CAPABILITY;
    sessUpd.body.sessionUpdated.controlCapability = VMXDECK_CONTROL_FULL;
    expectMutatedByteRejected(sessUpd, 9U, VMXDECK_CONTROL_FULL + 1U);

    sessUpd.body.sessionUpdated.fieldMask = VMXDECK_SESS_FIELD_NAME;
    vmxDeckCopyName(
        sessUpd.body.sessionUpdated.name, &sessUpd.body.sessionUpdated.nameLen,
        "A", 1U
    );
    expectMutatedByteRejected(
        sessUpd, 9U, static_cast<uint8_t>(VMXDECK_MAX_NAME_LEN + 1U)
    );
}

void
verifyDecodeInvalidMiscFields()
{
    vmxDeckMessage_t peak{};
    peak.header.msgType                 = VMXDECK_MSG_PEAK_BATCH;
    peak.body.peakBatch.count           = 1U;
    peak.body.peakBatch.entries[0].kind = VMXDECK_PEAK_TARGET_DEVICE;
    expectMutatedByteRejected(
        peak, 6U, static_cast<uint8_t>(VMXDECK_MAX_PEAK_BATCH_ENTRIES + 1U)
    );
    expectMutatedByteRejected(peak, 7U, VMXDECK_PEAK_TARGET_SESSION + 1U);

    vmxDeckMessage_t pair{};
    pair.header.msgType = VMXDECK_MSG_PAIR;
    vmxDeckCopyName(pair.body.pair.name, &pair.body.pair.nameLen, "A", 1U);
    expectMutatedByteRejected(
        pair, 10U, static_cast<uint8_t>(VMXDECK_MAX_NAME_LEN + 1U)
    );

    vmxDeckMessage_t pairReq{};
    pairReq.header.msgType = VMXDECK_MSG_PAIR_REQUEST;
    vmxDeckCopyName(
        pairReq.body.pair.name, &pairReq.body.pair.nameLen, "A", 1U
    );
    expectMutatedByteRejected(
        pairReq, 6U, static_cast<uint8_t>(VMXDECK_MAX_NAME_LEN + 1U)
    );

    constexpr std::array<uint8_t, 2U> kMuteTypes = {
        static_cast<uint8_t>(VMXDECK_MSG_SET_DEVICE_MUTE),
        static_cast<uint8_t>(VMXDECK_MSG_SET_SESSION_MUTE),
    };
    for (const uint8_t msgType : kMuteTypes)
    {
        vmxDeckMessage_t mute{};
        mute.header.msgType        = msgType;
        mute.body.setMute.handle   = 1U;
        mute.body.setMute.bIsMuted = 1U;
        expectMutatedByteRejected(mute, 8U, 2U);
    }
}

void
verifySingleFieldMaskRoundTrips()
{
    constexpr std::array<uint8_t, 5U> kDevBits = {
        VMXDECK_DEV_FIELD_NAME,    VMXDECK_DEV_FIELD_STATE,
        VMXDECK_DEV_FIELD_DEFAULT, VMXDECK_DEV_FIELD_VOLUME,
        VMXDECK_DEV_FIELD_MUTE,
    };
    for (const uint8_t bit : kDevBits)
    {
        vmxDeckMessage_t tx{};
        tx.header.msgType                  = VMXDECK_MSG_DEVICE_UPDATED;
        tx.body.deviceUpdated.deviceHandle = 7U;
        tx.body.deviceUpdated.fieldMask    = bit;
        tx.body.deviceUpdated.state        = VMXDECK_DEVICE_STATE_DISABLED;
        tx.body.deviceUpdated.bIsDefault   = 1U;
        tx.body.deviceUpdated.volume       = 11111U;
        tx.body.deviceUpdated.bIsMuted     = 1U;
        vmxDeckCopyName(
            tx.body.deviceUpdated.name, &tx.body.deviceUpdated.nameLen, "Dev",
            3U
        );
        const auto rx = roundTripViaFrame(tx);
        EXPECT_EQ(rx.body.deviceUpdated.fieldMask, bit);
    }

    constexpr std::array<uint8_t, 5U> kSessBits = {
        VMXDECK_SESS_FIELD_NAME,
        VMXDECK_SESS_FIELD_STATE,
        VMXDECK_SESS_FIELD_CONTROL_CAPABILITY,
        VMXDECK_SESS_FIELD_VOLUME,
        VMXDECK_SESS_FIELD_MUTE,
    };
    for (const uint8_t bit : kSessBits)
    {
        vmxDeckMessage_t tx{};
        tx.header.msgType                    = VMXDECK_MSG_SESSION_UPDATED;
        tx.body.sessionUpdated.sessionHandle = 8U;
        tx.body.sessionUpdated.fieldMask     = bit;
        tx.body.sessionUpdated.state         = VMXDECK_SESSION_STATE_INACTIVE;
        tx.body.sessionUpdated.controlCapability = VMXDECK_CONTROL_FULL;
        tx.body.sessionUpdated.volume            = 22222U;
        tx.body.sessionUpdated.bIsMuted          = 1U;
        vmxDeckCopyName(
            tx.body.sessionUpdated.name, &tx.body.sessionUpdated.nameLen,
            "Sess", 4U
        );
        const auto rx = roundTripViaFrame(tx);
        EXPECT_EQ(rx.body.sessionUpdated.fieldMask, bit);
    }
}

} // namespace

/* ==== Tests =============================================================== */

TEST(
    CodecTest,
    Uq1_15ConversionsAndClamping
)
{
    verifyUq115Clamping();
    verifyUq115FloatRoundTrip();
}

TEST(
    CodecTest,
    CopyNameUtf8SafeTruncation
)
{
    char    dst[VMXDECK_MAX_NAME_LEN + 1U]{};
    uint8_t len = 0U;

    // 63 ASCII bytes + 3-byte UTF-8 euro sign (0xE2 0x82 0xAC) -> truncate at 63
    std::string input(63U, 'A');
    input.push_back(static_cast<char>(0xE2U));
    input.push_back(static_cast<char>(0x82U));
    input.push_back(static_cast<char>(0xACU));

    vmxDeckCopyName(dst, &len, input.data(), input.size());
    EXPECT_EQ(len, 63U);
    EXPECT_EQ(std::string(dst), std::string(63U, 'A'));
}

TEST(
    CodecTest,
    LinkControlMessagesRoundTrip
)
{
    verifyHelloMessagesRoundTrip();
    verifyPingAndEmptyControlRoundTrip();
    verifySnapshotAndAckRoundTrip();
}

TEST(
    CodecTest,
    DeviceMessagesRoundTrip
)
{
    {
        vmxDeckMessage_t tx{};
        tx.header.msgType                = VMXDECK_MSG_DEVICE_ADDED;
        tx.header.seq                    = 10U;
        tx.body.deviceAdded.deviceHandle = 1U;
        tx.body.deviceAdded.state        = VMXDECK_DEVICE_STATE_ACTIVE;
        tx.body.deviceAdded.bIsDefault   = 1U;
        tx.body.deviceAdded.volume       = vmxDeckUq115FromFloat(0.75F);
        tx.body.deviceAdded.bIsMuted     = 0U;
        const std::string name           = "MacBook Pro Speakers";
        vmxDeckCopyName(
            tx.body.deviceAdded.name, &tx.body.deviceAdded.nameLen, name.data(),
            name.size()
        );

        const auto rx = roundTripViaFrame(tx);
        EXPECT_EQ(rx.body.deviceAdded.deviceHandle, 1U);
        EXPECT_EQ(rx.body.deviceAdded.state, VMXDECK_DEVICE_STATE_ACTIVE);
        EXPECT_EQ(rx.body.deviceAdded.bIsDefault, 1U);
        EXPECT_EQ(rx.body.deviceAdded.volume, vmxDeckUq115FromFloat(0.75F));
        EXPECT_EQ(rx.body.deviceAdded.bIsMuted, 0U);
        EXPECT_EQ(std::string(rx.body.deviceAdded.name), name);
    }

    {
        vmxDeckMessage_t tx{};
        tx.header.msgType                  = VMXDECK_MSG_DEVICE_REMOVED;
        tx.body.deviceRemoved.deviceHandle = 42U;
        const auto rx                      = roundTripViaFrame(tx);
        EXPECT_EQ(rx.body.deviceRemoved.deviceHandle, 42U);
    }

    // Partial field mask update (only volume + mute)
    {
        vmxDeckMessage_t tx{};
        tx.header.msgType                  = VMXDECK_MSG_DEVICE_UPDATED;
        tx.body.deviceUpdated.deviceHandle = 5U;
        tx.body.deviceUpdated.fieldMask    = static_cast<uint8_t>(
            VMXDECK_DEV_FIELD_VOLUME | VMXDECK_DEV_FIELD_MUTE
        );
        tx.body.deviceUpdated.volume   = VMXDECK_UQ1_15_ONE;
        tx.body.deviceUpdated.bIsMuted = 1U;

        const auto rx = roundTripViaFrame(tx);
        EXPECT_EQ(rx.body.deviceUpdated.deviceHandle, 5U);
        EXPECT_EQ(
            rx.body.deviceUpdated.fieldMask,
            static_cast<uint8_t>(
                VMXDECK_DEV_FIELD_VOLUME | VMXDECK_DEV_FIELD_MUTE
            )
        );
        EXPECT_EQ(rx.body.deviceUpdated.volume, VMXDECK_UQ1_15_ONE);
        EXPECT_EQ(rx.body.deviceUpdated.bIsMuted, 1U);
        // Compact payloadLen: 2 (handle) + 1 (mask) + 2 (vol) + 1 (mute) = 6
        EXPECT_EQ(rx.header.payloadLen, 6U);
    }

    // All device fields updated
    {
        vmxDeckMessage_t tx{};
        tx.header.msgType                  = VMXDECK_MSG_DEVICE_UPDATED;
        tx.body.deviceUpdated.deviceHandle = 6U;
        tx.body.deviceUpdated.fieldMask    = VMXDECK_DEV_FIELD_ALL_VALID;
        tx.body.deviceUpdated.state        = VMXDECK_DEVICE_STATE_UNPLUGGED;
        tx.body.deviceUpdated.bIsDefault   = 0U;
        tx.body.deviceUpdated.volume       = 12345U;
        tx.body.deviceUpdated.bIsMuted     = 1U;
        const std::string name             = "USB DAC";
        vmxDeckCopyName(
            tx.body.deviceUpdated.name, &tx.body.deviceUpdated.nameLen,
            name.data(), name.size()
        );

        const auto rx = roundTripViaFrame(tx);
        EXPECT_EQ(rx.body.deviceUpdated.state, VMXDECK_DEVICE_STATE_UNPLUGGED);
        EXPECT_EQ(rx.body.deviceUpdated.bIsDefault, 0U);
        EXPECT_EQ(rx.body.deviceUpdated.volume, 12345U);
        EXPECT_EQ(rx.body.deviceUpdated.bIsMuted, 1U);
        EXPECT_EQ(std::string(rx.body.deviceUpdated.name), name);
    }
}

TEST(
    CodecTest,
    SessionMessagesRoundTrip
)
{
    {
        vmxDeckMessage_t tx{};
        tx.header.msgType                      = VMXDECK_MSG_SESSION_ADDED;
        tx.body.sessionAdded.sessionHandle     = 100U;
        tx.body.sessionAdded.deviceHandle      = 1U;
        tx.body.sessionAdded.processId         = 98765U;
        tx.body.sessionAdded.state             = VMXDECK_SESSION_STATE_ACTIVE;
        tx.body.sessionAdded.controlCapability = VMXDECK_CONTROL_PENDING_AUTH;
        tx.body.sessionAdded.bIsSystemSounds   = 0U;
        tx.body.sessionAdded.volume            = vmxDeckUq115FromFloat(0.42F);
        tx.body.sessionAdded.bIsMuted          = 1U;
        const std::string name                 = "Spotify";
        vmxDeckCopyName(
            tx.body.sessionAdded.name, &tx.body.sessionAdded.nameLen,
            name.data(), name.size()
        );

        const auto rx = roundTripViaFrame(tx);
        EXPECT_EQ(rx.body.sessionAdded.sessionHandle, 100U);
        EXPECT_EQ(rx.body.sessionAdded.deviceHandle, 1U);
        EXPECT_EQ(rx.body.sessionAdded.processId, 98765U);
        EXPECT_EQ(rx.body.sessionAdded.state, VMXDECK_SESSION_STATE_ACTIVE);
        EXPECT_EQ(
            rx.body.sessionAdded.controlCapability, VMXDECK_CONTROL_PENDING_AUTH
        );
        EXPECT_EQ(rx.body.sessionAdded.bIsSystemSounds, 0U);
        EXPECT_EQ(rx.body.sessionAdded.volume, vmxDeckUq115FromFloat(0.42F));
        EXPECT_EQ(rx.body.sessionAdded.bIsMuted, 1U);
        EXPECT_EQ(std::string(rx.body.sessionAdded.name), name);
    }

    {
        vmxDeckMessage_t tx{};
        tx.header.msgType                    = VMXDECK_MSG_SESSION_REMOVED;
        tx.body.sessionRemoved.sessionHandle = 100U;
        const auto rx                        = roundTripViaFrame(tx);
        EXPECT_EQ(rx.body.sessionRemoved.sessionHandle, 100U);
    }

    {
        vmxDeckMessage_t tx{};
        tx.header.msgType                    = VMXDECK_MSG_SESSION_UPDATED;
        tx.body.sessionUpdated.sessionHandle = 100U;
        tx.body.sessionUpdated.fieldMask     = static_cast<uint8_t>(
            VMXDECK_SESS_FIELD_CONTROL_CAPABILITY | VMXDECK_SESS_FIELD_STATE
        );
        tx.body.sessionUpdated.state = VMXDECK_SESSION_STATE_INACTIVE;
        tx.body.sessionUpdated.controlCapability = VMXDECK_CONTROL_FULL;

        const auto rx = roundTripViaFrame(tx);
        EXPECT_EQ(rx.body.sessionUpdated.sessionHandle, 100U);
        EXPECT_EQ(
            rx.body.sessionUpdated.fieldMask,
            static_cast<uint8_t>(
                VMXDECK_SESS_FIELD_CONTROL_CAPABILITY | VMXDECK_SESS_FIELD_STATE
            )
        );
        EXPECT_EQ(rx.body.sessionUpdated.state, VMXDECK_SESSION_STATE_INACTIVE);
        EXPECT_EQ(
            rx.body.sessionUpdated.controlCapability, VMXDECK_CONTROL_FULL
        );
    }
}

TEST(
    CodecTest,
    PeakBatchMaxEntriesRoundTrip
)
{
    vmxDeckMessage_t tx{};
    tx.header.msgType = VMXDECK_MSG_PEAK_BATCH;
    tx.body.peakBatch.count =
        static_cast<uint8_t>(VMXDECK_MAX_PEAK_BATCH_ENTRIES);

    for (size_t i = 0U; i < VMXDECK_MAX_PEAK_BATCH_ENTRIES; ++i)
    {
        tx.body.peakBatch.entries[i].kind   = static_cast<uint8_t>(i % 2U);
        tx.body.peakBatch.entries[i].handle = static_cast<uint16_t>(i + 1U);
        tx.body.peakBatch.entries[i].peak =
            static_cast<vmxDeckUq115_t>((i * 655U) % (VMXDECK_UQ1_15_ONE + 1U));
    }

    const auto rx = roundTripViaFrame(tx);
    ASSERT_EQ(rx.body.peakBatch.count, VMXDECK_MAX_PEAK_BATCH_ENTRIES);
    for (size_t i = 0U; i < VMXDECK_MAX_PEAK_BATCH_ENTRIES; ++i)
    {
        EXPECT_EQ(
            rx.body.peakBatch.entries[i].kind, tx.body.peakBatch.entries[i].kind
        );
        EXPECT_EQ(
            rx.body.peakBatch.entries[i].handle,
            tx.body.peakBatch.entries[i].handle
        );
        EXPECT_EQ(
            rx.body.peakBatch.entries[i].peak, tx.body.peakBatch.entries[i].peak
        );
    }
}

TEST(
    CodecTest,
    ClientCommandsRoundTrip
)
{
    verifyVolumeCommandsRoundTrip();
    verifyMuteAndPeakCommandsRoundTrip();
}

TEST(
    CodecTest,
    RejectsInvalidPackets
)
{
    std::array<uint8_t, VMXDECK_HEADER_SIZE + VMXDECK_MAX_PAYLOAD_SIZE> buf{};
    size_t           len = 0U;
    vmxDeckMessage_t out{};

    // Version mismatch
    vmxDeckMessage_t badVer{};
    badVer.header.version = 99U;
    badVer.header.msgType = VMXDECK_MSG_REQUEST_SNAPSHOT;
    ASSERT_EQ(
        vmxDeckEncodePacket(&badVer, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_OK
    );
    EXPECT_EQ(
        vmxDeckDecodePacket(buf.data(), len, &out),
        VMXDECK_STATUS_ERR_VERSION_MISMATCH
    );

    // Unknown message type on encode & decode
    vmxDeckMessage_t unknown{};
    unknown.header.msgType = 0xFEU;
    EXPECT_EQ(
        vmxDeckEncodePacket(&unknown, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_ERR_UNKNOWN_MSG
    );

    const std::array<uint8_t, 6U> unknownRaw = {
        VMXDECK_PROTOCOL_VERSION, 0xFEU, 0U, 0U, 0U, 0U,
    };
    EXPECT_EQ(
        vmxDeckDecodePacket(unknownRaw.data(), unknownRaw.size(), &out),
        VMXDECK_STATUS_ERR_UNKNOWN_MSG
    );

    // Peaks end at 1.0 (0x8000)
    vmxDeckMessage_t badPeak{};
    badPeak.header.msgType                 = VMXDECK_MSG_PEAK_BATCH;
    badPeak.body.peakBatch.count           = 1U;
    badPeak.body.peakBatch.entries[0].peak = VMXDECK_UQ1_15_ONE + 1U;
    EXPECT_EQ(
        vmxDeckEncodePacket(&badPeak, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );
    const std::array<uint8_t, 12U> badPeakRaw = {
        VMXDECK_PROTOCOL_VERSION,
        VMXDECK_MSG_PEAK_BATCH,
        0U,
        0U,
        6U,
        0U,
        1U,
        0U,
        1U,
        0U,
        0x01U,
        0x80U, // 0x8001 > 0x8000
    };
    EXPECT_EQ(
        vmxDeckDecodePacket(badPeakRaw.data(), badPeakRaw.size(), &out),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );

    // Volumes don't
    vmxDeckMessage_t loud{};
    loud.header.msgType        = VMXDECK_MSG_SET_DEVICE_VOLUME;
    loud.body.setVolume.handle = 1U;
    loud.body.setVolume.volume = 0xFFFFU;
    ASSERT_EQ(
        vmxDeckEncodePacket(&loud, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_OK
    );
    ASSERT_EQ(vmxDeckDecodePacket(buf.data(), len, &out), VMXDECK_STATUS_OK);
    EXPECT_EQ(out.body.setVolume.volume, 0xFFFFU);

    // Empty fieldMask rejected for DEVICE_UPDATED
    vmxDeckMessage_t emptyMask{};
    emptyMask.header.msgType                  = VMXDECK_MSG_DEVICE_UPDATED;
    emptyMask.body.deviceUpdated.deviceHandle = 1U;
    emptyMask.body.deviceUpdated.fieldMask    = 0U;
    EXPECT_EQ(
        vmxDeckEncodePacket(&emptyMask, buf.data(), buf.size(), &len),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );

    // Trailing garbage byte rejected
    const std::array<uint8_t, 7U> trailingByte = {
        VMXDECK_PROTOCOL_VERSION,
        VMXDECK_MSG_REQUEST_SNAPSHOT,
        0U,
        0U,
        1U,
        0U,
        0xFFU,
    };
    EXPECT_EQ(
        vmxDeckDecodePacket(trailingByte.data(), trailingByte.size(), &out),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );
}

TEST(
    CodecTest,
    AuthMessagesRoundTrip
)
{
    {
        vmxDeckMessage_t tx{};
        tx.header.msgType = VMXDECK_MSG_AUTH;
        for (size_t i = 0U; i < VMXDECK_TOKEN_SIZE; ++i)
        {
            tx.body.auth.token[i] = static_cast<uint8_t>(i * 7U);
        }
        const auto rx = roundTripViaFrame(tx);
        EXPECT_EQ(rx.header.msgType, VMXDECK_MSG_AUTH);
        EXPECT_EQ(
            std::memcmp(
                rx.body.auth.token, tx.body.auth.token, VMXDECK_TOKEN_SIZE
            ),
            0
        );
    }
    {
        vmxDeckMessage_t tx{};
        tx.header.msgType = VMXDECK_MSG_PAIR;
        tx.body.pair.code = 42917U;
        vmxDeckCopyName(
            tx.body.pair.name, &tx.body.pair.nameLen, "iPhone · Safari", 16U
        );
        const auto rx = roundTripViaFrame(tx);
        EXPECT_EQ(rx.header.msgType, VMXDECK_MSG_PAIR);
        EXPECT_EQ(rx.body.pair.code, 42917U);
        EXPECT_EQ(rx.body.pair.nameLen, tx.body.pair.nameLen);
        EXPECT_STREQ(rx.body.pair.name, "iPhone · Safari");
    }
    {
        vmxDeckMessage_t tx{};
        tx.header.msgType = VMXDECK_MSG_PAIR_REQUEST;
        tx.body.pair.code = 7U; // not sent
        vmxDeckCopyName(
            tx.body.pair.name, &tx.body.pair.nameLen, "iPad · Safari", 14U
        );
        const auto rx = roundTripViaFrame(tx);
        EXPECT_EQ(rx.header.msgType, VMXDECK_MSG_PAIR_REQUEST);
        EXPECT_EQ(rx.body.pair.code, 0U);
        EXPECT_STREQ(rx.body.pair.name, "iPad · Safari");
    }
    {
        vmxDeckMessage_t tx{};
        tx.header.msgType           = VMXDECK_MSG_AUTH_RESULT;
        tx.body.authResult.status   = VMXDECK_STATUS_ERR_UNAUTHORIZED;
        tx.body.authResult.token[0] = 0xA5U;
        tx.body.authResult.token[VMXDECK_TOKEN_SIZE - 1U] = 0x5AU;
        const auto rx = roundTripViaFrame(tx);
        EXPECT_EQ(rx.header.msgType, VMXDECK_MSG_AUTH_RESULT);
        EXPECT_EQ(rx.body.authResult.status, VMXDECK_STATUS_ERR_UNAUTHORIZED);
        EXPECT_EQ(rx.body.authResult.token[0], 0xA5U);
        EXPECT_EQ(rx.body.authResult.token[VMXDECK_TOKEN_SIZE - 1U], 0x5AU);
    }
}

TEST(
    CodecTest,
    UsbIdentityStringsAreNonEmpty
)
{
    static_assert(sizeof(VMXDECK_USB_MANUFACTURER_STR) > 1U);
    static_assert(sizeof(VMXDECK_USB_PRODUCT_STR) > 1U);
    static_assert(sizeof(VMXDECK_USB_SERIAL_PREFIX_STR) > 1U);
    EXPECT_STREQ(VMXDECK_USB_SERIAL_PREFIX_STR, "VXD-");
}

TEST(
    CodecTest,
    Uq1_15DirectClampAndVolumeEdgeCases
)
{
    EXPECT_EQ(vmxDeckUq115Clamp(VMXDECK_UQ1_15_ZERO), VMXDECK_UQ1_15_ZERO);
    EXPECT_EQ(vmxDeckUq115Clamp(16384U), static_cast<vmxDeckUq115_t>(16384U));
    EXPECT_EQ(vmxDeckUq115Clamp(VMXDECK_UQ1_15_ONE), VMXDECK_UQ1_15_ONE);
    EXPECT_EQ(
        vmxDeckUq115Clamp(static_cast<vmxDeckUq115_t>(VMXDECK_UQ1_15_ONE + 1U)),
        VMXDECK_UQ1_15_ONE
    );
    EXPECT_EQ(vmxDeckUq115Clamp(0xFFFFU), VMXDECK_UQ1_15_ONE);

    EXPECT_EQ(
        vmxDeckUq115FromFloat(std::nextafter(1.0F, 0.0F)), VMXDECK_UQ1_15_ONE
    );
    EXPECT_EQ(vmxDeckUq115FromFloat(-0.0F), VMXDECK_UQ1_15_ZERO);
    EXPECT_EQ(
        vmxDeckUq115FromFloat(std::nextafter(0.0F, 1.0F)), VMXDECK_UQ1_15_ZERO
    );

    EXPECT_EQ(vmxDeckVolumeFromFloat(0.0F), VMXDECK_UQ1_15_ZERO);
    EXPECT_EQ(vmxDeckVolumeFromFloat(-0.0F), VMXDECK_UQ1_15_ZERO);
    EXPECT_EQ(
        vmxDeckVolumeFromFloat(-std::numeric_limits<float>::infinity()),
        VMXDECK_UQ1_15_ZERO
    );
    EXPECT_EQ(
        vmxDeckVolumeFromFloat(std::numeric_limits<float>::infinity()), 0xFFFFU
    );
    EXPECT_EQ(vmxDeckVolumeFromFloat(2.0F), 0xFFFFU);
    EXPECT_EQ(vmxDeckVolumeFromFloat(65534.0F / 32768.0F), 0xFFFEU);
    EXPECT_FLOAT_EQ(vmxDeckVolumeToFloat(VMXDECK_UQ1_15_ZERO), 0.0F);
    EXPECT_FLOAT_EQ(vmxDeckVolumeToFloat(VMXDECK_UQ1_15_ONE), 1.0F);
}

TEST(
    CodecTest,
    CopyNameEdgeCasesAndNullHandling
)
{
    char    dst[VMXDECK_MAX_NAME_LEN + 1U]{};
    uint8_t len = 99U;

    // NULL destination or length pointers are no-ops.
    vmxDeckCopyName(nullptr, &len, "abc", 3U);
    EXPECT_EQ(len, 99U);

    dst[0] = 'X';
    dst[1] = '\0';
    vmxDeckCopyName(dst, nullptr, "abc", 3U);
    EXPECT_EQ(dst[0], 'X');

    // NULL source or zero length writes empty NUL-terminated string.
    vmxDeckCopyName(dst, &len, nullptr, 0U);
    EXPECT_EQ(len, 0U);
    EXPECT_EQ(dst[0], '\0');

    len    = 55U;
    dst[0] = 'Y';
    vmxDeckCopyName(dst, &len, nullptr, 10U);
    EXPECT_EQ(len, 0U);
    EXPECT_EQ(dst[0], '\0');

    len    = 55U;
    dst[0] = 'Z';
    vmxDeckCopyName(dst, &len, "non-empty", 0U);
    EXPECT_EQ(len, 0U);
    EXPECT_EQ(dst[0], '\0');

    // Exact max length fits without truncation.
    const std::string exactMax(VMXDECK_MAX_NAME_LEN, 'A');
    vmxDeckCopyName(dst, &len, exactMax.data(), exactMax.size());
    EXPECT_EQ(len, VMXDECK_MAX_NAME_LEN);
    EXPECT_EQ(std::string(dst), exactMax);

    // Over max length with ASCII at cut boundary truncates cleanly at max.
    const std::string overAscii(VMXDECK_MAX_NAME_LEN + 5U, 'B');
    vmxDeckCopyName(dst, &len, overAscii.data(), overAscii.size());
    EXPECT_EQ(len, VMXDECK_MAX_NAME_LEN);
    EXPECT_EQ(std::string(dst), std::string(VMXDECK_MAX_NAME_LEN, 'B'));

    // Over max length of UTF-8 continuation bytes backs up all the way to 0.
    const std::string allContinuations(
        VMXDECK_MAX_NAME_LEN + 1U, static_cast<char>(0x80U)
    );
    vmxDeckCopyName(
        dst, &len, allContinuations.data(), allContinuations.size()
    );
    EXPECT_EQ(len, 0U);
    EXPECT_EQ(dst[0], '\0');
}

TEST(
    CodecTest,
    EncodePacketRejectsInvalidArgsAndSmallBuffers
)
{
    std::array<uint8_t, VMXDECK_HEADER_SIZE + VMXDECK_MAX_PAYLOAD_SIZE + 16U>
           largeBuf{};
    size_t outLen = 0U;

    vmxDeckMessage_t req{};
    req.header.msgType = VMXDECK_MSG_REQUEST_SNAPSHOT;

    EXPECT_EQ(
        vmxDeckEncodePacket(nullptr, largeBuf.data(), largeBuf.size(), &outLen),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );
    EXPECT_EQ(
        vmxDeckEncodePacket(&req, nullptr, largeBuf.size(), &outLen),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );
    EXPECT_EQ(
        vmxDeckEncodePacket(&req, largeBuf.data(), largeBuf.size(), nullptr),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );
    EXPECT_EQ(
        vmxDeckEncodePacket(&req, largeBuf.data(), 0U, &outLen),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );
    EXPECT_EQ(
        vmxDeckEncodePacket(
            &req, largeBuf.data(), VMXDECK_HEADER_SIZE - 1U, &outLen
        ),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );

    // Zero-payload messages succeed with exact header capacity and oversized cap.
    constexpr std::array<uint8_t, 2U> kEmptyTypes = {
        static_cast<uint8_t>(VMXDECK_MSG_REQUEST_SNAPSHOT),
        static_cast<uint8_t>(VMXDECK_MSG_SERVER_GOODBYE),
    };
    for (const uint8_t msgType : kEmptyTypes)
    {
        req.header.msgType = msgType;
        EXPECT_EQ(
            vmxDeckEncodePacket(
                &req, largeBuf.data(), VMXDECK_HEADER_SIZE, &outLen
            ),
            VMXDECK_STATUS_OK
        );
        EXPECT_EQ(outLen, VMXDECK_HEADER_SIZE);
        EXPECT_EQ(
            vmxDeckEncodePacket(
                &req, largeBuf.data(), largeBuf.size(), &outLen
            ),
            VMXDECK_STATUS_OK
        );
        EXPECT_EQ(outLen, VMXDECK_HEADER_SIZE);
    }

    for (const auto &msg : makeControlAndAuthMessages())
    {
        expectEncodeFailsForShortCaps(msg);
    }
    for (const auto &msg : makeStateAndCommandMessages())
    {
        expectEncodeFailsForShortCaps(msg);
    }
}

TEST(
    CodecTest,
    EncodeMessageErrorPaths
)
{
    std::array<uint8_t, VMXDECK_MAX_ENCODED_FRAME_SIZE> frame{};
    size_t                                              frameLen = 0U;

    EXPECT_EQ(
        vmxDeckEncodeMessage(nullptr, frame.data(), frame.size(), &frameLen),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );

    vmxDeckMessage_t unknown{};
    unknown.header.msgType = 0xFEU;
    EXPECT_EQ(
        vmxDeckEncodeMessage(&unknown, frame.data(), frame.size(), &frameLen),
        VMXDECK_STATUS_ERR_UNKNOWN_MSG
    );

    vmxDeckMessage_t ping{};
    ping.header.msgType            = VMXDECK_MSG_PING;
    ping.body.pingPong.timestampMs = 42U;
    EXPECT_EQ(
        vmxDeckEncodeMessage(&ping, nullptr, frame.size(), &frameLen),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );
    EXPECT_EQ(
        vmxDeckEncodeMessage(&ping, frame.data(), frame.size(), nullptr),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );
    EXPECT_EQ(
        vmxDeckEncodeMessage(&ping, frame.data(), 4U, &frameLen),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );
}

TEST(
    CodecTest,
    EncodePacketRejectsInvalidFieldValues
)
{
    verifyEncodeInvalidDeviceFields();
    verifyEncodeInvalidSessionFields();
    verifyEncodeInvalidPairAndPeakFields();
}

TEST(
    CodecTest,
    EmptyNamesZeroPeaksFullUpdatesAndBoolNormalization
)
{
    // Empty names exercise 0-length write/read name paths.
    {
        vmxDeckMessage_t pair{};
        pair.header.msgType    = VMXDECK_MSG_PAIR;
        pair.body.pair.code    = 77U;
        pair.body.pair.nameLen = 0U;
        const auto rx          = roundTripViaFrame(pair);
        EXPECT_EQ(rx.body.pair.nameLen, 0U);
        EXPECT_EQ(rx.body.pair.name[0], '\0');
    }
    {
        vmxDeckMessage_t peak{};
        peak.header.msgType       = VMXDECK_MSG_PEAK_BATCH;
        peak.body.peakBatch.count = 0U;
        const auto rx             = roundTripViaFrame(peak);
        EXPECT_EQ(rx.body.peakBatch.count, 0U);
    }

    // Full SESSION_UPDATED (including NAME, VOLUME, MUTE) and single-bit masks.
    {
        vmxDeckMessage_t sessUpd{};
        sessUpd.header.msgType                    = VMXDECK_MSG_SESSION_UPDATED;
        sessUpd.body.sessionUpdated.sessionHandle = 12U;
        sessUpd.body.sessionUpdated.fieldMask = VMXDECK_SESS_FIELD_ALL_VALID;
        sessUpd.body.sessionUpdated.state     = VMXDECK_SESSION_STATE_EXPIRED;
        sessUpd.body.sessionUpdated.controlCapability =
            VMXDECK_CONTROL_UNSUPPORTED;
        sessUpd.body.sessionUpdated.volume   = 45000U;
        sessUpd.body.sessionUpdated.bIsMuted = 1U;
        vmxDeckCopyName(
            sessUpd.body.sessionUpdated.name,
            &sessUpd.body.sessionUpdated.nameLen, "Browser", 7U
        );

        const auto rx = roundTripViaFrame(sessUpd);
        EXPECT_EQ(rx.body.sessionUpdated.sessionHandle, 12U);
        EXPECT_EQ(
            rx.body.sessionUpdated.fieldMask, VMXDECK_SESS_FIELD_ALL_VALID
        );
        EXPECT_EQ(rx.body.sessionUpdated.state, VMXDECK_SESSION_STATE_EXPIRED);
        EXPECT_EQ(
            rx.body.sessionUpdated.controlCapability,
            VMXDECK_CONTROL_UNSUPPORTED
        );
        EXPECT_EQ(rx.body.sessionUpdated.volume, 45000U);
        EXPECT_EQ(rx.body.sessionUpdated.bIsMuted, 1U);
        EXPECT_STREQ(rx.body.sessionUpdated.name, "Browser");
    }

    verifySingleFieldMaskRoundTrips();

    // Non-zero boolean fields normalize to 1 on the wire.
    {
        vmxDeckMessage_t mute{};
        mute.header.msgType        = VMXDECK_MSG_SET_DEVICE_MUTE;
        mute.body.setMute.handle   = 3U;
        mute.body.setMute.bIsMuted = 42U;
        const auto pkt             = encodePacketToVector(mute);
        EXPECT_EQ(pkt[8], 1U);

        vmxDeckMessage_t out{};
        ASSERT_EQ(
            vmxDeckDecodePacket(pkt.data(), pkt.size(), &out), VMXDECK_STATUS_OK
        );
        EXPECT_EQ(out.body.setMute.bIsMuted, 1U);
    }

    // Decode zero-initializes unmasked fields in destination message.
    {
        vmxDeckMessage_t upd{};
        upd.header.msgType                  = VMXDECK_MSG_DEVICE_UPDATED;
        upd.body.deviceUpdated.deviceHandle = 4U;
        upd.body.deviceUpdated.fieldMask    = VMXDECK_DEV_FIELD_VOLUME;
        upd.body.deviceUpdated.volume       = 9000U;
        const auto pkt                      = encodePacketToVector(upd);

        vmxDeckMessage_t out{};
        std::memset(&out, 0xAA, sizeof(out));
        ASSERT_EQ(
            vmxDeckDecodePacket(pkt.data(), pkt.size(), &out), VMXDECK_STATUS_OK
        );
        EXPECT_EQ(out.body.deviceUpdated.volume, 9000U);
        EXPECT_EQ(out.body.deviceUpdated.state, 0U);
        EXPECT_EQ(out.body.deviceUpdated.bIsDefault, 0U);
        EXPECT_EQ(out.body.deviceUpdated.bIsMuted, 0U);
        EXPECT_EQ(out.body.deviceUpdated.nameLen, 0U);
        EXPECT_EQ(out.body.deviceUpdated.name[0], '\0');
    }
}

TEST(
    CodecTest,
    DecodePacketRejectsInvalidArgsHeaderAndTruncations
)
{
    const std::array<uint8_t, VMXDECK_HEADER_SIZE> validEmpty = {
        VMXDECK_PROTOCOL_VERSION, VMXDECK_MSG_REQUEST_SNAPSHOT, 0U, 0U, 0U, 0U,
    };
    vmxDeckMessage_t out{};

    EXPECT_EQ(
        vmxDeckDecodePacket(nullptr, validEmpty.size(), &out),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );
    EXPECT_EQ(
        vmxDeckDecodePacket(validEmpty.data(), validEmpty.size(), nullptr),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );
    EXPECT_EQ(
        vmxDeckDecodePacket(validEmpty.data(), 0U, &out),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );
    EXPECT_EQ(
        vmxDeckDecodePacket(validEmpty.data(), VMXDECK_HEADER_SIZE - 1U, &out),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );

    // Version 0 rejected as mismatch.
    auto zeroVer = validEmpty;
    zeroVer[0]   = 0U;
    EXPECT_EQ(
        vmxDeckDecodePacket(zeroVer.data(), zeroVer.size(), &out),
        VMXDECK_STATUS_ERR_VERSION_MISMATCH
    );

    // Declared payloadLen > VMXDECK_MAX_PAYLOAD_SIZE rejected.
    std::vector<uint8_t> overMax(
        VMXDECK_HEADER_SIZE + VMXDECK_MAX_PAYLOAD_SIZE + 1U, 0U
    );
    overMax[0] = VMXDECK_PROTOCOL_VERSION;
    overMax[1] = VMXDECK_MSG_REQUEST_SNAPSHOT;
    overMax[4] = static_cast<uint8_t>((VMXDECK_MAX_PAYLOAD_SIZE + 1U) & 0xFFU);
    overMax[5] =
        static_cast<uint8_t>(((VMXDECK_MAX_PAYLOAD_SIZE + 1U) >> 8U) & 0xFFU);
    EXPECT_EQ(
        vmxDeckDecodePacket(overMax.data(), overMax.size(), &out),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );

    // Declared payloadLen != actual packetLen - headerSize (too short & too long).
    const std::array<uint8_t, 8U> shorterThanDeclared = {
        VMXDECK_PROTOCOL_VERSION, VMXDECK_MSG_PING, 0U, 0U, 4U, 0U, 0U, 0U,
    };
    EXPECT_EQ(
        vmxDeckDecodePacket(
            shorterThanDeclared.data(), shorterThanDeclared.size(), &out
        ),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );
    const std::array<uint8_t, 8U> longerThanDeclared = {
        VMXDECK_PROTOCOL_VERSION,
        VMXDECK_MSG_REQUEST_SNAPSHOT,
        0U,
        0U,
        0U,
        0U,
        0U,
        0U,
    };
    EXPECT_EQ(
        vmxDeckDecodePacket(
            longerThanDeclared.data(), longerThanDeclared.size(), &out
        ),
        VMXDECK_STATUS_ERR_BAD_PAYLOAD
    );

    for (const auto &msg : makeControlAndAuthMessages())
    {
        expectDecodeFailsForTruncationsAndTrailing(msg);
    }
    for (const auto &msg : makeStateAndCommandMessages())
    {
        expectDecodeFailsForTruncationsAndTrailing(msg);
    }
}

TEST(
    CodecTest,
    DecodePacketRejectsInvalidFieldValues
)
{
    verifyDecodeInvalidDeviceFields();
    verifyDecodeInvalidSessionFields();
    verifyDecodeInvalidMiscFields();
}
