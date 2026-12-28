/**
 * @file df12_client_ui.cpp
 * @brief DF-12 fuzzer: `vmxDeckUiRender()`, `vmxDeckUiPeakDirtyMask()`, and
 *        `vmxDeckClientAppHandleInput()` across all supported panel sizes with
 *        leading/trailing buffer guard words.
 */

/* ==== Library Includes ==================================================== */
#include <fuzzer/FuzzedDataProvider.h>
#include <vmxdeck/board/spec.h>
#include <vmxdeck/client_core/client_app.h>
#include <vmxdeck/client_core/client_proto.h>
#include <vmxdeck/client_core/client_state.h>
#include <vmxdeck/client_core/client_ui.h>
#include <vmxdeck/wire_protocol/codec.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace
{

constexpr size_t   kGuardWords = 128U;
constexpr uint16_t kGuardWord  = 0xA55AU;

constexpr std::array<vmxDeckUiDisplaySpec_t, 8U> kSupportedSpecs = {
    vmxDeckUiDisplaySpec_t{
        .width       = VMXDECK_BOARD_DISPLAY_WIDTH,
        .height      = VMXDECK_BOARD_DISPLAY_HEIGHT,
        .stripHeight = VMXDECK_BOARD_DISPLAY_STRIP_H,
    },
    vmxDeckUiDisplaySpec_t{.width = 240U, .height = 240U, .stripHeight = 24U},
    vmxDeckUiDisplaySpec_t{.width = 240U, .height = 320U, .stripHeight = 40U},
    vmxDeckUiDisplaySpec_t{.width = 480U, .height = 320U, .stripHeight = 32U},
    vmxDeckUiDisplaySpec_t{.width = 480U, .height = 320U, .stripHeight = 20U},
    vmxDeckUiDisplaySpec_t{.width = 320U, .height = 480U, .stripHeight = 16U},
    vmxDeckUiDisplaySpec_t{.width = 800U, .height = 480U, .stripHeight = 15U},
    vmxDeckUiDisplaySpec_t{.width = 320U, .height = 256U, .stripHeight = 8U},
};

struct FrameCapture
{
    uint16_t              width       = 0U;
    uint16_t              height      = 0U;
    uint16_t              stripHeight = 0U;
    const uint16_t       *pBufA       = nullptr;
    const uint16_t       *pBufB       = nullptr;
    std::vector<uint16_t> fb;
    uint8_t               flushes = 0U;

    bool                  bChangesOnly = false;
    vmxDeckUiShown_t      shown{};
    std::vector<uint32_t> checksums;

    static void flushFn(
        uint16_t        x0,
        uint16_t        y0,
        uint16_t        x1,
        uint16_t        y1,
        const uint16_t *pPixels,
        void           *pUd
    )
    {
        auto      *pSelf      = static_cast<FrameCapture *>(pUd);
        const bool bFullWidth = (x0 == 0U) && (x1 == (pSelf->width - 1U));
        if ((pPixels == nullptr) || (x0 > x1) || (x1 >= pSelf->width) ||
            (!bFullWidth && !pSelf->bChangesOnly) || (y0 > y1) ||
            (y1 >= pSelf->height))
        {
            std::abort();
        }
        const uint16_t *pExpected =
            (((pSelf->flushes & 1U) != 0U) && (pSelf->pBufB != nullptr))
                ? pSelf->pBufB
                : pSelf->pBufA;
        if (pPixels != pExpected)
        {
            std::abort();
        }
        const size_t h = static_cast<size_t>(y1) - static_cast<size_t>(y0) + 1U;
        if (h != pSelf->stripHeight)
        {
            std::abort();
        }
        const size_t w = static_cast<size_t>(x1) - static_cast<size_t>(x0) + 1U;
        for (size_t row = 0U; row < h; ++row)
        {
            std::memcpy(
                pSelf->fb.data() +
                    ((static_cast<size_t>(y0) + row) * pSelf->width) + x0,
                pPixels + (row * w), w * sizeof(uint16_t)
            );
        }
        ++pSelf->flushes;
    }
};

void
checkGuards
(
    const std::vector<uint16_t> &raw,
    size_t                       payloadPixels
)
{
    for (size_t i = 0U; i < kGuardWords; ++i)
    {
        if ((raw[i] != kGuardWord) ||
            (raw[kGuardWords + payloadPixels + i] != kGuardWord))
        {
            std::abort();
        }
    }
}

uint8_t
renderChecked
(
    FrameCapture                 &cap,
    const vmxDeckUiDisplaySpec_t &spec,
    const vmxDeckClientApp_t     &app,
    const vmxDeckClientState_t   &state,
    const vmxDeckClientDiag_t    &diag,
    uint32_t                      mask,
    bool                          bPingPong
)
{
    const size_t stripPixels =
        static_cast<size_t>(spec.width) * spec.stripHeight;
    std::vector<uint16_t> rawA(
        kGuardWords + stripPixels + kGuardWords, kGuardWord
    );
    std::vector<uint16_t> rawB(
        kGuardWords + stripPixels + kGuardWords, kGuardWord
    );

    cap.width       = spec.width;
    cap.height      = spec.height;
    cap.stripHeight = spec.stripHeight;
    cap.pBufA       = rawA.data() + kGuardWords;
    cap.pBufB       = bPingPong ? (rawB.data() + kGuardWords) : nullptr;
    cap.flushes     = 0U;

    const vmxDeckUiTarget_t target{
        .display    = spec,
        .pStripBufA = rawA.data() + kGuardWords,
        .pStripBufB = bPingPong ? (rawB.data() + kGuardWords) : nullptr,
        .pFlushFn   = &FrameCapture::flushFn,
        .pUserData  = &cap,
        .pShown     = cap.bChangesOnly ? &cap.shown : nullptr,
    };

    const uint8_t rendered =
        vmxDeckUiRender(&target, &app, &state, &diag, mask);
    checkGuards(rawA, stripPixels);
    checkGuards(rawB, stripPixels);
    if (cap.bChangesOnly ? (cap.flushes > rendered) : (cap.flushes != rendered))
    {
        std::abort();
    }
    return rendered;
}

vmxDeckUiDisplaySpec_t
pickDisplaySpec
(
    FuzzedDataProvider &fdp
)
{
    if (fdp.ConsumeBool())
    {
        return kSupportedSpecs[fdp.ConsumeIntegralInRange<size_t>(
            0U, kSupportedSpecs.size() - 1U
        )];
    }
    const auto width = fdp.ConsumeIntegralInRange<uint16_t>(
        VMXDECK_UI_MIN_WIDTH, VMXDECK_UI_MAX_DIMENSION
    );
    const auto stripCount =
        fdp.ConsumeIntegralInRange<uint16_t>(1U, VMXDECK_UI_MAX_STRIPS);
    const auto minStripH = static_cast<uint16_t>(
        (VMXDECK_UI_MIN_HEIGHT + stripCount - 1U) / stripCount
    );
    const auto maxStripH =
        static_cast<uint16_t>(VMXDECK_UI_MAX_DIMENSION / stripCount);
    const auto stripH = fdp.ConsumeIntegralInRange<uint16_t>(
        minStripH, std::max(minStripH, maxStripH)
    );
    return {
        .width       = width,
        .height      = static_cast<uint16_t>(stripCount * stripH),
        .stripHeight = stripH,
    };
}

void
populateFuzzedState
(
    FuzzedDataProvider   &fdp,
    vmxDeckClientState_t &state
)
{
    vmxDeckClientStateInit(&state);
    const auto devCount =
        fdp.ConsumeIntegralInRange<uint8_t>(0U, VMXDECK_CLIENT_MAX_DEVICES);
    for (uint8_t d = 0U; d < devCount; ++d)
    {
        vmxDeckMessage_t msg{};
        msg.header.version                = VMXDECK_PROTOCOL_VERSION;
        msg.header.msgType                = VMXDECK_MSG_DEVICE_ADDED;
        msg.body.deviceAdded.deviceHandle = static_cast<uint16_t>(d + 1U);
        msg.body.deviceAdded.state        = fdp.ConsumeIntegralInRange<uint8_t>(
            0U, static_cast<uint8_t>(VMXDECK_DEVICE_STATE_UNPLUGGED)
        );
        msg.body.deviceAdded.bIsDefault = fdp.ConsumeBool() ? 1U : 0U;
        msg.body.deviceAdded.volume =
            fdp.ConsumeIntegralInRange<uint16_t>(0U, VMXDECK_UQ1_15_ONE);
        msg.body.deviceAdded.bIsMuted = fdp.ConsumeBool() ? 1U : 0U;
        const auto name               = fdp.ConsumeRandomLengthString(40U);
        vmxDeckCopyName(
            msg.body.deviceAdded.name, &msg.body.deviceAdded.nameLen,
            name.data(), name.size()
        );
        (void)vmxDeckClientStateApplyMessage(&state, &msg);
    }

    const auto sessCount =
        fdp.ConsumeIntegralInRange<uint8_t>(0U, VMXDECK_CLIENT_MAX_SESSIONS);
    for (uint8_t s = 0U; s < sessCount; ++s)
    {
        vmxDeckMessage_t msg{};
        msg.header.version                  = VMXDECK_PROTOCOL_VERSION;
        msg.header.msgType                  = VMXDECK_MSG_SESSION_ADDED;
        msg.body.sessionAdded.sessionHandle = static_cast<uint16_t>(100U + s);
        msg.body.sessionAdded.deviceHandle =
            (devCount > 0U) ? fdp.ConsumeIntegralInRange<uint16_t>(1U, devCount)
                            : 1U;
        msg.body.sessionAdded.state = fdp.ConsumeIntegralInRange<uint8_t>(
            0U, static_cast<uint8_t>(VMXDECK_SESSION_STATE_EXPIRED)
        );
        msg.body.sessionAdded.controlCapability =
            fdp.ConsumeIntegralInRange<uint8_t>(
                0U, static_cast<uint8_t>(VMXDECK_CONTROL_FULL)
            );
        msg.body.sessionAdded.bIsSystemSounds = fdp.ConsumeBool() ? 1U : 0U;
        msg.body.sessionAdded.volume =
            fdp.ConsumeIntegralInRange<uint16_t>(0U, VMXDECK_UQ1_15_ONE);
        msg.body.sessionAdded.bIsMuted = fdp.ConsumeBool() ? 1U : 0U;
        const auto name                = fdp.ConsumeRandomLengthString(40U);
        vmxDeckCopyName(
            msg.body.sessionAdded.name, &msg.body.sessionAdded.nameLen,
            name.data(), name.size()
        );
        (void)vmxDeckClientStateApplyMessage(&state, &msg);
    }
}

void
driveAppInputs
(
    FuzzedDataProvider   &fdp,
    vmxDeckClientApp_t   &app,
    vmxDeckClientProto_t &proto
)
{
    const auto steps = fdp.ConsumeIntegralInRange<size_t>(0U, 16U);
    uint32_t   nowMs = 100U;
    for (size_t i = 0U; (i < steps) && (fdp.remaining_bytes() > 0U); ++i)
    {
        const vmxDeckInputEvent_t ev{
            .kind = static_cast<vmxDeckInputEventKind_t>(
                fdp.ConsumeIntegralInRange<uint8_t>(
                    0U, static_cast<uint8_t>(VMXDECK_INPUT_MODE_LONG_PRESS)
                )
            ),
            .delta = fdp.ConsumeIntegralInRange<int16_t>(-10, 10),
        };
        const bool bWasSleeping = app.bDisplaySleeping;
        const auto prevMode     = app.mode;
        const auto act  = vmxDeckClientAppHandleInput(&app, &proto, &ev, nowMs);
        nowMs          += 25U;

        const uint8_t expectedBl =
            app.bDisplaySleeping ? 0U : app.settings.backlightPct;
        if ((act.effectiveBacklightPct != expectedBl) ||
            (vmxDeckClientAppEffectiveBacklight(&app) != expectedBl) ||
            (static_cast<uint8_t>(app.mode) >=
             static_cast<uint8_t>(VMXDECK_APP_MODE_COUNT)) ||
            (app.settingsCursor >=
             static_cast<uint8_t>(VMXDECK_SETTING_COUNT)) ||
            (app.diagScroll >= VMXDECK_UI_DIAG_PAGES) ||
            (app.settings.backlightPct < 10U) ||
            (app.settings.backlightPct > 100U))
        {
            std::abort();
        }
        if (bWasSleeping && (ev.kind != VMXDECK_INPUT_NONE) &&
            (app.bDisplaySleeping || (app.mode != prevMode)))
        {
            std::abort();
        }
    }
}

void
mutatePeaks
(
    FuzzedDataProvider   &fdp,
    vmxDeckClientState_t &state
)
{
    vmxDeckMessage_t peak{};
    peak.header.version       = VMXDECK_PROTOCOL_VERSION;
    peak.header.msgType       = VMXDECK_MSG_PEAK_BATCH;
    peak.body.peakBatch.count = 0U;
    for (uint8_t i = 0U; i < state.deviceCount; ++i)
    {
        if (peak.body.peakBatch.count < VMXDECK_MAX_PEAK_BATCH_ENTRIES)
        {
            peak.body.peakBatch.entries[peak.body.peakBatch.count++] = {
                .kind   = VMXDECK_PEAK_TARGET_DEVICE,
                .handle = state.devices[i].handle,
                .peak   = fdp.ConsumeIntegralInRange<uint16_t>(
                    0U, VMXDECK_UQ1_15_ONE
                ),
            };
        }
    }
    for (uint8_t i = 0U; i < state.sessionCount; ++i)
    {
        if (peak.body.peakBatch.count < VMXDECK_MAX_PEAK_BATCH_ENTRIES)
        {
            peak.body.peakBatch.entries[peak.body.peakBatch.count++] = {
                .kind   = VMXDECK_PEAK_TARGET_SESSION,
                .handle = state.sessions[i].handle,
                .peak   = fdp.ConsumeIntegralInRange<uint16_t>(
                    0U, VMXDECK_UQ1_15_ONE
                ),
            };
        }
    }
    (void)vmxDeckClientStateApplyMessage(&state, &peak);
    (void)vmxDeckClientStateTickPeaks(
        &state, fdp.ConsumeIntegralInRange<uint32_t>(0U, 1000U)
    );
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput // NOLINT(readability-identifier-naming)
    (
        const uint8_t *pData,
        size_t         size
    )
{
    FuzzedDataProvider           fdp(pData, size);
    const vmxDeckUiDisplaySpec_t spec = pickDisplaySpec(fdp);
    if (!vmxDeckUiDisplaySpecIsValid(&spec))
    {
        std::abort();
    }

    vmxDeckClientState_t state{};
    populateFuzzedState(fdp, state);
    mutatePeaks(fdp, state);

    vmxDeckClientProto_t proto{};
    vmxDeckClientProtoInit(&proto, &state, nullptr, nullptr);

    vmxDeckClientApp_t app{};
    vmxDeckClientAppInit(&app);
    vmxDeckClientAppSetViewport(
        &app, vmxDeckUiMixerListRows(&spec), vmxDeckUiFaderBankColumns(&spec)
    );
    driveAppInputs(fdp, app, proto);

    vmxDeckClientDiag_t diag{};
    diag.linkState = static_cast<vmxDeckClientLinkState_t>(
        fdp.ConsumeIntegralInRange<uint8_t>(
            0U, static_cast<uint8_t>(VMXDECK_LINK_READY)
        )
    );
    diag.sessionEpoch       = fdp.ConsumeIntegral<uint32_t>();
    diag.activePeakPeriodMs = vmxDeckClientAppPeakPeriodMs(&app);
    diag.bootloaderVersion  = fdp.ConsumeIntegral<uint32_t>();
    diag.bImageConfirmed    = fdp.ConsumeBool();
    diag.pBoardName         = fdp.ConsumeBool() ? "FuzzBoard" : nullptr;
    diag.pResetCause        = fdp.ConsumeBool() ? "power" : nullptr;

    const uint32_t allMask  = vmxDeckUiAllStripsMask(&spec);
    const uint32_t peakMask = vmxDeckUiPeakDirtyMask(app.mode, &spec);
    if ((peakMask & ~allMask) != 0U)
    {
        std::abort();
    }

    const size_t totalPixels = static_cast<size_t>(spec.width) * spec.height;
    FrameCapture partial;
    partial.fb.assign(totalPixels, 0U);
    const bool bPingPong = fdp.ConsumeBool();
    (void)renderChecked(partial, spec, app, state, diag, allMask, bPingPong);

    // The same, on a panel that only gets what has changed.
    FrameCapture changes;
    changes.fb.assign(totalPixels, 0U);
    changes.bChangesOnly = true;
    changes.checksums.assign(
        VMXDECK_UI_BLOCKS(
            static_cast<size_t>(spec.width), spec.height, spec.stripHeight
        ),
        0U
    );
    changes.shown.pChecksums = changes.checksums.data();
    (void)renderChecked(changes, spec, app, state, diag, allMask, bPingPong);

    // Mutate peaks and verify dirty-strip redraw equals full redraw.
    mutatePeaks(fdp, state);
    (void)renderChecked(partial, spec, app, state, diag, peakMask, bPingPong);

    FrameCapture full;
    full.fb.assign(totalPixels, 0U);
    (void)renderChecked(full, spec, app, state, diag, allMask, !bPingPong);

    (void)renderChecked(changes, spec, app, state, diag, allMask, bPingPong);
    if (changes.fb != full.fb)
    {
        std::abort();
    }
    (void)renderChecked(changes, spec, app, state, diag, allMask, bPingPong);
    if (changes.flushes != 0U)
    {
        std::abort(); // Nothing had changed
    }

    if (partial.fb != full.fb)
    {
        std::abort();
    }
    if (app.bDisplaySleeping &&
        std::ranges::any_of(
            full.fb, [](uint16_t px) { return px != VMXDECK_COL_BLACK; }
        ))
    {
        std::abort();
    }

    // Invalid display spec must render 0 strips without touching flush.
    const vmxDeckUiDisplaySpec_t badSpec{
        .width       = spec.width,
        .height      = spec.height,
        .stripHeight = 0U,
    };
    const vmxDeckUiTarget_t badTarget{
        .display    = badSpec,
        .pStripBufA = partial.fb.data(),
        .pStripBufB = nullptr,
        .pFlushFn   = &FrameCapture::flushFn,
        .pUserData  = &full,
        .pShown     = nullptr,
    };
    if (vmxDeckUiRender(&badTarget, &app, &state, &diag, allMask) != 0U)
    {
        std::abort();
    }
    return 0;
}
