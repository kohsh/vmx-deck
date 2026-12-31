/**
 * @file ClientUiTest.cpp
 * @brief Unit tests for the client_core strip-buffered UI renderer at the
 *        320x240 reference size and at other panel sizes.
 */

/* ==== Library Includes ==================================================== */
#include <gtest/gtest.h>
#include <vmxdeck/client_core/client_ui.h>
#include <vmxdeck/wire_protocol/codec.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <array>
#include <cstring>
#include <set>
#include <string>
#include <vector>

/* ==== Internal Types ====================================================== */

namespace
{

constexpr vmxDeckUiDisplaySpec_t kRefSpec = {
    .width       = 320U,
    .height      = 240U,
    .stripHeight = 24U,
};
constexpr uint8_t kRefStripCount = 10U;
constexpr size_t  kRefStripPixels =
    static_cast<size_t>(kRefSpec.width) * kRefSpec.stripHeight;

/** Full-frame capture that checks every flush lies inside the panel. */
struct MockDisplay
{
    explicit MockDisplay(
        const vmxDeckUiDisplaySpec_t &spec = kRefSpec
    )
    : width(spec.width), height(spec.height),
      fb(static_cast<size_t>(spec.width) * spec.height, 0U)
    {
    }

    uint16_t                      width;
    uint16_t                      height;
    std::vector<uint16_t>         fb;
    uint32_t                      flushCount = 0U;
    std::vector<const uint16_t *> seenBufs;

    static void flushFn(
        uint16_t        x0,
        uint16_t        y0,
        uint16_t        x1,
        uint16_t        y1,
        const uint16_t *pPixels,
        void           *pUd
    )
    {
        auto *pSelf = static_cast<MockDisplay *>(pUd);
        ASSERT_LT(x0, pSelf->width);
        ASSERT_LT(x1, pSelf->width);
        ASSERT_LE(x0, x1);
        ASSERT_LT(y0, pSelf->height);
        ASSERT_LT(y1, pSelf->height);
        ASSERT_LE(y0, y1);
        ASSERT_NE(pPixels, nullptr);

        const size_t w = static_cast<size_t>(x1) - static_cast<size_t>(x0) + 1U;
        const size_t h = static_cast<size_t>(y1) - static_cast<size_t>(y0) + 1U;
        for (size_t row = 0U; row < h; ++row)
        {
            std::memcpy(
                pSelf->fb.data() +
                    ((static_cast<size_t>(y0) + row) * pSelf->width) + x0,
                pPixels + (row * w), w * sizeof(uint16_t)
            );
        }
        pSelf->flushCount++;
        pSelf->seenBufs.push_back(pPixels);
    }

    [[nodiscard]] size_t uniqueColors() const
    {
        const std::set<uint16_t> colors(fb.begin(), fb.end());
        return colors.size();
    }

