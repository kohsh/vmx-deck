/**
 * @file ClientUiGoldenTest.cpp
 * @brief Pixel-exact golden hashes of the client_core UI at 320x240.
 *
 * Renders every mode, page and edge case of `vmxDeckUiRender()` into a full
 * framebuffer and compares a 64-bit FNV-1a hash of the pixels against values
 * recorded from the reference 320x240 layout. Any change to what the firmware
 * draws on the Black Pill panel fails this test; a deliberate visual change
 * must update the table (the failure message prints the new hash).
 */

/* ==== Library Includes ==================================================== */
#include <gtest/gtest.h>
#include <vmxdeck/client_core/client_ui.h>
#include <vmxdeck/wire_protocol/codec.h>

/* ==== Standard Library Includes =========================================== */
#include <array>
#include <cstdint>
#include <cstring>
#include <ios>
#include <string>
#include <vector>

/* ==== Internal Types ====================================================== */

namespace
{

constexpr uint16_t kWidth  = 320U;
constexpr uint16_t kHeight = 240U;
constexpr uint16_t kStripH = 24U;

constexpr vmxDeckUiDisplaySpec_t kSpec = {
    .width       = kWidth,
    .height      = kHeight,
    .stripHeight = kStripH,
};

constexpr size_t kFramePixels =
    static_cast<size_t>(kWidth) * static_cast<size_t>(kHeight);
constexpr size_t kStripPixels =
    static_cast<size_t>(kWidth) * static_cast<size_t>(kStripH);

/** One rendered scenario and its expected framebuffer hash. */
struct GoldenCase
{
    std::string                 name;
    vmxDeckClientApp_t          app;
    const vmxDeckClientState_t *pState;
    vmxDeckClientDiag_t         diag;
    uint64_t                    expectedHash;
};

struct FrameCapture
{
    std::array<uint16_t, kFramePixels> fb{};

    static void flushFn(
        uint16_t        x0,
        uint16_t        y0,
        uint16_t        x1,
        uint16_t        y1,
        const uint16_t *pPixels,
        void           *pUd
    )
    {
        auto        *pSelf = static_cast<FrameCapture *>(pUd);
        const size_t w = static_cast<size_t>(x1) - static_cast<size_t>(x0) + 1U;
        const size_t h = static_cast<size_t>(y1) - static_cast<size_t>(y0) + 1U;
        for (size_t row = 0U; row < h; ++row)
        {
            std::memcpy(
                pSelf->fb.data() + ((static_cast<size_t>(y0) + row) * kWidth) +
                    x0,
                pPixels + (row * w), w * sizeof(uint16_t)
            );
        }
    }

