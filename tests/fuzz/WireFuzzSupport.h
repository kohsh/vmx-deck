/**
 * @file WireFuzzSupport.h
 * @brief Shared helpers for wire-protocol and session fuzz harnesses: building
 *        fuzzed `vmxDeckMessage_t` values and verifying decoded invariants.
 */
#pragma once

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
#include <cstring>

namespace vmxdeck::fuzz
{

inline constexpr std::array<uint8_t, 27U> kAllMsgTypes = {
    VMXDECK_MSG_CLIENT_HELLO,
    VMXDECK_MSG_SERVER_HELLO,
    VMXDECK_MSG_PING,
    VMXDECK_MSG_PONG,
    VMXDECK_MSG_REQUEST_SNAPSHOT,
    VMXDECK_MSG_SNAPSHOT_BEGIN,
    VMXDECK_MSG_SNAPSHOT_END,
    VMXDECK_MSG_ACK,
    VMXDECK_MSG_NACK,
    VMXDECK_MSG_SERVER_GOODBYE,
    VMXDECK_MSG_AUTH,
    VMXDECK_MSG_PAIR,
    VMXDECK_MSG_AUTH_RESULT,
    VMXDECK_MSG_PAIR_REQUEST,
    VMXDECK_MSG_CLIENT_INFO,
    VMXDECK_MSG_DEVICE_ADDED,
    VMXDECK_MSG_DEVICE_REMOVED,
    VMXDECK_MSG_DEVICE_UPDATED,
    VMXDECK_MSG_SESSION_ADDED,
    VMXDECK_MSG_SESSION_REMOVED,
    VMXDECK_MSG_SESSION_UPDATED,
    VMXDECK_MSG_PEAK_BATCH,
    VMXDECK_MSG_SET_DEVICE_VOLUME,
    VMXDECK_MSG_SET_DEVICE_MUTE,
    VMXDECK_MSG_SET_SESSION_VOLUME,
    VMXDECK_MSG_SET_SESSION_MUTE,
    VMXDECK_MSG_SET_PEAK_PERIOD,
};

/** @brief Reads a valid or arbitrary name into @p pDst / @p pLen. */
inline void
fillName(
    FuzzedDataProvider &fdp,
    char               *pDst,
    uint8_t            *pLen,
    bool                bValidOnly
)
{
    const auto raw = fdp.ConsumeBytes<char>(
        fdp.ConsumeIntegralInRange<size_t>(0U, VMXDECK_MAX_NAME_LEN + 16U)
    );
    vmxDeckCopyName(pDst, pLen, raw.empty() ? nullptr : raw.data(), raw.size());
    if (!bValidOnly && fdp.ConsumeBool())
    {
        *pLen = fdp.ConsumeIntegralInRange<uint8_t>(
            0U, static_cast<uint8_t>(VMXDECK_MAX_NAME_LEN + 4U)
        );
    }
}

/** @brief Populates control/auth message union arms from @p fdp. */
inline bool
populateControlBody(
    FuzzedDataProvider &fdp,
    vmxDeckMessage_t   &msg,
    bool                bValidOnly
)
{
    switch (msg.header.msgType)
    {
        case VMXDECK_MSG_CLIENT_HELLO:
            msg.body.clientHello.maxFrameSize = fdp.ConsumeIntegral<uint16_t>();
            msg.body.clientHello.requestedPeakPeriodMs =
                fdp.ConsumeIntegral<uint16_t>();
            msg.body.clientHello.capabilities = fdp.ConsumeIntegral<uint32_t>();
            return true;
        case VMXDECK_MSG_SERVER_HELLO:
            msg.body.serverHello.maxFrameSize = fdp.ConsumeIntegral<uint16_t>();
            msg.body.serverHello.activePeakPeriodMs =
                fdp.ConsumeIntegral<uint16_t>();
            msg.body.serverHello.sessionEpoch = fdp.ConsumeIntegral<uint32_t>();
            msg.body.serverHello.capabilities = fdp.ConsumeIntegral<uint32_t>();
            return true;
        case VMXDECK_MSG_CLIENT_INFO:
            msg.body.clientInfo.firmwareVersion =
                fdp.ConsumeIntegral<uint32_t>();
            msg.body.clientInfo.bootloaderVersion =
                fdp.ConsumeIntegral<uint32_t>();
            msg.body.clientInfo.capabilities  = fdp.ConsumeIntegral<uint32_t>();
            msg.body.clientInfo.bHasBoardInfo = fdp.ConsumeBool();
            msg.body.clientInfo.boardId       = fdp.ConsumeIntegral<uint32_t>();
            return true;
        case VMXDECK_MSG_PING:
        case VMXDECK_MSG_PONG:
            msg.body.pingPong.timestampMs = fdp.ConsumeIntegral<uint32_t>();
            return true;
        case VMXDECK_MSG_REQUEST_SNAPSHOT:
        case VMXDECK_MSG_SERVER_GOODBYE: return true;
        case VMXDECK_MSG_SNAPSHOT_BEGIN:
            msg.body.snapshotBegin.snapshotId = fdp.ConsumeIntegral<uint32_t>();
            msg.body.snapshotBegin.deviceCount =
                fdp.ConsumeIntegral<uint16_t>();
            msg.body.snapshotBegin.sessionCount =
                fdp.ConsumeIntegral<uint16_t>();
            return true;
        case VMXDECK_MSG_SNAPSHOT_END:
            msg.body.snapshotEnd.snapshotId = fdp.ConsumeIntegral<uint32_t>();
            return true;
        case VMXDECK_MSG_ACK:
        case VMXDECK_MSG_NACK:
            msg.body.ack.refSeq     = fdp.ConsumeIntegral<uint8_t>();
            msg.body.ack.refMsgType = fdp.ConsumeIntegral<uint8_t>();
            msg.body.ack.status     = fdp.ConsumeIntegral<uint8_t>();
            return true;
        case VMXDECK_MSG_AUTH:
        {
            const auto tok = fdp.ConsumeBytes<uint8_t>(VMXDECK_TOKEN_SIZE);
            std::ranges::copy(tok, std::begin(msg.body.auth.token));
            return true;
        }
        case VMXDECK_MSG_PAIR:
        case VMXDECK_MSG_PAIR_REQUEST:
            msg.body.pair.code = fdp.ConsumeIntegral<uint32_t>();
            fillName(
                fdp, msg.body.pair.name, &msg.body.pair.nameLen, bValidOnly
            );
            return true;
        case VMXDECK_MSG_AUTH_RESULT:
        {
            msg.body.authResult.status = fdp.ConsumeIntegral<uint8_t>();
            const auto tok = fdp.ConsumeBytes<uint8_t>(VMXDECK_TOKEN_SIZE);
            std::ranges::copy(tok, std::begin(msg.body.authResult.token));
            return true;
        }
        default: return false;
    }
}

/** @brief Consumes a wire boolean byte (`0..1` when @p bValidOnly). */
inline uint8_t
consumeBoolByte(
    FuzzedDataProvider &fdp,
    bool                bValidOnly
)
{
    if (bValidOnly)
    {
        return fdp.ConsumeBool() ? 1U : 0U;
    }
    return fdp.ConsumeIntegral<uint8_t>();
}

/** @brief Populates device and session union arms from @p fdp. */
inline bool
populateEntityBody(
    FuzzedDataProvider &fdp,
    vmxDeckMessage_t   &msg,
    bool                bValidOnly,
    uint16_t            uqMax
)
{
    switch (msg.header.msgType)
    {
        case VMXDECK_MSG_DEVICE_ADDED:
            msg.body.deviceAdded.deviceHandle = fdp.ConsumeIntegral<uint16_t>();
            msg.body.deviceAdded.state = fdp.ConsumeIntegralInRange<uint8_t>(
                0U, bValidOnly
                        ? static_cast<uint8_t>(VMXDECK_DEVICE_STATE_UNPLUGGED)
                        : 10U
            );
            msg.body.deviceAdded.bIsDefault = fdp.ConsumeBool() ? 1U : 0U;
            msg.body.deviceAdded.volume =
                fdp.ConsumeIntegralInRange<uint16_t>(0U, uqMax);
            msg.body.deviceAdded.bIsMuted = fdp.ConsumeBool() ? 1U : 0U;
            fillName(
                fdp, msg.body.deviceAdded.name, &msg.body.deviceAdded.nameLen,
                bValidOnly
            );
            return true;
        case VMXDECK_MSG_DEVICE_REMOVED:
            msg.body.deviceRemoved.deviceHandle =
                fdp.ConsumeIntegral<uint16_t>();
            return true;
        case VMXDECK_MSG_DEVICE_UPDATED:
            msg.body.deviceUpdated.deviceHandle =
                fdp.ConsumeIntegral<uint16_t>();
            msg.body.deviceUpdated.fieldMask =
                bValidOnly ? fdp.ConsumeIntegralInRange<uint8_t>(
                                 1U, VMXDECK_DEV_FIELD_ALL_VALID
                             )
                           : fdp.ConsumeIntegral<uint8_t>();
            msg.body.deviceUpdated.state = fdp.ConsumeIntegralInRange<uint8_t>(
                0U, bValidOnly
                        ? static_cast<uint8_t>(VMXDECK_DEVICE_STATE_UNPLUGGED)
                        : 10U
            );
            msg.body.deviceUpdated.bIsDefault = fdp.ConsumeBool() ? 1U : 0U;
            msg.body.deviceUpdated.volume =
                fdp.ConsumeIntegralInRange<uint16_t>(0U, uqMax);
            msg.body.deviceUpdated.bIsMuted = fdp.ConsumeBool() ? 1U : 0U;
            fillName(
                fdp, msg.body.deviceUpdated.name,
                &msg.body.deviceUpdated.nameLen, bValidOnly
            );
            return true;
        case VMXDECK_MSG_SESSION_ADDED:
            msg.body.sessionAdded.sessionHandle =
                fdp.ConsumeIntegral<uint16_t>();
            msg.body.sessionAdded.deviceHandle =
                fdp.ConsumeIntegral<uint16_t>();
            msg.body.sessionAdded.processId = fdp.ConsumeIntegral<uint32_t>();
            msg.body.sessionAdded.state = fdp.ConsumeIntegralInRange<uint8_t>(
                0U, bValidOnly
                        ? static_cast<uint8_t>(VMXDECK_SESSION_STATE_EXPIRED)
                        : 10U
            );
            msg.body.sessionAdded.controlCapability =
                fdp.ConsumeIntegralInRange<uint8_t>(
                    0U, bValidOnly ? static_cast<uint8_t>(VMXDECK_CONTROL_FULL)
                                   : 10U
                );
            msg.body.sessionAdded.bIsSystemSounds = fdp.ConsumeBool() ? 1U : 0U;
            msg.body.sessionAdded.volume =
                fdp.ConsumeIntegralInRange<uint16_t>(0U, uqMax);
            msg.body.sessionAdded.bIsMuted = fdp.ConsumeBool() ? 1U : 0U;
            fillName(
                fdp, msg.body.sessionAdded.name, &msg.body.sessionAdded.nameLen,
                bValidOnly
            );
            return true;
        case VMXDECK_MSG_SESSION_REMOVED:
            msg.body.sessionRemoved.sessionHandle =
                fdp.ConsumeIntegral<uint16_t>();
            return true;
        case VMXDECK_MSG_SESSION_UPDATED:
            msg.body.sessionUpdated.sessionHandle =
                fdp.ConsumeIntegral<uint16_t>();
            msg.body.sessionUpdated.fieldMask =
                bValidOnly ? fdp.ConsumeIntegralInRange<uint8_t>(
                                 1U, VMXDECK_SESS_FIELD_ALL_VALID
                             )
                           : fdp.ConsumeIntegral<uint8_t>();
            msg.body.sessionUpdated.state = fdp.ConsumeIntegralInRange<uint8_t>(
                0U, bValidOnly
                        ? static_cast<uint8_t>(VMXDECK_SESSION_STATE_EXPIRED)
                        : 10U
            );
            msg.body.sessionUpdated.controlCapability =
                fdp.ConsumeIntegralInRange<uint8_t>(
                    0U, bValidOnly ? static_cast<uint8_t>(VMXDECK_CONTROL_FULL)
                                   : 10U
                );
            msg.body.sessionUpdated.volume =
                fdp.ConsumeIntegralInRange<uint16_t>(0U, uqMax);
            msg.body.sessionUpdated.bIsMuted = fdp.ConsumeBool() ? 1U : 0U;
            fillName(
                fdp, msg.body.sessionUpdated.name,
                &msg.body.sessionUpdated.nameLen, bValidOnly
            );
            return true;
        default: return false;
    }
}

/** @brief Populates device, session, peak and command union arms from @p fdp. */
inline void
populateStateAndCommandBody(
    FuzzedDataProvider &fdp,
    vmxDeckMessage_t   &msg,
    bool                bValidOnly
)
{
    const auto uqMax =
        static_cast<uint16_t>(bValidOnly ? VMXDECK_UQ1_15_ONE : 0xFFFFU);
    if (populateEntityBody(fdp, msg, bValidOnly, uqMax))
    {
        return;
    }
    switch (msg.header.msgType)
    {
        case VMXDECK_MSG_PEAK_BATCH:
        {
            const auto maxCnt = static_cast<uint8_t>(
                bValidOnly ? VMXDECK_MAX_PEAK_BATCH_ENTRIES
                           : VMXDECK_MAX_PEAK_BATCH_ENTRIES + 4U
            );
            const auto cnt = fdp.ConsumeIntegralInRange<uint8_t>(0U, maxCnt);
            msg.body.peakBatch.count = cnt;
            const auto fillCnt =
                std::min<size_t>(cnt, VMXDECK_MAX_PEAK_BATCH_ENTRIES);
            for (size_t i = 0U; i < fillCnt; ++i)
            {
                msg.body.peakBatch.entries[i].kind =
                    fdp.ConsumeIntegralInRange<uint8_t>(
                        0U,
                        bValidOnly
                            ? static_cast<uint8_t>(VMXDECK_PEAK_TARGET_SESSION)
                            : 5U
                    );
                msg.body.peakBatch.entries[i].handle =
                    fdp.ConsumeIntegral<uint16_t>();
                msg.body.peakBatch.entries[i].peak =
                    fdp.ConsumeIntegralInRange<uint16_t>(0U, uqMax);
            }
            break;
        }
        case VMXDECK_MSG_SET_DEVICE_VOLUME:
        case VMXDECK_MSG_SET_SESSION_VOLUME:
            msg.body.setVolume.handle = fdp.ConsumeIntegral<uint16_t>();
            msg.body.setVolume.volume =
                fdp.ConsumeIntegralInRange<uint16_t>(0U, uqMax);
            break;
        case VMXDECK_MSG_SET_DEVICE_MUTE:
        case VMXDECK_MSG_SET_SESSION_MUTE:
            msg.body.setMute.handle   = fdp.ConsumeIntegral<uint16_t>();
            msg.body.setMute.bIsMuted = consumeBoolByte(fdp, bValidOnly);
            break;
        case VMXDECK_MSG_SET_PEAK_PERIOD:
            msg.body.setPeakPeriod.periodMs = fdp.ConsumeIntegral<uint16_t>();
            break;
        default: break;
    }
}

/** @brief Builds a `vmxDeckMessage_t` from @p fdp. */
inline vmxDeckMessage_t
buildFuzzedMessage(
    FuzzedDataProvider &fdp,
    bool                bValidOnly = false
)
{
    vmxDeckMessage_t msg{};
    if (bValidOnly)
    {
        msg.header.version = fdp.ConsumeBool() ? VMXDECK_PROTOCOL_VERSION : 0U;
    }
    else
    {
        msg.header.version = fdp.ConsumeIntegral<uint8_t>();
    }
    if (bValidOnly || fdp.ConsumeBool())
    {
        msg.header.msgType = kAllMsgTypes[fdp.ConsumeIntegralInRange<size_t>(
            0U, kAllMsgTypes.size() - 1U
        )];
    }
    else
    {
        msg.header.msgType = fdp.ConsumeIntegral<uint8_t>();
    }
    msg.header.flags = fdp.ConsumeIntegral<uint8_t>();
    msg.header.seq   = fdp.ConsumeIntegral<uint8_t>();

    if (!populateControlBody(fdp, msg, bValidOnly))
    {
        populateStateAndCommandBody(fdp, msg, bValidOnly);
    }
    return msg;
}

/** @brief Aborts if a name field is past `VMXDECK_MAX_NAME_LEN` or unterminated. */
inline void
checkNameInvariants(
    const char *pName,
    uint8_t     nameLen
)
{
    if ((static_cast<size_t>(nameLen) > VMXDECK_MAX_NAME_LEN) ||
        (pName[nameLen] != '\0'))
    {
        std::abort();
    }
}

/** @brief Verifies `DEVICE_UPDATED` invariants. */
inline void
checkDeviceUpdatedInvariants(
    const vmxDeckDeviceUpdated_t &u
)
{
    if ((u.fieldMask == 0U) ||
        ((u.fieldMask & static_cast<uint8_t>(~VMXDECK_DEV_FIELD_ALL_VALID)) !=
         0U))
    {
        std::abort();
    }
    if ((u.fieldMask & VMXDECK_DEV_FIELD_NAME) != 0U)
    {
        checkNameInvariants(u.name, u.nameLen);
    }
    if (((u.fieldMask & VMXDECK_DEV_FIELD_STATE) != 0U) &&
        (u.state > static_cast<uint8_t>(VMXDECK_DEVICE_STATE_UNPLUGGED)))
    {
        std::abort();
    }
    if (((u.fieldMask & VMXDECK_DEV_FIELD_DEFAULT) != 0U) &&
        (u.bIsDefault > 1U))
    {
        std::abort();
    }
    if (((u.fieldMask & VMXDECK_DEV_FIELD_VOLUME) != 0U) &&
        (u.volume > VMXDECK_UQ1_15_ONE))
    {
        std::abort();
    }
    if (((u.fieldMask & VMXDECK_DEV_FIELD_MUTE) != 0U) && (u.bIsMuted > 1U))
    {
        std::abort();
    }
}

/** @brief Verifies `SESSION_UPDATED` invariants. */
inline void
checkSessionUpdatedInvariants(
    const vmxDeckSessionUpdated_t &u
)
{
    if ((u.fieldMask == 0U) ||
        ((u.fieldMask & static_cast<uint8_t>(~VMXDECK_SESS_FIELD_ALL_VALID)) !=
         0U))
    {
        std::abort();
    }
    if ((u.fieldMask & VMXDECK_SESS_FIELD_NAME) != 0U)
    {
        checkNameInvariants(u.name, u.nameLen);
    }
    if (((u.fieldMask & VMXDECK_SESS_FIELD_STATE) != 0U) &&
        (u.state > static_cast<uint8_t>(VMXDECK_SESSION_STATE_EXPIRED)))
    {
        std::abort();
    }
    if (((u.fieldMask & VMXDECK_SESS_FIELD_CONTROL_CAPABILITY) != 0U) &&
        (u.controlCapability > static_cast<uint8_t>(VMXDECK_CONTROL_FULL)))
    {
        std::abort();
    }
    if (((u.fieldMask & VMXDECK_SESS_FIELD_VOLUME) != 0U) &&
        (u.volume > VMXDECK_UQ1_15_ONE))
    {
        std::abort();
    }
    if (((u.fieldMask & VMXDECK_SESS_FIELD_MUTE) != 0U) && (u.bIsMuted > 1U))
    {
        std::abort();
    }
}

/** @brief Verifies DF-01 invariants on any successfully decoded packet. */
inline void
checkDecodedInvariants(
    const vmxDeckMessage_t &msg,
    size_t                  packetLen
)
{
    if ((msg.header.version != VMXDECK_PROTOCOL_VERSION) ||
        (static_cast<size_t>(msg.header.payloadLen) >
         VMXDECK_MAX_PAYLOAD_SIZE) ||
        ((VMXDECK_HEADER_SIZE + static_cast<size_t>(msg.header.payloadLen)) !=
         packetLen))
    {
        std::abort();
    }

    switch (msg.header.msgType)
    {
        case VMXDECK_MSG_PAIR:
        case VMXDECK_MSG_PAIR_REQUEST:
            checkNameInvariants(msg.body.pair.name, msg.body.pair.nameLen);
            break;
        case VMXDECK_MSG_DEVICE_ADDED:
            if ((msg.body.deviceAdded.state >
                 static_cast<uint8_t>(VMXDECK_DEVICE_STATE_UNPLUGGED)) ||
                (msg.body.deviceAdded.bIsDefault > 1U) ||
                (msg.body.deviceAdded.volume > VMXDECK_UQ1_15_ONE) ||
                (msg.body.deviceAdded.bIsMuted > 1U))
            {
                std::abort();
            }
            checkNameInvariants(
                msg.body.deviceAdded.name, msg.body.deviceAdded.nameLen
            );
            break;
        case VMXDECK_MSG_DEVICE_UPDATED:
            checkDeviceUpdatedInvariants(msg.body.deviceUpdated);
            break;
        case VMXDECK_MSG_SESSION_ADDED:
            if ((msg.body.sessionAdded.state >
                 static_cast<uint8_t>(VMXDECK_SESSION_STATE_EXPIRED)) ||
                (msg.body.sessionAdded.controlCapability >
                 static_cast<uint8_t>(VMXDECK_CONTROL_FULL)) ||
                (msg.body.sessionAdded.bIsSystemSounds > 1U) ||
                (msg.body.sessionAdded.volume > VMXDECK_UQ1_15_ONE) ||
                (msg.body.sessionAdded.bIsMuted > 1U))
            {
                std::abort();
            }
            checkNameInvariants(
                msg.body.sessionAdded.name, msg.body.sessionAdded.nameLen
            );
            break;
        case VMXDECK_MSG_SESSION_UPDATED:
            checkSessionUpdatedInvariants(msg.body.sessionUpdated);
            break;
        case VMXDECK_MSG_PEAK_BATCH:
            if (static_cast<size_t>(msg.body.peakBatch.count) >
                VMXDECK_MAX_PEAK_BATCH_ENTRIES)
            {
                std::abort();
            }
            for (uint8_t i = 0U; i < msg.body.peakBatch.count; ++i)
            {
                const auto &e = msg.body.peakBatch.entries[i];
                if ((e.kind >
                     static_cast<uint8_t>(VMXDECK_PEAK_TARGET_SESSION)) ||
                    (e.peak > VMXDECK_UQ1_15_ONE))
                {
                    std::abort();
                }
            }
            break;
        case VMXDECK_MSG_SET_DEVICE_VOLUME:
        case VMXDECK_MSG_SET_SESSION_VOLUME:
            if (msg.body.setVolume.volume > VMXDECK_UQ1_15_ONE)
            {
                std::abort();
            }
            break;
        case VMXDECK_MSG_SET_DEVICE_MUTE:
        case VMXDECK_MSG_SET_SESSION_MUTE:
            if (msg.body.setMute.bIsMuted > 1U)
            {
                std::abort();
            }
            break;
        default: break;
    }
}

/** @brief Compares wire name slices for byte equality. */
inline bool
sameWireName(
    const char *pA,
    uint8_t     lenA,
    const char *pB,
    uint8_t     lenB
)
{
    return (lenA == lenB) && ((lenA == 0U) || (std::memcmp(pA, pB, lenA) == 0));
}

/** @brief True if two `DEVICE_UPDATED` bodies match. */
inline bool
deviceUpdatedEqual(
    const vmxDeckDeviceUpdated_t &a,
    const vmxDeckDeviceUpdated_t &b
)
{
    const uint8_t mask = a.fieldMask;
    if ((a.deviceHandle != b.deviceHandle) || (mask != b.fieldMask))
    {
        return false;
    }
    if (((mask & VMXDECK_DEV_FIELD_NAME) != 0U) &&
        !sameWireName(a.name, a.nameLen, b.name, b.nameLen))
    {
        return false;
    }
    if (((mask & VMXDECK_DEV_FIELD_STATE) != 0U) && (a.state != b.state))
    {
        return false;
    }
    if (((mask & VMXDECK_DEV_FIELD_DEFAULT) != 0U) &&
        (a.bIsDefault != b.bIsDefault))
    {
        return false;
    }
    if (((mask & VMXDECK_DEV_FIELD_VOLUME) != 0U) && (a.volume != b.volume))
    {
        return false;
    }
    return ((mask & VMXDECK_DEV_FIELD_MUTE) == 0U) ||
           (a.bIsMuted == b.bIsMuted);
}

/** @brief True if two `SESSION_UPDATED` bodies match. */
inline bool
sessionUpdatedEqual(
    const vmxDeckSessionUpdated_t &a,
    const vmxDeckSessionUpdated_t &b
)
{
    const uint8_t mask = a.fieldMask;
    if ((a.sessionHandle != b.sessionHandle) || (mask != b.fieldMask))
    {
        return false;
    }
    if (((mask & VMXDECK_SESS_FIELD_NAME) != 0U) &&
        !sameWireName(a.name, a.nameLen, b.name, b.nameLen))
    {
        return false;
    }
    if (((mask & VMXDECK_SESS_FIELD_STATE) != 0U) && (a.state != b.state))
    {
        return false;
    }
    if (((mask & VMXDECK_SESS_FIELD_CONTROL_CAPABILITY) != 0U) &&
        (a.controlCapability != b.controlCapability))
    {
        return false;
    }
    if (((mask & VMXDECK_SESS_FIELD_VOLUME) != 0U) && (a.volume != b.volume))
    {
        return false;
    }
    return ((mask & VMXDECK_SESS_FIELD_MUTE) == 0U) ||
           (a.bIsMuted == b.bIsMuted);
}

/** @brief True if two decoded entity or peak messages match. */
inline bool
entityOrCommandMessagesEqual(
    const vmxDeckMessage_t &a,
    const vmxDeckMessage_t &b
)
{
    switch (a.header.msgType)
    {
        case VMXDECK_MSG_DEVICE_ADDED:
            return (a.body.deviceAdded.deviceHandle ==
                    b.body.deviceAdded.deviceHandle) &&
                   (a.body.deviceAdded.state == b.body.deviceAdded.state) &&
                   (a.body.deviceAdded.bIsDefault ==
                    b.body.deviceAdded.bIsDefault) &&
                   (a.body.deviceAdded.volume == b.body.deviceAdded.volume) &&
                   (a.body.deviceAdded.bIsMuted ==
                    b.body.deviceAdded.bIsMuted) &&
                   sameWireName(
                       a.body.deviceAdded.name, a.body.deviceAdded.nameLen,
                       b.body.deviceAdded.name, b.body.deviceAdded.nameLen
                   );
        case VMXDECK_MSG_DEVICE_REMOVED:
            return a.body.deviceRemoved.deviceHandle ==
                   b.body.deviceRemoved.deviceHandle;
        case VMXDECK_MSG_DEVICE_UPDATED:
            return deviceUpdatedEqual(
                a.body.deviceUpdated, b.body.deviceUpdated
            );
        case VMXDECK_MSG_SESSION_ADDED:
            return (a.body.sessionAdded.sessionHandle ==
                    b.body.sessionAdded.sessionHandle) &&
                   (a.body.sessionAdded.deviceHandle ==
                    b.body.sessionAdded.deviceHandle) &&
                   (a.body.sessionAdded.processId ==
                    b.body.sessionAdded.processId) &&
                   (a.body.sessionAdded.state == b.body.sessionAdded.state) &&
                   (a.body.sessionAdded.controlCapability ==
                    b.body.sessionAdded.controlCapability) &&
                   (a.body.sessionAdded.bIsSystemSounds ==
                    b.body.sessionAdded.bIsSystemSounds) &&
                   (a.body.sessionAdded.volume == b.body.sessionAdded.volume) &&
                   (a.body.sessionAdded.bIsMuted ==
                    b.body.sessionAdded.bIsMuted) &&
                   sameWireName(
                       a.body.sessionAdded.name, a.body.sessionAdded.nameLen,
                       b.body.sessionAdded.name, b.body.sessionAdded.nameLen
                   );
        case VMXDECK_MSG_SESSION_REMOVED:
            return a.body.sessionRemoved.sessionHandle ==
                   b.body.sessionRemoved.sessionHandle;
        case VMXDECK_MSG_SESSION_UPDATED:
            return sessionUpdatedEqual(
                a.body.sessionUpdated, b.body.sessionUpdated
            );
        case VMXDECK_MSG_PEAK_BATCH:
            if (a.body.peakBatch.count != b.body.peakBatch.count)
            {
                return false;
            }
            for (uint8_t i = 0U; i < a.body.peakBatch.count; ++i)
            {
                if ((a.body.peakBatch.entries[i].kind !=
                     b.body.peakBatch.entries[i].kind) ||
                    (a.body.peakBatch.entries[i].handle !=
                     b.body.peakBatch.entries[i].handle) ||
                    (a.body.peakBatch.entries[i].peak !=
                     b.body.peakBatch.entries[i].peak))
                {
                    return false;
                }
            }
            return true;
        case VMXDECK_MSG_SET_DEVICE_VOLUME:
        case VMXDECK_MSG_SET_SESSION_VOLUME:
            return (a.body.setVolume.handle == b.body.setVolume.handle) &&
                   (a.body.setVolume.volume == b.body.setVolume.volume);
        case VMXDECK_MSG_SET_DEVICE_MUTE:
        case VMXDECK_MSG_SET_SESSION_MUTE:
            return (a.body.setMute.handle == b.body.setMute.handle) &&
                   (a.body.setMute.bIsMuted == b.body.setMute.bIsMuted);
        case VMXDECK_MSG_SET_PEAK_PERIOD:
            return a.body.setPeakPeriod.periodMs ==
                   b.body.setPeakPeriod.periodMs;
        default: return false;
    }
}

/** @brief True if two decoded messages represent identical wire content. */
inline bool
messagesEqual(
    const vmxDeckMessage_t &a,
    const vmxDeckMessage_t &b
)
{
    if ((a.header.version != b.header.version) ||
        (a.header.msgType != b.header.msgType) ||
        (a.header.flags != b.header.flags) || (a.header.seq != b.header.seq) ||
        (a.header.payloadLen != b.header.payloadLen))
    {
        return false;
    }

    switch (a.header.msgType)
    {
        case VMXDECK_MSG_CLIENT_HELLO:
            return (a.body.clientHello.maxFrameSize ==
                    b.body.clientHello.maxFrameSize) &&
                   (a.body.clientHello.requestedPeakPeriodMs ==
                    b.body.clientHello.requestedPeakPeriodMs) &&
                   (a.body.clientHello.capabilities ==
                    b.body.clientHello.capabilities);
        case VMXDECK_MSG_SERVER_HELLO:
            return (a.body.serverHello.maxFrameSize ==
                    b.body.serverHello.maxFrameSize) &&
                   (a.body.serverHello.activePeakPeriodMs ==
                    b.body.serverHello.activePeakPeriodMs) &&
                   (a.body.serverHello.sessionEpoch ==
                    b.body.serverHello.sessionEpoch) &&
                   (a.body.serverHello.capabilities ==
                    b.body.serverHello.capabilities);
        case VMXDECK_MSG_CLIENT_INFO:
            return (a.body.clientInfo.firmwareVersion ==
                    b.body.clientInfo.firmwareVersion) &&
                   (a.body.clientInfo.bootloaderVersion ==
                    b.body.clientInfo.bootloaderVersion) &&
                   (a.body.clientInfo.capabilities ==
                    b.body.clientInfo.capabilities) &&
                   (a.body.clientInfo.bHasBoardInfo ==
                    b.body.clientInfo.bHasBoardInfo) &&
                   (!a.body.clientInfo.bHasBoardInfo ||
                    (a.body.clientInfo.boardId == b.body.clientInfo.boardId));
        case VMXDECK_MSG_PING:
        case VMXDECK_MSG_PONG:
            return a.body.pingPong.timestampMs == b.body.pingPong.timestampMs;
        case VMXDECK_MSG_REQUEST_SNAPSHOT:
        case VMXDECK_MSG_SERVER_GOODBYE: return true;
        case VMXDECK_MSG_SNAPSHOT_BEGIN:
            return (a.body.snapshotBegin.snapshotId ==
                    b.body.snapshotBegin.snapshotId) &&
                   (a.body.snapshotBegin.deviceCount ==
                    b.body.snapshotBegin.deviceCount) &&
                   (a.body.snapshotBegin.sessionCount ==
                    b.body.snapshotBegin.sessionCount);
        case VMXDECK_MSG_SNAPSHOT_END:
            return a.body.snapshotEnd.snapshotId ==
                   b.body.snapshotEnd.snapshotId;
        case VMXDECK_MSG_ACK:
        case VMXDECK_MSG_NACK:
            return (a.body.ack.refSeq == b.body.ack.refSeq) &&
                   (a.body.ack.refMsgType == b.body.ack.refMsgType) &&
                   (a.body.ack.status == b.body.ack.status);
        case VMXDECK_MSG_AUTH:
            return std::memcmp(
                       a.body.auth.token, b.body.auth.token, VMXDECK_TOKEN_SIZE
                   ) == 0;
        case VMXDECK_MSG_PAIR:
            return (a.body.pair.code == b.body.pair.code) &&
                   sameWireName(
                       a.body.pair.name, a.body.pair.nameLen, b.body.pair.name,
                       b.body.pair.nameLen
                   );
        case VMXDECK_MSG_PAIR_REQUEST:
            return sameWireName(
                a.body.pair.name, a.body.pair.nameLen, b.body.pair.name,
                b.body.pair.nameLen
            );
        case VMXDECK_MSG_AUTH_RESULT:
            return (a.body.authResult.status == b.body.authResult.status) &&
                   (std::memcmp(
                        a.body.authResult.token, b.body.authResult.token,
                        VMXDECK_TOKEN_SIZE
                    ) == 0);
        default: return entityOrCommandMessagesEqual(a, b);
    }
}

} // namespace vmxdeck::fuzz