    [[nodiscard]] bool rowIsSolid(
        uint16_t y,
        uint16_t color
    ) const
    {
        const auto begin = fb.begin() + (static_cast<ptrdiff_t>(y) * width);
        return std::all_of(
            begin, begin + width, [color](uint16_t px) { return px == color; }
        );
    }
};

/* ==== Static Function Implementations ===================================== */

vmxDeckClientState_t
makeSampleState()
{
    vmxDeckClientState_t state{};
    vmxDeckClientStateInit(&state);

    vmxDeckMessage_t msg{};
    msg.header.version                = VMXDECK_PROTOCOL_VERSION;
    msg.header.msgType                = VMXDECK_MSG_DEVICE_ADDED;
    msg.body.deviceAdded.deviceHandle = 1U;
    msg.body.deviceAdded.state        = VMXDECK_DEVICE_STATE_ACTIVE;
    msg.body.deviceAdded.bIsDefault   = 1U;
    msg.body.deviceAdded.volume       = vmxDeckUq115FromPercent(75U);
    vmxDeckCopyName(
        msg.body.deviceAdded.name, &msg.body.deviceAdded.nameLen, "Speakers", 8U
    );
    vmxDeckClientStateApplyMessage(&state, &msg);

    std::memset(&msg, 0, sizeof(msg));
    msg.header.version                      = VMXDECK_PROTOCOL_VERSION;
    msg.header.msgType                      = VMXDECK_MSG_SESSION_ADDED;
    msg.body.sessionAdded.sessionHandle     = 10U;
    msg.body.sessionAdded.deviceHandle      = 1U;
    msg.body.sessionAdded.state             = VMXDECK_SESSION_STATE_ACTIVE;
    msg.body.sessionAdded.controlCapability = VMXDECK_CONTROL_FULL;
    msg.body.sessionAdded.volume            = vmxDeckUq115FromPercent(60U);
    vmxDeckCopyName(
        msg.body.sessionAdded.name, &msg.body.sessionAdded.nameLen, "Spotify",
        7U
    );
    vmxDeckClientStateApplyMessage(&state, &msg);

    std::memset(&msg, 0, sizeof(msg));
    msg.header.version            = VMXDECK_PROTOCOL_VERSION;
    msg.header.msgType            = VMXDECK_MSG_PEAK_BATCH;
    msg.body.peakBatch.count      = 2U;
    msg.body.peakBatch.entries[0] = {
        .kind   = VMXDECK_PEAK_TARGET_DEVICE,
        .handle = 1U,
        .peak   = vmxDeckUq115FromPercent(82U),
    };
    msg.body.peakBatch.entries[1] = {
        .kind   = VMXDECK_PEAK_TARGET_SESSION,
        .handle = 10U,
        .peak   = vmxDeckUq115FromPercent(94U),
    };
    vmxDeckClientStateApplyMessage(&state, &msg);

    return state;
}

/** One device with @p sessions sessions, all with live peaks. */
vmxDeckClientState_t
makeManyItemsState
(
    uint8_t sessions,
    uint8_t peakPct
)
{
    vmxDeckClientState_t state{};
    vmxDeckClientStateInit(&state);

    vmxDeckMessage_t msg{};
    msg.header.version                = VMXDECK_PROTOCOL_VERSION;
    msg.header.msgType                = VMXDECK_MSG_DEVICE_ADDED;
    msg.body.deviceAdded.deviceHandle = 1U;
    msg.body.deviceAdded.state        = VMXDECK_DEVICE_STATE_ACTIVE;
    msg.body.deviceAdded.bIsDefault   = 1U;
    msg.body.deviceAdded.volume       = vmxDeckUq115FromPercent(70U);
    vmxDeckCopyName(
        msg.body.deviceAdded.name, &msg.body.deviceAdded.nameLen, "Speakers", 8U
    );
    vmxDeckClientStateApplyMessage(&state, &msg);

    for (uint8_t i = 0U; i < sessions; ++i)
    {
        std::memset(&msg, 0, sizeof(msg));
        msg.header.version                  = VMXDECK_PROTOCOL_VERSION;
        msg.header.msgType                  = VMXDECK_MSG_SESSION_ADDED;
        msg.body.sessionAdded.sessionHandle = static_cast<uint16_t>(10U + i);
        msg.body.sessionAdded.deviceHandle  = 1U;
        msg.body.sessionAdded.state         = VMXDECK_SESSION_STATE_ACTIVE;
        msg.body.sessionAdded.controlCapability = VMXDECK_CONTROL_FULL;
        msg.body.sessionAdded.volume =
            vmxDeckUq115FromPercent(static_cast<uint8_t>(20U + (i * 7U)));
        const std::string name = "App " + std::to_string(i);
        vmxDeckCopyName(
            msg.body.sessionAdded.name, &msg.body.sessionAdded.nameLen,
            name.c_str(), name.size()
        );
        vmxDeckClientStateApplyMessage(&state, &msg);
    }

    std::memset(&msg, 0, sizeof(msg));
    msg.header.version            = VMXDECK_PROTOCOL_VERSION;
    msg.header.msgType            = VMXDECK_MSG_PEAK_BATCH;
    msg.body.peakBatch.count      = 1U;
    msg.body.peakBatch.entries[0] = {
        .kind   = VMXDECK_PEAK_TARGET_DEVICE,
        .handle = 1U,
        .peak   = vmxDeckUq115FromPercent(peakPct),
    };
    vmxDeckClientStateApplyMessage(&state, &msg);
    for (uint8_t i = 0U; i < sessions; ++i)
    {
        msg.body.peakBatch.entries[0] = {
            .kind   = VMXDECK_PEAK_TARGET_SESSION,
            .handle = static_cast<uint16_t>(10U + i),
            .peak   = vmxDeckUq115FromPercent(
                static_cast<uint8_t>((peakPct + (i * 11U)) % 100U)
            ),
        };
        vmxDeckClientStateApplyMessage(&state, &msg);
    }
    return state;
}

/** Renders @p mask of a frame into @p pDisp with ping-pong buffers. */
uint8_t
renderInto
(
    MockDisplay                  *pDisp,
    const vmxDeckUiDisplaySpec_t &spec,
    const vmxDeckClientApp_t     &app,
    const vmxDeckClientState_t   &state,
    const vmxDeckClientDiag_t    &diag,
    uint32_t                      mask
)
{
    const size_t stripPixels =
        static_cast<size_t>(spec.width) * spec.stripHeight;
    std::vector<uint16_t>   bufA(stripPixels, 0U);
    std::vector<uint16_t>   bufB(stripPixels, 0U);
    const vmxDeckUiTarget_t target{
        .display    = spec,
        .pStripBufA = bufA.data(),
        .pStripBufB = bufB.data(),
        .pFlushFn   = &MockDisplay::flushFn,
        .pUserData  = pDisp,
        .pShown     = nullptr,
    };
    return vmxDeckUiRender(&target, &app, &state, &diag, mask);
}

} // namespace