    [[nodiscard]] uint64_t hash() const
    {
        uint64_t h = 0xCBF29CE484222325ULL;
        for (const uint16_t px : fb)
        {
            const auto lo = static_cast<uint64_t>(px & 0x00FFU);
            const auto hi = static_cast<uint64_t>(px >> 8U);
            h             = (h ^ lo) * 0x100000001B3ULL;
            h             = (h ^ hi) * 0x100000001B3ULL;
        }
        return h;
    }
};

/* ==== Static Function Implementations ===================================== */

void
addDevice
(
    vmxDeckClientState_t *pState,
    uint16_t              handle,
    const char           *pName,
    uint8_t               volumePct,
    bool                  bDefault,
    bool                  bMuted
)
{
    vmxDeckMessage_t msg{};
    msg.header.version                = VMXDECK_PROTOCOL_VERSION;
    msg.header.msgType                = VMXDECK_MSG_DEVICE_ADDED;
    msg.body.deviceAdded.deviceHandle = handle;
    msg.body.deviceAdded.state        = VMXDECK_DEVICE_STATE_ACTIVE;
    msg.body.deviceAdded.bIsDefault   = bDefault ? 1U : 0U;
    msg.body.deviceAdded.bIsMuted     = bMuted ? 1U : 0U;
    msg.body.deviceAdded.volume       = vmxDeckUq115FromPercent(volumePct);
    vmxDeckCopyName(
        msg.body.deviceAdded.name, &msg.body.deviceAdded.nameLen, pName,
        std::strlen(pName)
    );
    vmxDeckClientStateApplyMessage(pState, &msg);
}

void
addSession
(
    vmxDeckClientState_t *pState,
    uint16_t              handle,
    uint16_t              deviceHandle,
    const char           *pName,
    uint8_t               volumePct,
    bool                  bMuted,
    bool                  bReadonly
)
{
    vmxDeckMessage_t msg{};
    msg.header.version                      = VMXDECK_PROTOCOL_VERSION;
    msg.header.msgType                      = VMXDECK_MSG_SESSION_ADDED;
    msg.body.sessionAdded.sessionHandle     = handle;
    msg.body.sessionAdded.deviceHandle      = deviceHandle;
    msg.body.sessionAdded.state             = VMXDECK_SESSION_STATE_ACTIVE;
    msg.body.sessionAdded.controlCapability = static_cast<uint8_t>(
        bReadonly ? VMXDECK_CONTROL_UNSUPPORTED : VMXDECK_CONTROL_FULL
    );
    msg.body.sessionAdded.bIsMuted = bMuted ? 1U : 0U;
    msg.body.sessionAdded.volume   = vmxDeckUq115FromPercent(volumePct);
    vmxDeckCopyName(
        msg.body.sessionAdded.name, &msg.body.sessionAdded.nameLen, pName,
        std::strlen(pName)
    );
    vmxDeckClientStateApplyMessage(pState, &msg);
}

void
setPeak
(
    vmxDeckClientState_t *pState,
    uint8_t               kind,
    uint16_t              handle,
    uint8_t               peakPct
)
{
    vmxDeckMessage_t msg{};
    msg.header.version            = VMXDECK_PROTOCOL_VERSION;
    msg.header.msgType            = VMXDECK_MSG_PEAK_BATCH;
    msg.body.peakBatch.count      = 1U;
    msg.body.peakBatch.entries[0] = {
        .kind   = kind,
        .handle = handle,
        .peak   = vmxDeckUq115FromPercent(peakPct),
    };
    vmxDeckClientStateApplyMessage(pState, &msg);
}

/** Nine items: enough to scroll the mixer list and the fader bank. */
vmxDeckClientState_t
makeRichState()
{
    vmxDeckClientState_t state{};
    vmxDeckClientStateInit(&state);

    addDevice(&state, 1U, "Studio Monitors", 72U, true, false);
    addSession(&state, 10U, 1U, "Spotify", 64U, false, false);
    addSession(
        &state, 11U, 1U, "Discord Voice Chat Long Name", 38U, true, false
    );
    addSession(&state, 12U, 1U, "System Sounds", 100U, false, true);
    addDevice(&state, 2U, "USB Headset", 55U, false, true);
    addSession(&state, 20U, 2U, "Zoom", 81U, false, false);
    addDevice(&state, 3U, "HDMI Output", 0U, false, false);
    addSession(&state, 30U, 3U, "VLC", 47U, false, false);
    addSession(&state, 31U, 3U, "Browser", 23U, false, false);

    setPeak(&state, VMXDECK_PEAK_TARGET_DEVICE, 1U, 91U);
    setPeak(&state, VMXDECK_PEAK_TARGET_SESSION, 10U, 77U);
    setPeak(&state, VMXDECK_PEAK_TARGET_SESSION, 11U, 12U);
    setPeak(&state, VMXDECK_PEAK_TARGET_DEVICE, 2U, 40U);
    setPeak(&state, VMXDECK_PEAK_TARGET_SESSION, 20U, 66U);
    setPeak(&state, VMXDECK_PEAK_TARGET_SESSION, 31U, 99U);
    (void)vmxDeckClientStateTickPeaks(&state, 120U);
    setPeak(&state, VMXDECK_PEAK_TARGET_DEVICE, 1U, 30U);
    return state;
}

/** @brief A deck that has shown the mixer for a minute, and Diagnostics for the last seconds. */
const vmxDeckCpuStats_t &
sampleCpuStats()
{
    static const vmxDeckCpuStats_t kStats = []
    {
        static const std::array<char, 6U> kTasks{};
        const auto sample = [](std::size_t task, const char *pName,
                               std::uint16_t permille, std::uint32_t stackLeft)
        {
            return vmxDeckCpuSample_t{
                .pTask          = &kTasks.at(task),
                .pName          = pName,
                .corePermille   = permille,
                .stackLeftBytes = stackLeft,
            };
        };
        vmxDeckCpuStats_t stats{};
        for (std::uint32_t i = 0U; i < 120U; ++i)
        {
            const bool          bMixer  = i < 112U;
            const std::uint16_t display = bMixer ? 184U : 412U;
            const std::array    samples{
                sample(0U, "proto", 63U, 1040U),
                sample(1U, "input", 11U, 560U),
                sample(2U, "display", display, 1184U),
                sample(3U, "health", 2U, 900U),
                sample(4U, "Tmr Svc", 0U, 820U),
                sample(
                    5U, "IDLE",
                    static_cast<std::uint16_t>(1000U - 76U - display), 380U
                ),
            };
            vmxDeckCpuStatsAdd(&stats, samples.data(), samples.size());
        }
        return stats;
    }();
    return kStats;
}

/** @brief Twenty frames a second, a few turns of a knob, and a chip that mostly sleeps. */
const vmxDeckPerfStats_t &
samplePerfStats()
{
    static const vmxDeckPerfStats_t kStats = []
    {
        vmxDeckPerfStats_t stats{};
        vmxDeckPerfAddKnob(&stats, 52U);
        for (std::uint32_t i = 0U; i < 200U; ++i)
        {
            vmxDeckPerfAddTime(&stats, 50U);
            vmxDeckPerfAddFrame(&stats, i % 50U == 0U ? 31U : 11U);
        }
        for (std::uint32_t i = 0U; i < VMXDECK_PERF_KNOBS; ++i)
        {
            vmxDeckPerfAddKnob(&stats, i == 3U ? 34U : 21U);
        }
        for (std::uint32_t i = 0U; i < 10U; ++i)
        {
            const vmxDeckPerfIdle_t idle{
                .atMs     = i * 500U,
                .wakeUps  = i * 560U,
                .asleepUs = i * 245000ULL,
            };
            vmxDeckPerfAddIdle(&stats, &idle, true);
        }
        return stats;
    }();
    return kStats;
}

vmxDeckClientDiag_t
makeReadyDiag()
{
    vmxDeckClientDiag_t diag{};
    diag.linkState                 = VMXDECK_LINK_READY;
    diag.sessionEpoch              = 7U;
    diag.activePeakPeriodMs        = 40U;
    diag.lastRttMs                 = 3U;
    diag.rxFrames                  = 4321U;
    diag.txFrames                  = 1234U;
    diag.rtosFreeHeapBytes         = 24576U;
    diag.rtosMinHeapBytes          = 16384U;
    diag.rtosProtoStackLeftBytes   = 840U;
    diag.rtosInputStackLeftBytes   = 560U;
    diag.rtosDisplayStackLeftBytes = 1040U;
    diag.pBoardName                = "BlackPill";
    return diag;
}

vmxDeckClientApp_t
makeApp
(
    vmxDeckAppMode_t mode
)
{
    vmxDeckClientApp_t app{};
    vmxDeckClientAppInit(&app);
    app.mode = mode;
    return app;
}

uint64_t
renderHash
(
    const GoldenCase &tc
)
{
    std::array<uint16_t, kStripPixels> bufA{};
    std::array<uint16_t, kStripPixels> bufB{};
    FrameCapture                       capture;
    const vmxDeckUiTarget_t            target{
        .display    = kSpec,
        .pStripBufA = bufA.data(),
        .pStripBufB = bufB.data(),
        .pFlushFn   = &FrameCapture::flushFn,
        .pUserData  = &capture,
        .pShown     = nullptr,
    };
    (void)vmxDeckUiRender(
        &target, &tc.app, tc.pState, &tc.diag, vmxDeckUiAllStripsMask(&kSpec)
    );
    return capture.hash();
}

} // namespace

