/**
 * @file df10_client_proto.cpp
 * @brief DF-10 fuzzer: `vmxDeckClientProto_t` against hostile server bytes,
 *        time wrap-around, `NotifyLinkDown`, and send commands.
 */

/* ==== Application Includes ================================================ */
#include "WireFuzzSupport.h"

/* ==== Library Includes ==================================================== */
#include <fuzzer/FuzzedDataProvider.h>
#include <vmxdeck/client_core/client_proto.h>
#include <vmxdeck/client_core/client_state.h>
#include <vmxdeck/wire_protocol/codec.h>
#include <vmxdeck/wire_protocol/frame.h>
#include <vmxdeck/wire_protocol/vmx_serial_if.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace
{

constexpr std::array<uint8_t, 16U> kServerMsgTypes = {
    VMXDECK_MSG_SERVER_HELLO,
    VMXDECK_MSG_PING,
    VMXDECK_MSG_PONG,
    VMXDECK_MSG_SNAPSHOT_BEGIN,
    VMXDECK_MSG_SNAPSHOT_END,
    VMXDECK_MSG_ACK,
    VMXDECK_MSG_NACK,
    VMXDECK_MSG_SERVER_GOODBYE,
    VMXDECK_MSG_AUTH_RESULT,
    VMXDECK_MSG_DEVICE_ADDED,
    VMXDECK_MSG_DEVICE_REMOVED,
    VMXDECK_MSG_DEVICE_UPDATED,
    VMXDECK_MSG_SESSION_ADDED,
    VMXDECK_MSG_SESSION_REMOVED,
    VMXDECK_MSG_SESSION_UPDATED,
    VMXDECK_MSG_PEAK_BATCH,
};

struct TxCapture
{
    vmxDeckFrameDecoder_t         decoder{};
    std::vector<vmxDeckMessage_t> sent;
    bool                          bAllowTx = true;

    TxCapture()
    {
        vmxDeckFrameDecoderInit(&decoder);
    }

    static bool txFn(
        const uint8_t *pFrame,
        size_t         frameLen,
        void          *pUser
    )
    {
        auto *pSelf = static_cast<TxCapture *>(pUser);
        if ((pFrame == nullptr) || (frameLen == 0U))
        {
            std::abort();
        }
        const size_t before = pSelf->sent.size();
        vmxDeckFrameDecoderFeed(
            &pSelf->decoder, pFrame, frameLen,
            [](const uint8_t *pPkt, size_t pktLen, void *pUd)
            {
                auto            *pCap = static_cast<TxCapture *>(pUd);
                vmxDeckMessage_t msg{};
                if (vmxDeckDecodePacket(pPkt, pktLen, &msg) !=
                    VMXDECK_STATUS_OK)
                {
                    std::abort();
                }
                vmxdeck::fuzz::checkDecodedInvariants(msg, pktLen);
                pCap->sent.push_back(msg);
            },
            pSelf
        );
        if ((pSelf->sent.size() != before + 1U) ||
            (pSelf->decoder.frame.crcErrors != 0U) ||
            (pSelf->decoder.frame.cobsErrors != 0U) ||
            (pSelf->decoder.frame.lengthErrors != 0U) ||
            (pSelf->decoder.frame.overflowErrors != 0U))
        {
            std::abort();
        }
        return pSelf->bAllowTx;
    }
};

void
checkItemsAndSelection
(
    const vmxDeckClientState_t &state
)
{
    for (uint8_t i = 0U; i < state.itemCount; ++i)
    {
        const auto &item = state.items[i];
        if (item.bIsDevice)
        {
            if ((item.slot >= state.deviceCount) ||
                (state.devices[item.slot].handle != item.handle))
            {
                std::abort();
            }
        }
        else if ((item.slot >= state.sessionCount) ||
                 (state.sessions[item.slot].handle != item.handle))
        {
            std::abort();
        }
    }

    vmxDeckClientItemRef_t sel{};
    const bool bHasSel = vmxDeckClientStateGetSelected(&state, &sel);
    if (state.bSnapshotInProgress)
    {
        return;
    }
    if (state.itemCount == 0U)
    {
        if (state.bHasSelection || bHasSel)
        {
            std::abort();
        }
        return;
    }
    if (!state.bHasSelection || !bHasSel ||
        (state.selectedIndex >= state.itemCount) ||
        (sel.bIsDevice != state.bSelectedIsDevice) ||
        (sel.handle != state.selectedHandle) ||
        (state.items[state.selectedIndex].handle != state.selectedHandle) ||
        (state.items[state.selectedIndex].bIsDevice != state.bSelectedIsDevice))
    {
        std::abort();
    }
}

void
checkProtoAndStateInvariants
(
    const vmxDeckClientProto_t &proto,
    const vmxDeckClientState_t &state
)
{
    if ((state.deviceCount > VMXDECK_CLIENT_MAX_DEVICES) ||
        (state.sessionCount > VMXDECK_CLIENT_MAX_SESSIONS) ||
        (state.itemCount > VMXDECK_CLIENT_MAX_ITEMS))
    {
        std::abort();
    }

    for (uint8_t i = 0U; i < state.deviceCount; ++i)
    {
        const auto &d = state.devices[i];
        if ((d.volume > VMXDECK_UQ1_15_ONE) || (d.peak > VMXDECK_UQ1_15_ONE) ||
            (d.peakHold > VMXDECK_UQ1_15_ONE))
        {
            std::abort();
        }
        vmxdeck::fuzz::checkNameInvariants(d.name, d.nameLen);
    }

    for (uint8_t i = 0U; i < state.sessionCount; ++i)
    {
        const auto &s = state.sessions[i];
        if ((s.volume > VMXDECK_UQ1_15_ONE) || (s.peak > VMXDECK_UQ1_15_ONE) ||
            (s.peakHold > VMXDECK_UQ1_15_ONE))
        {
            std::abort();
        }
        vmxdeck::fuzz::checkNameInvariants(s.name, s.nameLen);
    }

    checkItemsAndSelection(state);

    vmxDeckClientDiag_t diag{};
    vmxDeckClientProtoGetDiag(&proto, &diag);
    if ((diag.linkState != proto.linkState) ||
        (diag.rxFrames != proto.decoder.frame.framesOk) ||
        (diag.rxCrcErrors != proto.decoder.frame.crcErrors))
    {
        std::abort();
    }
}

void
feedHostileServerFrame
(
    FuzzedDataProvider   &fdp,
    vmxDeckClientProto_t &proto,
    uint32_t              nowMs
)
{
    vmxDeckMessage_t msg = vmxdeck::fuzz::buildFuzzedMessage(fdp, true);
    if (fdp.ConsumeBool())
    {
        msg.header.msgType = kServerMsgTypes[fdp.ConsumeIntegralInRange<size_t>(
            0U, kServerMsgTypes.size() - 1U
        )];
        msg.header.version = VMXDECK_PROTOCOL_VERSION;
        if (!vmxdeck::fuzz::populateControlBody(fdp, msg, true))
        {
            vmxdeck::fuzz::populateStateAndCommandBody(fdp, msg, true);
        }
    }

    if ((msg.header.msgType == VMXDECK_MSG_DEVICE_ADDED) &&
        (msg.body.deviceAdded.deviceHandle == VMXDECK_INVALID_HANDLE))
    {
        msg.body.deviceAdded.deviceHandle =
            fdp.ConsumeIntegralInRange<uint16_t>(1U, 16U);
    }
    if ((msg.header.msgType == VMXDECK_MSG_SESSION_ADDED) &&
        (msg.body.sessionAdded.sessionHandle == VMXDECK_INVALID_HANDLE))
    {
        msg.body.sessionAdded.sessionHandle =
            fdp.ConsumeIntegralInRange<uint16_t>(1U, 40U);
    }

    std::array<uint8_t, VMXDECK_MAX_ENCODED_FRAME_SIZE> frame{};
    size_t                                              frameLen = 0U;
    if (vmxDeckEncodeMessage(&msg, frame.data(), frame.size(), &frameLen) !=
        VMXDECK_STATUS_OK)
    {
        return;
    }

    // Damage roughly one in eight encoded frames.
    if ((frameLen > 0U) && (fdp.ConsumeIntegralInRange<uint8_t>(0U, 7U) == 0U))
    {
        const auto idx  = fdp.ConsumeIntegralInRange<size_t>(0U, frameLen - 1U);
        frame[idx]     ^= fdp.ConsumeIntegralInRange<uint8_t>(1U, 0xFFU);
    }

    size_t pos = 0U;
    while (pos < frameLen)
    {
        const auto chunk = fdp.ConsumeIntegralInRange<size_t>(
            1U, std::min<size_t>(32U, frameLen - pos)
        );
        (void)vmxDeckClientProtoFeedBytes(&proto, &frame[pos], chunk, nowMs);
        pos += chunk;
    }
}

void
stepTickWithTimeoutCheck
(
    vmxDeckClientProto_t       &proto,
    const vmxDeckClientState_t &state,
    TxCapture                  &tx,
    uint32_t                    nowMs
)
{
    const bool     bWasConnected  = (proto.linkState == VMXDECK_LINK_SYNCING) ||
                                    (proto.linkState == VMXDECK_LINK_READY);
    const bool     bRxSeen        = proto.bRxSeen;
    const uint32_t lastRxMs       = proto.lastRxMs;
    const uint32_t prevReconnects = proto.diag.reconnects;
    const size_t   prevSent       = tx.sent.size();

    const bool bChanged = vmxDeckClientProtoTick(&proto, nowMs);
    if (bWasConnected && bRxSeen &&
        ((nowMs - lastRxMs) >= VMXDECK_CLIENT_LINK_TIMEOUT_MS))
    {
        if (!bChanged || (proto.linkState != VMXDECK_LINK_HANDSHAKING) ||
            (state.deviceCount != 0U) || (state.sessionCount != 0U) ||
            (state.itemCount != 0U) || state.bHasSelection ||
            (proto.diag.reconnects != prevReconnects + 1U) || proto.bRxSeen)
        {
            std::abort();
        }
        if (tx.bAllowTx &&
            ((tx.sent.size() <= prevSent) ||
             (tx.sent.back().header.msgType != VMXDECK_MSG_CLIENT_HELLO)))
        {
            std::abort();
        }
    }
}

/** @brief Asks for a volume. One that still waits for another item has to be
 *         sent first: the user set it. */
void
requestVolumeAndCheck
(
    vmxDeckClientProto_t &proto,
    const TxCapture      &tx,
    bool                  bIsDevice,
    uint16_t              handle,
    uint16_t              volume,
    uint32_t              nowMs
)
{
    const bool    bMustSend  = proto.bVolPending &&
                               (handle != VMXDECK_INVALID_HANDLE) &&
                               (proto.linkState == VMXDECK_LINK_READY) &&
                               ((proto.bVolPendingIsDevice != bIsDevice) ||
                                (proto.volPendingHandle != handle));
    const uint8_t oldType    = proto.bVolPendingIsDevice
                                   ? VMXDECK_MSG_SET_DEVICE_VOLUME
                                   : VMXDECK_MSG_SET_SESSION_VOLUME;
    const auto    oldHandle  = proto.volPendingHandle;
    const auto    oldVolume  = proto.volPendingValue;
    const size_t  sentBefore = tx.sent.size();

    vmxDeckClientProtoRequestVolume(&proto, bIsDevice, handle, volume, nowMs);
    if (!bMustSend)
    {
        return;
    }
    if (tx.sent.size() <= sentBefore)
    {
        std::abort();
    }
    const auto &msg = tx.sent[sentBefore];
    if ((msg.header.msgType != oldType) ||
        (msg.body.setVolume.handle != oldHandle) ||
        (msg.body.setVolume.volume != oldVolume))
    {
        std::abort();
    }
}

void
exerciseSendApi
(
    FuzzedDataProvider   &fdp,
    vmxDeckClientProto_t &proto,
    const TxCapture      &tx,
    uint32_t              nowMs
)
{
    switch (fdp.ConsumeIntegralInRange<uint8_t>(0U, 10U))
    {
        case 0U: (void)vmxDeckClientProtoRequestHelloNow(&proto, nowMs); break;
        case 1U:
        {
            const bool bDev = fdp.ConsumeBool();
            const auto h    = fdp.ConsumeIntegralInRange<uint16_t>(0U, 40U);
            const auto vol  = fdp.ConsumeIntegral<uint16_t>();
            requestVolumeAndCheck(proto, tx, bDev, h, vol, nowMs);
            break;
        }
        case 2U:
            (void)vmxDeckClientProtoSendMute(
                &proto, fdp.ConsumeBool(),
                fdp.ConsumeIntegralInRange<uint16_t>(0U, 40U), fdp.ConsumeBool()
            );
            break;
        case 3U:
            (void)vmxDeckClientProtoSendPeakPeriod(
                &proto, fdp.ConsumeIntegral<uint16_t>()
            );
            break;
        case 4U:
            vmxDeckClientProtoSetCapabilities(
                &proto, fdp.ConsumeIntegral<uint32_t>()
            );
            break;
        case 5U:
            vmxDeckClientProtoSetVersions(
                &proto, fdp.ConsumeIntegral<uint32_t>(),
                fdp.ConsumeIntegral<uint32_t>()
            );
            break;
        case 6U:
            vmxDeckClientProtoSetBoard(&proto, fdp.ConsumeIntegral<uint32_t>());
            break;
        case 7U: (void)vmxDeckClientProtoSendSnapshotRequest(&proto); break;
        case 8U:
        {
            std::array<uint8_t, VMXDECK_TOKEN_SIZE> tok{};
            const auto bytes = fdp.ConsumeBytes<uint8_t>(VMXDECK_TOKEN_SIZE);
            std::ranges::copy(bytes, tok.begin());
            (void)vmxDeckClientProtoSendAuth(&proto, tok.data(), nowMs);
            break;
        }
        case 9U:
        {
            const auto name = fdp.ConsumeRandomLengthString(80U);
            (void)vmxDeckClientProtoSendPair(
                &proto, fdp.ConsumeIntegral<uint32_t>(), name.data(),
                name.size(), nowMs
            );
            break;
        }
        default:
        {
            const auto name = fdp.ConsumeRandomLengthString(80U);
            if (fdp.ConsumeBool())
            {
                (void)vmxDeckClientProtoSendPairRequest(
                    &proto, name.data(), name.size()
                );
            }
            else
            {
                (void)vmxDeckClientProtoSendPing(&proto, nowMs);
            }
            break;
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

    vmxDeckClientState_t state{};
    vmxDeckClientStateInit(&state);

    TxCapture            tx;
    vmxDeckClientProto_t proto{};
    vmxDeckClientProtoInit(&proto, &state, &TxCapture::txFn, &tx);

    // Bias half the runs near UINT32_MAX to exercise 32-bit time wrap-around.
    uint32_t nowMs =
        fdp.ConsumeBool()
            ? (UINT32_MAX - fdp.ConsumeIntegralInRange<uint32_t>(0U, 4096U))
            : fdp.ConsumeIntegral<uint32_t>();

    const auto ops = fdp.ConsumeIntegralInRange<size_t>(1U, 48U);
    for (size_t i = 0U; (i < ops) && (fdp.remaining_bytes() > 0U); ++i)
    {
        tx.bAllowTx   = !fdp.ConsumeBool() || fdp.ConsumeBool();
        const auto op = fdp.ConsumeIntegralInRange<uint8_t>(0U, 5U);
        if (op == 0U)
        {
            const auto len = fdp.ConsumeIntegralInRange<size_t>(0U, 256U);
            const auto raw = fdp.ConsumeBytes<uint8_t>(len);
            (void)vmxDeckClientProtoFeedBytes(
                &proto, raw.empty() ? nullptr : raw.data(), raw.size(), nowMs
            );
        }
        else if ((op == 1U) || (op == 2U))
        {
            feedHostileServerFrame(fdp, proto, nowMs);
        }
        else if (op == 3U)
        {
            nowMs += fdp.ConsumeIntegralInRange<uint32_t>(0U, 3000U);
            stepTickWithTimeoutCheck(proto, state, tx, nowMs);
        }
        else if (op == 4U)
        {
            const auto prevState      = proto.linkState;
            const auto prevReconnects = proto.diag.reconnects;
            const bool bDown = vmxDeckClientProtoNotifyLinkDown(&proto, nowMs);
            if ((bDown != (prevState != VMXDECK_LINK_DISCONNECTED)) ||
                (proto.linkState != VMXDECK_LINK_DISCONNECTED) ||
                (state.deviceCount != 0U) || (state.sessionCount != 0U) ||
                (state.itemCount != 0U) || state.bHasSelection)
            {
                std::abort();
            }
            const bool bWasActive = (prevState == VMXDECK_LINK_SYNCING) ||
                                    (prevState == VMXDECK_LINK_READY);
            if (bWasActive && (proto.diag.reconnects != prevReconnects + 1U))
            {
                std::abort();
            }
        }
        else
        {
            exerciseSendApi(fdp, proto, tx, nowMs);
        }
        checkProtoAndStateInvariants(proto, state);
    }

    // If still connected, verify silence past LINK_TIMEOUT_MS drops the link.
    if (((proto.linkState == VMXDECK_LINK_SYNCING) ||
         (proto.linkState == VMXDECK_LINK_READY)) &&
        proto.bRxSeen)
    {
        nowMs = proto.lastRxMs + VMXDECK_CLIENT_LINK_TIMEOUT_MS;
        stepTickWithTimeoutCheck(proto, state, tx, nowMs);
        checkProtoAndStateInvariants(proto, state);
    }
    return 0;
}