/* ==== Tests =============================================================== */

TEST(
    ClientUiTest,
    AllFiveModesRenderDistinctFramesWithPingPongBuffers
)
{
    const auto state = makeSampleState();

    vmxDeckClientApp_t app{};
    vmxDeckClientAppInit(&app);

    vmxDeckClientDiag_t diag{};
    diag.linkState          = VMXDECK_LINK_READY;
    diag.sessionEpoch       = 3U;
    diag.activePeakPeriodMs = 50U;
    diag.lastRttMs          = 4U;
    diag.rxFrames           = 120U;
    diag.txFrames           = 45U;

    std::array<uint16_t, kRefStripPixels> bufA{};
    std::array<uint16_t, kRefStripPixels> bufB{};
    MockDisplay                           disp;

    const vmxDeckUiTarget_t target{
        .display    = kRefSpec,
        .pStripBufA = bufA.data(),
        .pStripBufB = bufB.data(),
        .pFlushFn   = &MockDisplay::flushFn,
        .pUserData  = &disp,
        .pShown     = nullptr,
    };

    std::vector<std::vector<uint16_t>> frames;

    for (uint8_t m = 0U; m < static_cast<uint8_t>(VMXDECK_APP_MODE_COUNT); ++m)
    {
        app.mode        = static_cast<vmxDeckAppMode_t>(m);
        disp.flushCount = 0U;
        disp.seenBufs.clear();

        const uint8_t flushed = vmxDeckUiRender(
            &target, &app, &state, &diag, vmxDeckUiAllStripsMask(&kRefSpec)
        );
        EXPECT_EQ(flushed, kRefStripCount);
        EXPECT_EQ(disp.flushCount, kRefStripCount);
        EXPECT_GE(disp.uniqueColors(), 4U);

        // Verify ping-pong alternation between bufA and bufB.
        ASSERT_EQ(disp.seenBufs.size(), kRefStripCount);
        for (size_t i = 0U; i < disp.seenBufs.size(); ++i)
        {
            EXPECT_EQ(
                disp.seenBufs[i], (i % 2U == 0U) ? bufA.data() : bufB.data()
            );
        }

        frames.push_back(disp.fb);
    }

    // Every mode should render a visibly distinct framebuffer.
    for (size_t i = 0U; i < frames.size(); ++i)
    {
        for (size_t j = i + 1U; j < frames.size(); ++j)
        {
            EXPECT_NE(frames[i], frames[j])
                << "Mode " << i << " matched mode " << j;
        }
    }
}

TEST(
    ClientUiTest,
    DirtyBandCullingAndSleepBlackout
)
{
    const auto state = makeSampleState();

    vmxDeckClientApp_t app{};
    vmxDeckClientAppInit(&app);

    vmxDeckClientDiag_t diag{};
    diag.linkState = VMXDECK_LINK_READY;

    std::array<uint16_t, kRefStripPixels> bufA{};
    MockDisplay                           disp;
    const vmxDeckUiTarget_t               target{
        .display    = kRefSpec,
        .pStripBufA = bufA.data(),
        .pStripBufB = nullptr,
        .pFlushFn   = &MockDisplay::flushFn,
        .pUserData  = &disp,
        .pShown     = nullptr,
    };

    // Focus VU peak dirty mask updates only 2 strips instead of all 10.
    app.mode            = VMXDECK_APP_MODE_FOCUS_VU;
    const uint32_t mask = vmxDeckUiPeakDirtyMask(app.mode, &kRefSpec);
    EXPECT_EQ(vmxDeckUiRender(&target, &app, &state, &diag, mask), 2U);

    // Settings mode needs 0 peak strips.
    EXPECT_EQ(vmxDeckUiPeakDirtyMask(VMXDECK_APP_MODE_SETTINGS, &kRefSpec), 0U);

    // Sleep mode blacks out every single pixel.
    app.bDisplaySleeping = true;
    EXPECT_EQ(
        vmxDeckUiRender(
            &target, &app, &state, &diag, vmxDeckUiAllStripsMask(&kRefSpec)
        ),
        kRefStripCount
    );
    const bool bAllBlack = std::ranges::all_of(
        disp.fb, [](uint16_t px) { return px == VMXDECK_COL_BLACK; }
    );
    EXPECT_TRUE(bAllBlack);
}