/* ==== Tests =============================================================== */

TEST(
    ClientUiGoldenTest,
    VolumesAboveOneHundredPercentArePixelExact
)
{
    vmxDeckClientState_t state{};
    vmxDeckClientStateInit(&state);
    addDevice(&state, 1U, "Exactly 100 %", 100U, true, false);
    addSession(&state, 10U, 1U, "Just above", 101U, false, false);
    addSession(&state, 11U, 1U, "The most", 150U, false, false);
    addSession(&state, 12U, 1U, "Loud but muted", 150U, true, false);

    const vmxDeckClientDiag_t ready = makeReadyDiag();
    struct Case
    {
        vmxDeckAppMode_t mode;
        uint8_t          selected;
        uint64_t         expectedHash;
    };
    constexpr std::array<Case, 5U> kCases = {
        {
            {
                .mode         = VMXDECK_APP_MODE_MIXER_LIST,
                .selected     = 0U,
                .expectedHash = 0x5ca068fa3ac10fccULL,
            },
            {
                .mode         = VMXDECK_APP_MODE_FADER_BANK,
                .selected     = 0U,
                .expectedHash = 0x454bf3901962e02fULL,
            },
            {
                .mode         = VMXDECK_APP_MODE_FOCUS_VU,
                .selected     = 1U,
                .expectedHash = 0x0e1b0de65c0c4ac9ULL,
            },
            {
                .mode         = VMXDECK_APP_MODE_FOCUS_VU,
                .selected     = 2U,
                .expectedHash = 0x891fb39d1f6941c0ULL,
            },
            {
                .mode         = VMXDECK_APP_MODE_FOCUS_VU,
                .selected     = 3U,
                .expectedHash = 0xa43706e85890602dULL,
            },
        },
    };
    for (const Case &tc : kCases)
    {
        state.bHasSelection = true;
        state.selectedIndex = tc.selected;
        const uint64_t hash = renderHash(
            {
                .name         = "loud",
                .app          = makeApp(tc.mode),
                .pState       = &state,
                .diag         = ready,
                .expectedHash = tc.expectedHash,
            }
        );
        EXPECT_EQ(hash, tc.expectedHash)
            << "mode " << static_cast<int>(tc.mode) << ", item "
            << static_cast<int>(tc.selected) << ": 0x" << std::hex << hash;
    }
}

