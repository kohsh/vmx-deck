/**
 * @file df13_web_client.cpp
 * @brief DF-13 fuzzer: native `vmxdeck_web_client` C boundary checks for
 *        out-of-bounds buffer lengths, `AUTH_RESULT` token invariants, and
 *        secure channel state.
 */

/* ==== Application Includes ================================================ */
#include "WireFuzzSupport.h"

/* ==== Library Includes ==================================================== */
#include <embr/link/channel/channel.h>
#include <embr/link/pairing/HostKey.h>
#include <fuzzer/FuzzedDataProvider.h>
#include <vmxdeck/client_core/client_proto.h>
#include <vmxdeck/client_core/client_state.h>
#include <vmxdeck/secure_identity/secure_identity.h>
#include <vmxdeck/web_client/web_client.h>
#include <vmxdeck/wire_protocol/codec.h>
#include <vmxdeck/wire_protocol/frame.h>
#include <vmxdeck/wire_protocol/vmx_serial_if.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <vector>

namespace
{

std::vector<uint8_t>
encodeFrame
(
    const vmxDeckMessage_t &msg
)
{
    std::array<uint8_t, VMXDECK_MAX_ENCODED_FRAME_SIZE> buf{};
    size_t                                              len = 0U;
    if (vmxDeckEncodeMessage(&msg, buf.data(), buf.size(), &len) !=
        VMXDECK_STATUS_OK)
    {
        return {};
    }
    return {buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(len)};
}

bool
isNonZeroToken
(
    const uint8_t *pToken
)
{
    for (size_t i = 0U; i < VMXDECK_TOKEN_SIZE; ++i)
    {
        if (pToken[i] != 0U)
        {
            return true;
        }
    }
    return false;
}

void
feedBytesToWebClient
(
    vmxDeckWebClient_t         *pClient,
    const std::vector<uint8_t> &bytes,
    uint32_t                    nowMs
)
{
    const uint32_t cap = vmxDeckWebClientRxCapacity();
    for (size_t pos = 0U; pos < bytes.size(); pos += cap)
    {
        const auto chunk =
            static_cast<uint32_t>(std::min<size_t>(cap, bytes.size() - pos));
        std::memcpy(vmxDeckWebClientRxBuffer(pClient), &bytes[pos], chunk);
        (void)vmxDeckWebClientFeed(pClient, chunk, nowMs);
    }
}

/** @brief Verifies `vmxDeckWebClientFeed()` refuses lengths past `RxBuffer`
 *         even when a valid `PING` sits immediately after `rx[]` in `tx[]`. */
void
verifyRxLengthClamping
(
    FuzzedDataProvider &fdp
)
{
    vmxDeckWebClient_t *pProbe = vmxDeckWebClientCreate();
    if (pProbe == nullptr)
    {
        std::abort();
    }

    vmxDeckWebClientLinkUp(pProbe, 100U);
    vmxDeckWebClientTxClear(pProbe);

    vmxDeckMessage_t srvHello{};
    srvHello.header.version                = VMXDECK_PROTOCOL_VERSION;
    srvHello.header.msgType                = VMXDECK_MSG_SERVER_HELLO;
    srvHello.body.serverHello.maxFrameSize = VMXDECK_MAX_ENCODED_FRAME_SIZE;
    srvHello.body.serverHello.sessionEpoch = 1U;
    feedBytesToWebClient(pProbe, encodeFrame(srvHello), 110U);

    vmxDeckMessage_t snapBegin{};
    snapBegin.header.version                = VMXDECK_PROTOCOL_VERSION;
    snapBegin.header.msgType                = VMXDECK_MSG_SNAPSHOT_BEGIN;
    snapBegin.body.snapshotBegin.snapshotId = 1U;
    feedBytesToWebClient(pProbe, encodeFrame(snapBegin), 112U);

    vmxDeckMessage_t snapEnd{};
    snapEnd.header.version              = VMXDECK_PROTOCOL_VERSION;
    snapEnd.header.msgType              = VMXDECK_MSG_SNAPSHOT_END;
    snapEnd.body.snapshotEnd.snapshotId = 1U;
    feedBytesToWebClient(pProbe, encodeFrame(snapEnd), 114U);
    vmxDeckWebClientTxClear(pProbe);

    // Queue a PING inside `tx[]` (placed right after `rx[]`).
    (void)vmxDeckWebClientTick(pProbe, 114U + VMXDECK_CLIENT_PING_INTERVAL_MS);
    const uint32_t queuedTx = vmxDeckWebClientTxSize(pProbe);
    if (queuedTx == 0U)
    {
        std::abort();
    }

    // Zero `rx[]`, then ask `Feed()` to read past `RxCapacity()`.
    const uint32_t cap = vmxDeckWebClientRxCapacity();
    std::memset(vmxDeckWebClientRxBuffer(pProbe), 0, cap);
    const auto overLen =
        cap + fdp.ConsumeIntegralInRange<uint32_t>(1U, cap * 2U);
    (void)vmxDeckWebClientFeed(pProbe, overLen, 700U);

    if (vmxDeckWebClientTxSize(pProbe) != queuedTx)
    {
        std::abort();
    }
    vmxDeckWebClientDestroy(pProbe);
}

void
checkDecodedTxFrames
(
    const vmxDeckWebClient_t *pClient
)
{
    const uint8_t *pTx   = vmxDeckWebClientTxData(pClient);
    const uint32_t txLen = vmxDeckWebClientTxSize(pClient);
    if ((txLen == 0U) ||
        (vmxDeckWebClientSecureState(pClient) != VMXDECK_WEB_SECURE_OFF))
    {
        return;
    }

    vmxDeckFrameDecoder_t         dec{};
    std::vector<vmxDeckMessage_t> msgs;
    vmxDeckFrameDecoderInit(&dec);
    vmxDeckFrameDecoderFeed(
        &dec, pTx, txLen,
        [](const uint8_t *pPkt, size_t pktLen, void *pUd)
        {
            auto *pOut = static_cast<std::vector<vmxDeckMessage_t> *>(pUd);
            vmxDeckMessage_t msg{};
            if (vmxDeckDecodePacket(pPkt, pktLen, &msg) != VMXDECK_STATUS_OK)
            {
                std::abort();
            }
            vmxdeck::fuzz::checkDecodedInvariants(msg, pktLen);
            pOut->push_back(msg);
        },
        &msgs
    );
    if ((dec.frame.crcErrors != 0U) || (dec.frame.cobsErrors != 0U) ||
        (dec.frame.lengthErrors != 0U))
    {
        std::abort();
    }
    for (const auto &m : msgs)
    {
        if (((m.header.msgType == VMXDECK_MSG_PAIR) ||
             (m.header.msgType == VMXDECK_MSG_PAIR_REQUEST)) &&
            (static_cast<size_t>(m.body.pair.nameLen) > VMXDECK_MAX_NAME_LEN))
        {
            std::abort();
        }
    }
}

void
checkGettersBounds
(
    const vmxDeckWebClient_t *pClient
)
{
    const uint32_t devs = vmxDeckWebClientDeviceCount(pClient);
    const uint32_t sess = vmxDeckWebClientSessionCount(pClient);
    if ((devs > VMXDECK_CLIENT_MAX_DEVICES) ||
        (sess > VMXDECK_CLIENT_MAX_SESSIONS))
    {
        std::abort();
    }
    for (uint32_t i = 0U; i < devs; ++i)
    {
        const float v = vmxDeckWebClientDeviceVolume(pClient, i);
        const float p = vmxDeckWebClientDevicePeak(pClient, i);
        if (!(v >= 0.0F) || !(v <= 1.0F) || !(p >= 0.0F) || !(p <= 1.0F) ||
            (vmxDeckWebClientDeviceName(pClient, i) == nullptr))
        {
            std::abort();
        }
    }
    for (uint32_t i = 0U; i < sess; ++i)
    {
        const float v = vmxDeckWebClientSessionVolume(pClient, i);
        const float p = vmxDeckWebClientSessionPeak(pClient, i);
        if (!(v >= 0.0F) || !(v <= 1.0F) || !(p >= 0.0F) || !(p <= 1.0F) ||
            (vmxDeckWebClientSessionName(pClient, i) == nullptr))
        {
            std::abort();
        }
    }

    // Out-of-range reads must return harmless defaults.
    for (const uint32_t badIdx : {devs, devs + 1U, UINT32_MAX})
    {
        if ((vmxDeckWebClientDeviceHandle(pClient, badIdx) != 0U) ||
            (vmxDeckWebClientDeviceName(pClient, badIdx)[0] != '\0') ||
            (vmxDeckWebClientDeviceVolume(pClient, badIdx) != 0.0F) ||
            (vmxDeckWebClientDevicePeak(pClient, badIdx) != 0.0F) ||
            vmxDeckWebClientDeviceMuted(pClient, badIdx) ||
            vmxDeckWebClientDeviceIsDefault(pClient, badIdx))
        {
            std::abort();
        }
    }
    for (const uint32_t badIdx : {sess, sess + 1U, UINT32_MAX})
    {
        if ((vmxDeckWebClientSessionHandle(pClient, badIdx) != 0U) ||
            (vmxDeckWebClientSessionDevice(pClient, badIdx) != 0U) ||
            (vmxDeckWebClientSessionName(pClient, badIdx)[0] != '\0') ||
            (vmxDeckWebClientSessionVolume(pClient, badIdx) != 0.0F) ||
            (vmxDeckWebClientSessionPeak(pClient, badIdx) != 0.0F) ||
            vmxDeckWebClientSessionMuted(pClient, badIdx) ||
            vmxDeckWebClientSessionControllable(pClient, badIdx) ||
            vmxDeckWebClientSessionIsSystemSounds(pClient, badIdx))
        {
            std::abort();
        }
    }
}

void
exerciseSecureHandshake
(
    FuzzedDataProvider &fdp,
    vmxDeckWebClient_t *pClient,
    uint32_t            nowMs
)
{
    const auto rnd = fdp.ConsumeBytes<uint8_t>(EMBR_LINK_CHANNEL_KEY_SIZE);
    std::memset(
        vmxDeckWebClientRandomBuffer(pClient), 0, EMBR_LINK_CHANNEL_KEY_SIZE
    );
    std::ranges::copy(rnd, vmxDeckWebClientRandomBuffer(pClient));

    const auto pHostKey  = embr::link::HostKey::fromSecret({9U, 8U, 7U, 6U});
    const bool bPinned   = fdp.ConsumeBool();
    const bool bWrongPin = bPinned && fdp.ConsumeBool();
    std::array<uint8_t, EMBR_LINK_CHANNEL_FINGERPRINT_SIZE> fp{};
    embrLinkChannelFingerprint(pHostKey->publicKey().data(), fp.data());
    if (bWrongPin)
    {
        fp[fdp.ConsumeIntegralInRange<size_t>(0U, fp.size() - 1U)] ^=
            fdp.ConsumeIntegralInRange<uint8_t>(1U, 0xFFU);
    }
    std::memcpy(vmxDeckWebClientHostKeyBuffer(pClient), fp.data(), fp.size());

    checkDecodedTxFrames(pClient);
    vmxDeckWebClientTxClear(pClient);

    vmxDeckWebClientSecureStart(pClient, bPinned);
    if (vmxDeckWebClientSecureState(pClient) != VMXDECK_WEB_SECURE_HANDSHAKING)
    {
        std::abort();
    }

    if (fdp.ConsumeBool() && (vmxDeckWebClientTxSize(pClient) >=
                              EMBR_LINK_CHANNEL_CLIENT_HELLO_SIZE))
    {
        embrLinkChannel_t srvChannel{};
        const auto        srvRnd =
            fdp.ConsumeBytes<uint8_t>(EMBR_LINK_CHANNEL_KEY_SIZE);
        std::array<uint8_t, EMBR_LINK_CHANNEL_KEY_SIZE> srvRndArr{};
        std::ranges::copy(srvRnd, srvRndArr.begin());
        embrLinkChannelInitHost(
            &srvChannel, &vmxDeckSecureIdentity, pHostKey->secret().data(),
            srvRndArr.data()
        );
        const uint8_t       *pTx = vmxDeckWebClientTxData(pClient);
        const uint32_t       txN = vmxDeckWebClientTxSize(pClient);
        std::vector<uint8_t> srvHello;
        const auto onWire = [](const uint8_t *pWire, size_t wireLen, void *pUd)
        {
            auto *pOut = static_cast<std::vector<uint8_t> *>(pUd);
            pOut->insert(pOut->end(), pWire, pWire + wireLen);
        };
        (void)embrLinkChannelFeed(
            &srvChannel, pTx + (txN - EMBR_LINK_CHANNEL_CLIENT_HELLO_SIZE),
            EMBR_LINK_CHANNEL_CLIENT_HELLO_SIZE, nullptr, onWire, &srvHello
        );
        vmxDeckWebClientTxClear(pClient);

        if (!srvHello.empty())
        {
            feedBytesToWebClient(pClient, srvHello, nowMs);
            const uint32_t expected = bWrongPin
                                          ? VMXDECK_WEB_SECURE_WRONG_HOST
                                          : VMXDECK_WEB_SECURE_ESTABLISHED;
            if (vmxDeckWebClientSecureState(pClient) != expected)
            {
                std::abort();
            }
            if (bWrongPin && (vmxDeckWebClientTxSize(pClient) != 0U))
            {
                std::abort();
            }
        }
        embrLinkChannelWipe(&srvChannel);
    }
}

struct WebClientStateTrack
{
    uint32_t              nowMs               = 100U;
    bool                  bValidAuthResultFed = false;
    std::vector<uint8_t>  expectedToken;
    vmxDeckFrameDecoder_t shadowDecoder{};
};

void
trackPlaintextRx
(
    WebClientStateTrack &track,
    const uint8_t       *pData,
    size_t               len
)
{
    vmxDeckFrameDecoderFeed(
        &track.shadowDecoder, pData, len,
        [](const uint8_t *pPkt, size_t pktLen, void *pUd)
        {
            auto            *pTrack = static_cast<WebClientStateTrack *>(pUd);
            vmxDeckMessage_t msg{};
            if (vmxDeckDecodePacket(pPkt, pktLen, &msg) != VMXDECK_STATUS_OK)
            {
                return;
            }
            if ((msg.header.msgType == VMXDECK_MSG_AUTH_RESULT) &&
                (msg.body.authResult.status == VMXDECK_STATUS_OK) &&
                isNonZeroToken(msg.body.authResult.token))
            {
                pTrack->bValidAuthResultFed = true;
                std::copy_n(
                    msg.body.authResult.token, VMXDECK_TOKEN_SIZE,
                    pTrack->expectedToken.begin()
                );
            }
            else if (msg.header.msgType == VMXDECK_MSG_SERVER_GOODBYE)
            {
                vmxDeckFrameDecoderReset(&pTrack->shadowDecoder);
            }
        },
        &track
    );
}

void
stepFeedRawOrAuthResult
(
    FuzzedDataProvider  &fdp,
    vmxDeckWebClient_t  *pClient,
    WebClientStateTrack &track,
    uint8_t              op,
    uint32_t             rxCap
)
{
    if (op == 2U)
    {
        const auto fillLen = fdp.ConsumeIntegralInRange<uint32_t>(0U, rxCap);
        const auto raw     = fdp.ConsumeBytes<uint8_t>(fillLen);
        std::memcpy(vmxDeckWebClientRxBuffer(pClient), raw.data(), raw.size());
        const auto passedLen =
            fdp.ConsumeBool()
                ? static_cast<uint32_t>(raw.size())
                : fdp.ConsumeIntegralInRange<uint32_t>(rxCap + 1U, UINT32_MAX);
        if (vmxDeckWebClientSecureState(pClient) == VMXDECK_WEB_SECURE_OFF)
        {
            trackPlaintextRx(
                track, vmxDeckWebClientRxBuffer(pClient),
                std::min<uint32_t>(passedLen, rxCap)
            );
        }
        (void)vmxDeckWebClientFeed(pClient, passedLen, track.nowMs);
        return;
    }

    vmxDeckMessage_t msg = vmxdeck::fuzz::buildFuzzedMessage(fdp, true);
    if (fdp.ConsumeBool())
    {
        msg.header.msgType         = VMXDECK_MSG_AUTH_RESULT;
        msg.header.version         = VMXDECK_PROTOCOL_VERSION;
        msg.body.authResult.status = fdp.ConsumeBool()
                                         ? VMXDECK_STATUS_OK
                                         : VMXDECK_STATUS_ERR_UNAUTHORIZED;
        const auto tok = fdp.ConsumeBytes<uint8_t>(VMXDECK_TOKEN_SIZE);
        std::memset(msg.body.authResult.token, 0, VMXDECK_TOKEN_SIZE);
        std::ranges::copy(tok, std::begin(msg.body.authResult.token));
    }
    const auto frame = encodeFrame(msg);
    if (frame.empty())
    {
        return;
    }
    if (vmxDeckWebClientSecureState(pClient) == VMXDECK_WEB_SECURE_OFF)
    {
        trackPlaintextRx(track, frame.data(), frame.size());
    }
    feedBytesToWebClient(pClient, frame, track.nowMs);
}

void
stepPairingOrControlOp
(
    FuzzedDataProvider        &fdp,
    vmxDeckWebClient_t        *pClient,
    const WebClientStateTrack &track,
    uint8_t                    op,
    uint32_t                   nameCap
)
{
    if (op == 4U)
    {
        const auto name    = fdp.ConsumeRandomLengthString(nameCap + 32U);
        const auto copyLen = std::min<size_t>(name.size(), nameCap);
        std::memcpy(vmxDeckWebClientNameBuffer(pClient), name.data(), copyLen);
        const auto passedLen = fdp.ConsumeBool()
                                   ? static_cast<uint32_t>(copyLen)
                                   : fdp.ConsumeIntegralInRange<uint32_t>(
                                         nameCap + 1U, UINT32_MAX
                                     );
        if (fdp.ConsumeBool())
        {
            (void)vmxDeckWebClientPair(
                pClient, fdp.ConsumeIntegral<uint32_t>(), passedLen, track.nowMs
            );
        }
        else
        {
            (void)vmxDeckWebClientRequestPairing(pClient, passedLen);
        }
        checkDecodedTxFrames(pClient);
        return;
    }

    const uint32_t secState = vmxDeckWebClientSecureState(pClient);
    if ((secState == VMXDECK_WEB_SECURE_WRONG_HOST) ||
        (secState == VMXDECK_WEB_SECURE_FAILED))
    {
        const uint32_t txBefore = vmxDeckWebClientTxSize(pClient);
        vmxDeckWebClientSetVolume(pClient, true, 1U, 0.5F, track.nowMs);
        if (vmxDeckWebClientTxSize(pClient) != txBefore)
        {
            std::abort();
        }
        return;
    }

    const float vol = fdp.ConsumeBool()
                          ? std::numeric_limits<float>::quiet_NaN()
                          : (static_cast<float>(
                                 fdp.ConsumeIntegralInRange<int32_t>(-200, 400)
                             ) /
                             100.0F);
    vmxDeckWebClientSetVolume(
        pClient, fdp.ConsumeBool(), fdp.ConsumeIntegral<uint32_t>(), vol,
        track.nowMs
    );
    (void)vmxDeckWebClientSetMute(
        pClient, fdp.ConsumeBool(), fdp.ConsumeIntegral<uint32_t>(),
        fdp.ConsumeBool()
    );
    (void)vmxDeckWebClientSetPeakPeriod(
        pClient, fdp.ConsumeIntegral<uint32_t>()
    );
}

void
stepWebClientOp
(
    FuzzedDataProvider  &fdp,
    vmxDeckWebClient_t  *pClient,
    WebClientStateTrack &track,
    uint32_t             rxCap,
    uint32_t             nameCap
)
{
    const auto op = fdp.ConsumeIntegralInRange<uint8_t>(0U, 10U);
    switch (op)
    {
        case 0U: vmxDeckWebClientLinkUp(pClient, track.nowMs); break;
        case 1U:
            vmxDeckWebClientLinkDown(pClient, track.nowMs);
            vmxDeckFrameDecoderReset(&track.shadowDecoder);
            break;
        case 2U:
        case 3U: stepFeedRawOrAuthResult(fdp, pClient, track, op, rxCap); break;
        case 4U:
        case 8U:
            stepPairingOrControlOp(fdp, pClient, track, op, nameCap);
            break;
        case 5U:
        {
            const auto tok = fdp.ConsumeBytes<uint8_t>(VMXDECK_TOKEN_SIZE);
            std::memset(
                vmxDeckWebClientCredentialBuffer(pClient), 0, VMXDECK_TOKEN_SIZE
            );
            std::ranges::copy(tok, vmxDeckWebClientCredentialBuffer(pClient));
            (void)vmxDeckWebClientAuthenticate(pClient, track.nowMs);
            break;
        }
        case 6U: exerciseSecureHandshake(fdp, pClient, track.nowMs); break;
        case 7U:
        {
            const uint32_t linkBefore = vmxDeckWebClientLinkState(pClient);
            track.nowMs += fdp.ConsumeIntegralInRange<uint32_t>(0U, 2000U);
            (void)vmxDeckWebClientTick(pClient, track.nowMs);
            if (((linkBefore == VMXDECK_LINK_SYNCING) ||
                 (linkBefore == VMXDECK_LINK_READY)) &&
                (vmxDeckWebClientLinkState(pClient) < VMXDECK_LINK_SYNCING))
            {
                vmxDeckFrameDecoderReset(&track.shadowDecoder);
            }
            break;
        }
        case 9U:
            checkDecodedTxFrames(pClient);
            vmxDeckWebClientTxClear(pClient);
            break;
        default:
            if (vmxDeckWebClientTakeIssuedToken(pClient))
            {
                if (!track.bValidAuthResultFed ||
                    (std::memcmp(
                         vmxDeckWebClientCredentialBuffer(pClient),
                         track.expectedToken.data(), VMXDECK_TOKEN_SIZE
                     ) != 0))
                {
                    std::abort();
                }
                track.bValidAuthResultFed = false;
                if (vmxDeckWebClientTakeIssuedToken(pClient))
                {
                    std::abort();
                }
            }
            break;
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
    verifyRxLengthClamping(fdp);

    vmxDeckWebClient_t *pClient = vmxDeckWebClientCreate();
    if (pClient == nullptr)
    {
        std::abort();
    }

    WebClientStateTrack track;
    track.expectedToken.assign(VMXDECK_TOKEN_SIZE, 0U);
    vmxDeckFrameDecoderInit(&track.shadowDecoder);
    const uint32_t rxCap   = vmxDeckWebClientRxCapacity();
    const uint32_t nameCap = vmxDeckWebClientNameCapacity();
    const auto     ops     = fdp.ConsumeIntegralInRange<size_t>(1U, 36U);

    for (size_t i = 0U; (i < ops) && (fdp.remaining_bytes() > 0U); ++i)
    {
        stepWebClientOp(fdp, pClient, track, rxCap, nameCap);
        checkGettersBounds(pClient);
    }

    if (vmxDeckWebClientTakeIssuedToken(pClient) && !track.bValidAuthResultFed)
    {
        std::abort();
    }
    vmxDeckWebClientDestroy(pClient);
    return 0;
}