TEST(
    ClientUiTest,
    WaitingOverlayAndDiagnosticsSystemPage
)
{
    vmxDeckClientState_t emptyState{};
    vmxDeckClientStateInit(&emptyState);

    vmxDeckClientApp_t app{};
    vmxDeckClientAppInit(&app);

    vmxDeckClientDiag_t diag{};
    diag.linkState = VMXDECK_LINK_DISCONNECTED;

    std::array<uint16_t, kRefStripPixels> bufA{};
    std::array<uint16_t, kRefStripPixels> bufB{};
    MockDisplay                           disp;
    const vmxDeckUiTarget_t               target{
        .display    = kRefSpec,
        .pStripBufA = bufA.data(),
        .pStripBufB = bufB.data(),
        .pFlushFn   = &MockDisplay::flushFn,
        .pUserData  = &disp,
        .pShown     = nullptr,
    };

    // Disconnected empty state renders Waiting overlay (exercises
    // s_drawWaitingOverlay).
    EXPECT_EQ(
        vmxDeckUiRender(
            &target, &app, &emptyState, &diag, vmxDeckUiAllStripsMask(&kRefSpec)
        ),
        kRefStripCount
    );
    EXPECT_GE(disp.uniqueColors(), 3U);

    // Handshaking empty state also renders cleanly.
    diag.linkState = VMXDECK_LINK_HANDSHAKING;
    EXPECT_EQ(
        vmxDeckUiRender(
            &target, &app, &emptyState, &diag, vmxDeckUiAllStripsMask(&kRefSpec)
        ),
        kRefStripCount
    );

    // Connected Diagnostics Mode: Link Page (scroll 0), System Page (scroll 1
    // -> s_drawDiagPageSystem) and Boot Page (scroll 2).
    const auto sampleState         = makeSampleState();
    app.mode                       = VMXDECK_APP_MODE_DIAGNOSTICS;
    diag.linkState                 = VMXDECK_LINK_READY;
    diag.rtosFreeHeapBytes         = 24576U;
    diag.rtosMinHeapBytes          = 16384U;
    diag.rtosProtoStackLeftBytes   = 840U;
    diag.rtosInputStackLeftBytes   = 560U;
    diag.rtosDisplayStackLeftBytes = 1040U;
    diag.pBoardName                = "BlackPill";

    app.diagScroll = 0U;
    EXPECT_EQ(
        vmxDeckUiRender(
            &target, &app, &sampleState, &diag,
            vmxDeckUiAllStripsMask(&kRefSpec)
        ),
        kRefStripCount
    );
    const auto linkPageFb = disp.fb;

    app.diagScroll = 1U;
    EXPECT_EQ(
        vmxDeckUiRender(
            &target, &app, &sampleState, &diag,
            vmxDeckUiAllStripsMask(&kRefSpec)
        ),
        kRefStripCount
    );
    const auto sysPageFb = disp.fb;

    // Boot page (scroll 2), standalone, then under a bootloader on trial.
    app.diagScroll = 2U;
    EXPECT_EQ(
        vmxDeckUiRender(
            &target, &app, &sampleState, &diag,
            vmxDeckUiAllStripsMask(&kRefSpec)
        ),
        kRefStripCount
    );
    const auto bootStandaloneFb = disp.fb;
    diag.bootloaderVersion      = 0x01000000U;
    diag.bImageConfirmed        = false;
    diag.pResetCause            = "watchdog";
    EXPECT_EQ(
        vmxDeckUiRender(
            &target, &app, &sampleState, &diag,
            vmxDeckUiAllStripsMask(&kRefSpec)
        ),
        kRefStripCount
    );
    EXPECT_NE(bootStandaloneFb, disp.fb);
    EXPECT_NE(sysPageFb, bootStandaloneFb);

    EXPECT_NE(linkPageFb, sysPageFb);
    EXPECT_GE(disp.uniqueColors(), 4U);
}