TEST(
    ClientUiGoldenTest,
    Reference320x240FramesArePixelExact
)
{
    vmxDeckClientState_t emptyState{};
    vmxDeckClientStateInit(&emptyState);

    const vmxDeckClientState_t richState = makeRichState();

    vmxDeckClientState_t richSelected = richState;
    richSelected.bHasSelection        = true;
    richSelected.selectedIndex        = 6U;

    const vmxDeckClientDiag_t ready = makeReadyDiag();
    vmxDeckClientDiag_t       disconnected{};
    disconnected.linkState      = VMXDECK_LINK_DISCONNECTED;
    vmxDeckClientDiag_t syncing = ready;
    syncing.linkState           = VMXDECK_LINK_SYNCING;
    vmxDeckClientDiag_t handshaking{};
    handshaking.linkState = VMXDECK_LINK_HANDSHAKING;

    std::vector<GoldenCase> cases;
    const auto add = [&cases](
                         const std::string &name, const vmxDeckClientApp_t &app,
                         const vmxDeckClientState_t &state,
                         const vmxDeckClientDiag_t &diag, uint64_t expected
                     )
    {
        cases.push_back(
            {
                .name         = name,
                .app          = app,
                .pState       = &state,
                .diag         = diag,
                .expectedHash = expected,
            }
        );
    };

    // Waiting overlay and empty lists.
    add("waiting_disconnected", makeApp(VMXDECK_APP_MODE_MIXER_LIST),
        emptyState, disconnected, 0xdab29697c61ac716ULL);
    add("waiting_handshaking", makeApp(VMXDECK_APP_MODE_MIXER_LIST), emptyState,
        handshaking, 0x72af21fe280adcf1ULL);
    add("mixer_empty_ready", makeApp(VMXDECK_APP_MODE_MIXER_LIST), emptyState,
        ready, 0xff35e532d0341737ULL);
    add("faders_empty_ready", makeApp(VMXDECK_APP_MODE_FADER_BANK), emptyState,
        ready, 0x792640eabf5e4b8dULL);
    add("focus_empty_ready", makeApp(VMXDECK_APP_MODE_FOCUS_VU), emptyState,
        ready, 0x8d5ee71698d365cdULL);

    // Mixer list: top, scrolled, and selection inside the window.
    add("mixer_top", makeApp(VMXDECK_APP_MODE_MIXER_LIST), richState, ready,
        0x5f21e944d33bf04dULL);
    {
        vmxDeckClientApp_t app = makeApp(VMXDECK_APP_MODE_MIXER_LIST);
        app.listScrollTop      = 4U;
        add("mixer_scrolled_selected", app, richSelected, syncing,
            0x295e0c14c6d6f371ULL);
    }

    // Focus VU on device and session selections.
    add("focus_default", makeApp(VMXDECK_APP_MODE_FOCUS_VU), richState, ready,
        0x586121ba986ff0e9ULL);
    add("focus_selected", makeApp(VMXDECK_APP_MODE_FOCUS_VU), richSelected,
        ready, 0x8f5dcfe9b379b6e9ULL);

    // Fader bank: left edge and scrolled with selection.
    add("faders_left", makeApp(VMXDECK_APP_MODE_FADER_BANK), richState, ready,
        0xec7cf507ba72d652ULL);
    {
        vmxDeckClientApp_t app = makeApp(VMXDECK_APP_MODE_FADER_BANK);
        app.faderScrollLeft    = 4U;
        add("faders_scrolled_selected", app, richSelected, ready,
            0x5a6ecedbfa51d7f2ULL);
    }

    // Settings: every cursor row, plus a non-default backlight.
    constexpr std::array<uint64_t, VMXDECK_SETTING_COUNT> kSettingsHashes = {
        0x1806f878b71dd72eULL,
        0x61107416238a612eULL,
        0x526f53acaa723c02ULL,
        0xc4f8fe0ac2fb04f6ULL,
    };
    for (uint8_t row = 0U; row < static_cast<uint8_t>(VMXDECK_SETTING_COUNT);
         ++row)
    {
        vmxDeckClientApp_t app    = makeApp(VMXDECK_APP_MODE_SETTINGS);
        app.settingsCursor        = row;
        app.settings.backlightPct = 35U;
        add("settings_row" + std::to_string(row), app, richState, ready,
            kSettingsHashes.at(row));
    }

    // Diagnostics: link, system and boot pages.
    {
        vmxDeckClientApp_t app = makeApp(VMXDECK_APP_MODE_DIAGNOSTICS);
        add("diag_link", app, richState, ready, 0x566c8abf5bd1a3efULL);
        app.diagScroll = 1U;
        add("diag_system", app, richState, ready, 0x4deb9def27a2a327ULL);
        vmxDeckClientDiag_t noHeap = ready;
        noHeap.rtosFreeHeapBytes   = 0U;
        noHeap.rtosMinHeapBytes    = 0U;
        add("diag_system_no_heap", app, richState, noHeap,
            0x77a23b9c1753742eULL);
        app.diagScroll = 2U;
        add("diag_boot", app, richState, ready, 0x8d0ed3c6abf94598ULL);
        app.diagScroll = 3U;
        add("diag_cpu_unknown", app, richState, ready, 0xcf4421728ededc78ULL);
        vmxDeckClientDiag_t measured = ready;
        measured.pCpu                = &sampleCpuStats();
        add("diag_cpu", app, richState, measured, 0xee816e2bc47573c8ULL);
        app.diagScroll = 4U;
        add("diag_perf_unknown", app, richState, ready, 0x124415181dcceed9ULL);
        measured.pPerf = &samplePerfStats();
        add("diag_perf", app, richState, measured, 0x061f2584ac21005fULL);
    }

    // Display sleep.
    {
        vmxDeckClientApp_t app = makeApp(VMXDECK_APP_MODE_FADER_BANK);
        app.bDisplaySleeping   = true;
        add("sleeping", app, richState, ready, 0x1100fdb97cd50325ULL);
    }

    for (const GoldenCase &tc : cases)
    {
        const uint64_t actual = renderHash(tc);
        EXPECT_EQ(actual, tc.expectedHash)
            << tc.name << ": 0x" << std::hex << actual << "ULL";
    }

    // Peak-only redraw masks of the reference layout.
    EXPECT_EQ(
        vmxDeckUiPeakDirtyMask(VMXDECK_APP_MODE_MIXER_LIST, &kSpec), 0x01FEU
    );
    EXPECT_EQ(
        vmxDeckUiPeakDirtyMask(VMXDECK_APP_MODE_FOCUS_VU, &kSpec), 0x00C0U
    );
    EXPECT_EQ(
        vmxDeckUiPeakDirtyMask(VMXDECK_APP_MODE_FADER_BANK, &kSpec), 0x00FCU
    );
    EXPECT_EQ(vmxDeckUiPeakDirtyMask(VMXDECK_APP_MODE_SETTINGS, &kSpec), 0U);
    EXPECT_EQ(vmxDeckUiPeakDirtyMask(VMXDECK_APP_MODE_DIAGNOSTICS, &kSpec), 0U);
}