TEST(
    ClientUiTest,
    DiagnosticsScrollBarLightsThePageShown
)
{
    MockDisplay         disp;
    const auto          state = makeSampleState();
    vmxDeckClientDiag_t diag{};
    vmxDeckClientApp_t  app{};
    vmxDeckClientAppInit(&app);
    app.mode       = VMXDECK_APP_MODE_DIAGNOSTICS;
    diag.linkState = VMXDECK_LINK_READY;

    // The bar's column, right of every value, from the top of the body to the footer.
    constexpr size_t kBarX = 303U;
    for (uint8_t page = 0U; page < VMXDECK_UI_DIAG_PAGES; ++page)
    {
        app.diagScroll = page;
        (void)renderInto(
            &disp, kRefSpec, app, state, diag, vmxDeckUiAllStripsMask(&kRefSpec)
        );
        std::vector<bool> pieces;
        uint16_t          above = VMXDECK_COL_CARD;
        for (size_t y = 32U; y < 208U; ++y)
        {
            const uint16_t px = disp.fb.at((y * kRefSpec.width) + kBarX);
            if ((px != above) && (px != VMXDECK_COL_CARD))
            {
                pieces.push_back(px == VMXDECK_COL_CYAN);
            }
            above = px;
        }
        ASSERT_EQ(pieces.size(), VMXDECK_UI_DIAG_PAGES) << "page " << +page;
        for (size_t i = 0U; i < pieces.size(); ++i)
        {
            EXPECT_EQ(pieces.at(i), i == page) << "page " << +page << ", " << i;
        }
    }
}

/* ==== Other Panel Sizes =================================================== */

namespace
{

class ClientUiReflowTest
: public ::testing::TestWithParam<vmxDeckUiDisplaySpec_t>
{
};

} // namespace

TEST_P(
    ClientUiReflowTest,
    EveryModeFillsThePanelWithoutSpillingIntoHeaderOrFooter
)
{
    const vmxDeckUiDisplaySpec_t spec  = GetParam();
    const uint8_t                count = vmxDeckUiStripCount(&spec);
    ASSERT_TRUE(vmxDeckUiDisplaySpecIsValid(&spec));
    ASSERT_EQ(count, spec.height / spec.stripHeight);

    vmxDeckClientState_t state = makeManyItemsState(14U, 60U);
    state.bHasSelection        = true;
    state.selectedIndex        = 3U;

    vmxDeckClientApp_t app{};
    vmxDeckClientAppInit(&app);
    vmxDeckClientAppSetViewport(
        &app, vmxDeckUiMixerListRows(&spec), vmxDeckUiFaderBankColumns(&spec)
    );

    vmxDeckClientDiag_t diag{};
    diag.linkState = VMXDECK_LINK_READY;

    const auto headerBorderY = static_cast<uint16_t>(23U);
    const auto footerBorderY = static_cast<uint16_t>(spec.height - 24U);

    std::vector<std::vector<uint16_t>> frames;
    for (uint8_t m = 0U; m < static_cast<uint8_t>(VMXDECK_APP_MODE_COUNT); ++m)
    {
        app.mode = static_cast<vmxDeckAppMode_t>(m);
        MockDisplay disp(spec);
        EXPECT_EQ(
            renderInto(
                &disp, spec, app, state, diag, vmxDeckUiAllStripsMask(&spec)
            ),
            count
        );
        EXPECT_EQ(disp.flushCount, count);
        EXPECT_TRUE(disp.rowIsSolid(headerBorderY, VMXDECK_COL_BORDER))
            << "mode " << static_cast<int>(m);
        EXPECT_TRUE(disp.rowIsSolid(footerBorderY, VMXDECK_COL_BORDER))
            << "mode " << static_cast<int>(m);
        EXPECT_GE(disp.uniqueColors(), 4U);
        frames.push_back(disp.fb);
    }
    for (size_t i = 0U; i < frames.size(); ++i)
    {
        for (size_t j = i + 1U; j < frames.size(); ++j)
        {
            EXPECT_NE(frames[i], frames[j])
                << "Mode " << i << " matched mode " << j;
        }
    }
}

TEST_P(
    ClientUiReflowTest,
    PeakOnlyRedrawMatchesAFullRedraw
)
{
    const vmxDeckUiDisplaySpec_t spec = GetParam();

    const vmxDeckClientState_t before = makeManyItemsState(14U, 20U);
    const vmxDeckClientState_t after  = makeManyItemsState(14U, 85U);

    vmxDeckClientApp_t app{};
    vmxDeckClientAppInit(&app);
    vmxDeckClientAppSetViewport(
        &app, vmxDeckUiMixerListRows(&spec), vmxDeckUiFaderBankColumns(&spec)
    );

    vmxDeckClientDiag_t diag{};
    diag.linkState = VMXDECK_LINK_READY;

    for (const vmxDeckAppMode_t mode : {
             VMXDECK_APP_MODE_MIXER_LIST,
             VMXDECK_APP_MODE_FOCUS_VU,
             VMXDECK_APP_MODE_FADER_BANK,
         })
    {
        app.mode            = mode;
        const uint32_t mask = vmxDeckUiPeakDirtyMask(mode, &spec);
        EXPECT_NE(mask, 0U);
        // A subset of the panel; with coarse strips it may be all of it.
        EXPECT_EQ(mask & ~vmxDeckUiAllStripsMask(&spec), 0U);

        // Peaks change, then only the peak strips are redrawn...
        MockDisplay partial(spec);
        (void)renderInto(
            &partial, spec, app, before, diag, vmxDeckUiAllStripsMask(&spec)
        );
        (void)renderInto(&partial, spec, app, after, diag, mask);

        // ...which must give the same frame as redrawing everything.
        MockDisplay full(spec);
        (void)renderInto(
            &full, spec, app, after, diag, vmxDeckUiAllStripsMask(&spec)
        );
        EXPECT_EQ(partial.fb, full.fb) << "mode " << static_cast<int>(mode);
    }
}

INSTANTIATE_TEST_SUITE_P(
    PanelSizes,
    ClientUiReflowTest,
    ::testing::Values(
        vmxDeckUiDisplaySpec_t{.width       = 320U,
                               .height      = 240U,
                               .stripHeight = 24U},
        vmxDeckUiDisplaySpec_t{.width       = 240U,
                               .height      = 240U,
                               .stripHeight = 24U},
        vmxDeckUiDisplaySpec_t{.width       = 240U,
                               .height      = 320U,
                               .stripHeight = 40U},
        vmxDeckUiDisplaySpec_t{.width       = 480U,
                               .height      = 320U,
                               .stripHeight = 32U},
        vmxDeckUiDisplaySpec_t{.width       = 480U,
                               .height      = 320U,
                               .stripHeight = 20U},
        vmxDeckUiDisplaySpec_t{.width       = 320U,
                               .height      = 480U,
                               .stripHeight = 16U},
        vmxDeckUiDisplaySpec_t{.width       = 800U,
                               .height      = 480U,
                               .stripHeight = 15U}
    )
);

TEST(
    ClientUiTest,
    ViewportGrowsWithThePanel
)
{
    const auto rowsCols = [](uint16_t w, uint16_t h)
    {
        const vmxDeckUiDisplaySpec_t spec{
            .width       = w,
            .height      = h,
            .stripHeight = 16U,
        };
        return std::pair<int, int>{vmxDeckUiMixerListRows(&spec),
                                   vmxDeckUiFaderBankColumns(&spec)};
    };
    EXPECT_EQ(rowsCols(320U, 240U), std::make_pair(5, 4));
    EXPECT_EQ(rowsCols(240U, 240U), std::make_pair(5, 3));
    EXPECT_EQ(rowsCols(480U, 320U), std::make_pair(7, 6));
    EXPECT_EQ(rowsCols(320U, 480U), std::make_pair(11, 4));
    EXPECT_EQ(rowsCols(800U, 480U), std::make_pair(11, 10));

    // The app's default viewport is the 320x240 reference layout.
    vmxDeckClientApp_t app{};
    vmxDeckClientAppInit(&app);
    EXPECT_EQ(app.listVisibleRows, vmxDeckUiMixerListRows(&kRefSpec));
    EXPECT_EQ(app.faderVisibleCols, vmxDeckUiFaderBankColumns(&kRefSpec));

    // Scrolling keeps the selection inside the configured window.
    vmxDeckClientState_t state = makeManyItemsState(14U, 50U);
    state.bHasSelection        = true;
    state.selectedIndex        = 8U;
    vmxDeckClientAppSetViewport(&app, 7U, 6U);
    vmxDeckClientAppSyncScroll(&app, &state);
    EXPECT_EQ(app.listScrollTop, 2U);
    EXPECT_EQ(app.faderScrollLeft, 3U);

    // Zero leaves the viewport unchanged.
    vmxDeckClientAppSetViewport(&app, 0U, 0U);
    EXPECT_EQ(app.listVisibleRows, 7U);
    EXPECT_EQ(app.faderVisibleCols, 6U);
}

TEST(
    ClientUiTest,
    RejectsUnsupportedPanelSpecs
)
{
    const auto check = [](uint16_t w, uint16_t h, uint16_t stripH)
    {
        const vmxDeckUiDisplaySpec_t spec{
            .width       = w,
            .height      = h,
            .stripHeight = stripH,
        };
        return vmxDeckUiDisplaySpecIsValid(&spec);
    };
    EXPECT_TRUE(check(320U, 240U, 24U));
    EXPECT_FALSE(check(200U, 240U, 24U));  // narrower than the layout
    EXPECT_FALSE(check(320U, 200U, 20U));  // shorter than the layout
    EXPECT_FALSE(check(320U, 240U, 0U));   // no strips
    EXPECT_FALSE(check(320U, 240U, 25U));  // strips don't tile the height
    EXPECT_FALSE(check(320U, 264U, 8U));   // 33 strips > 32-bit mask
    EXPECT_FALSE(check(2048U, 240U, 24U)); // wider than supported
    EXPECT_FALSE(vmxDeckUiDisplaySpecIsValid(nullptr));

    // Exactly 32 strips uses every mask bit.
    const vmxDeckUiDisplaySpec_t full32{
        .width       = 320U,
        .height      = 256U,
        .stripHeight = 8U,
    };
    EXPECT_EQ(vmxDeckUiStripCount(&full32), 32U);
    EXPECT_EQ(vmxDeckUiAllStripsMask(&full32), UINT32_MAX);

    // An invalid spec renders nothing and reports no strips or rows.
    const vmxDeckUiDisplaySpec_t bad{
        .width       = 320U,
        .height      = 240U,
        .stripHeight = 25U,
    };
    EXPECT_EQ(vmxDeckUiStripCount(&bad), 0U);
    EXPECT_EQ(vmxDeckUiAllStripsMask(&bad), 0U);
    EXPECT_EQ(vmxDeckUiMixerListRows(&bad), 0U);
    EXPECT_EQ(vmxDeckUiFaderBankColumns(&bad), 0U);
    EXPECT_EQ(vmxDeckUiPeakDirtyMask(VMXDECK_APP_MODE_MIXER_LIST, &bad), 0U);

    const vmxDeckClientState_t state = makeSampleState();
    vmxDeckClientApp_t         app{};
    vmxDeckClientAppInit(&app);
    const vmxDeckClientDiag_t diag{};
    MockDisplay               disp;
    EXPECT_EQ(renderInto(&disp, bad, app, state, diag, UINT32_MAX), 0U);
    EXPECT_EQ(disp.flushCount, 0U);
}

/* ==== Sending Only What Changed =========================================== */

namespace
{

/** @brief A deck with a panel that remembers what it shows, and one that is always redrawn. */
class ChangesOnly
{
  public:
    ChangesOnly()
    {
        vmxDeckClientAppInit(&app);
        state = makeSampleState();
        for (std::uint16_t handle = 20U; handle < 28U; ++handle)
        {
            const std::string name = "Session " + std::to_string(handle);
            vmxDeckMessage_t  msg{};
            msg.header.version                  = VMXDECK_PROTOCOL_VERSION;
            msg.header.msgType                  = VMXDECK_MSG_SESSION_ADDED;
            msg.body.sessionAdded.sessionHandle = handle;
            msg.body.sessionAdded.deviceHandle  = 1U;
            msg.body.sessionAdded.state         = VMXDECK_SESSION_STATE_ACTIVE;
            msg.body.sessionAdded.controlCapability = VMXDECK_CONTROL_FULL;
            msg.body.sessionAdded.volume = vmxDeckUq115FromPercent(50U);
            vmxDeckCopyName(
                msg.body.sessionAdded.name, &msg.body.sessionAdded.nameLen,
                name.c_str(), name.size()
            );
            vmxDeckClientStateApplyMessage(&state, &msg);
        }
        diag.linkState   = VMXDECK_LINK_READY;
        shown.pChecksums = m_checksums.data();
        m_partial.width  = m_full.width;
        m_partial.height = m_full.height;
    }

    /** @brief Draws on both, and requires the same picture. Pixels m_sent, in thousandths. */
    std::uint32_t draw()
    {
        const vmxDeckUiTarget_t target{
            .display    = kRefSpec,
            .pStripBufA = m_bufA.data(),
            .pStripBufB = m_bufB.data(),
            .pFlushFn   = &ChangesOnly::flush,
            .pUserData  = this,
            .pShown     = &shown,
        };
        m_sent = 0U;
        EXPECT_EQ(
            vmxDeckUiRender(
                &target, &app, &state, &diag, vmxDeckUiAllStripsMask(&kRefSpec)
            ),
            kRefStripCount
        );
        (void)renderInto(
            &m_full, kRefSpec, app, state, diag,
            vmxDeckUiAllStripsMask(&kRefSpec)
        );
        EXPECT_EQ(m_partial.fb, m_full.fb);
        return static_cast<std::uint32_t>((m_sent * 1000U) / m_full.fb.size());
    }

    vmxDeckClientApp_t   app{};
    vmxDeckClientState_t state{};
    vmxDeckClientDiag_t  diag{};
    vmxDeckUiShown_t     shown{};

  private:
    static void flush(
        std::uint16_t        x0,
        std::uint16_t        y0,
        std::uint16_t        x1,
        std::uint16_t        y1,
        const std::uint16_t *pPixels,
        void                *pSelf
    )
    {
        auto &self   = *static_cast<ChangesOnly *>(pSelf);
        self.m_sent += static_cast<std::size_t>(x1 - x0 + 1U) * (y1 - y0 + 1U);
        MockDisplay::flushFn(x0, y0, x1, y1, pPixels, &self.m_partial);
    }

    std::array<std::uint32_t, VMXDECK_UI_BLOCKS(std::size_t{320U}, 240U, 24U)>
                                               m_checksums{};
    std::array<std::uint16_t, kRefStripPixels> m_bufA{};
    std::array<std::uint16_t, kRefStripPixels> m_bufB{};
    MockDisplay                                m_partial;
    MockDisplay                                m_full;
    std::size_t                                m_sent = 0U;
};

} // namespace

TEST(
    ClientUiChangesTest,
    ThePictureIsTheSameAndOnlyWhatChangedIsSent
)
{
    ChangesOnly deck;
    EXPECT_EQ(deck.draw(), 1000U) << "at first nothing is known";
    EXPECT_EQ(deck.draw(), 0U) << "nothing has changed";

    struct Limits
    {
        vmxDeckAppMode_t mode;
        std::uint32_t    knob;   /**< One step of knob 1. */
        std::uint32_t    volume; /**< Of the selected item. */
        std::uint32_t    meters; /**< Of every item. */
    };
    constexpr std::array<Limits, 3U> kLimits = {
        Limits{
            .mode   = VMXDECK_APP_MODE_FOCUS_VU,
            .knob   = 850U,
            .volume = 100U,
            .meters = 120U,
        },
        Limits{
            .mode   = VMXDECK_APP_MODE_FADER_BANK,
            .knob   = 450U,
            .volume = 80U,
            .meters = 120U,
        },
        Limits{
            .mode   = VMXDECK_APP_MODE_MIXER_LIST,
            .knob   = 450U,
            .volume = 120U,
            .meters = 150U,
        },
    };
    std::uint8_t percent = 40U;
    for (const Limits &most : kLimits)
    {
        SCOPED_TRACE(static_cast<int>(most.mode));
        deck.app.mode = most.mode;
        EXPECT_EQ(deck.draw(), 1000U) << "another mode is another picture";
        (void)vmxDeckClientStateMoveSelection(&deck.state, -20);
        (void)deck.draw();

        (void)vmxDeckClientStateMoveSelection(&deck.state, 1);
        vmxDeckClientAppSyncScroll(&deck.app, &deck.state);
        const std::uint32_t knob = deck.draw();
        EXPECT_GT(knob, 0U);
        EXPECT_LE(knob, most.knob);

        vmxDeckClientItemRef_t ref{};
        ASSERT_TRUE(vmxDeckClientStateGetSelected(&deck.state, &ref));
        ASSERT_FALSE(ref.bIsDevice);
        deck.state.sessions[ref.slot].volume =
            vmxDeckUq115FromPercent(++percent);
        const std::uint32_t volume = deck.draw();
        EXPECT_GT(volume, 0U);
        EXPECT_LE(volume, most.volume);

        percent = static_cast<std::uint8_t>(percent + 9U);
        for (auto &session : deck.state.sessions)
        {
            session.peak = vmxDeckUq115FromPercent(percent);
        }
        const std::uint32_t meters = deck.draw();
        EXPECT_GT(meters, 0U);
        EXPECT_LE(meters, most.meters);
    }
}

TEST(
    ClientUiChangesTest,
    APanelThatHasLostItsPictureGetsAllOfIt
)
{
    ChangesOnly deck;
    (void)deck.draw();
    deck.shown.knownStrips = 0U;
    EXPECT_EQ(deck.draw(), 1000U);
}
