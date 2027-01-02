/**
 * @file DeckPanelRendererTest.cpp
 * @brief Headless SDL2 software-renderer tests and tolerant pixel snapshots
 *        for `DeckPanelRenderer` and `SdlDraw`.
 */

/* ==== Application Includes ================================================ */
#include "DeckPanelRenderer.h"
#include "PanelTestSupport.h"
#include "SdlDraw.h"

/* ==== Library Includes ==================================================== */
#include <SDL.h>
#include <embr/boot/bench/BenchSidebar.h>
#include <embr/sim/panel/KnobController.h>
#include <embr/sim/panel/PanelLayout.h>
#include <embr/sim/panel/RenodeBridgeClient.h>
#include <gtest/gtest.h>
#include <vmxdeck/client_front_panel_sim/DeckPanelSpec.h>

/* ==== Standard Library Includes =========================================== */
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace
{

using embr::boot::SidebarAction;
using embr::boot::SidebarTone;
using embr::boot::SidebarWidget;
using embr::boot::SidebarWidgetKind;
using embr::sim::KnobController;
using embr::sim::KnobWidget;
using embr::sim::PanelLayout;
using embr::sim::PanelRect;
using embr::sim::PanelSnapshot;
using vmxdeck::client_front_panel_sim::kLcdHeight;
using vmxdeck::client_front_panel_sim::kLcdWidth;
using vmxdeck::client_front_panel_sim::kNavKnobId;
using vmxdeck::client_front_panel_sim::kVolKnobId;
using vmxdeck::client_front_panel_sim::makeDeckKnobs;
using vmxdeck::client_front_panel_sim::makeDeckLayout;
using vmxdeck::client_front_panel_sim::detail::DeckPanelRenderer;
using vmxdeck::client_front_panel_sim::detail::drawCircleOutline;
using vmxdeck::client_front_panel_sim::detail::drawFilledCircle;
using vmxdeck::client_front_panel_sim::detail::drawText;
using vmxdeck::client_front_panel_sim::detail::fillRect;
using vmxdeck::client_front_panel_sim::detail::saveFramebufferBmp;
using vmxdeck::client_front_panel_sim::detail::saveWindowBmp;
using vmxdeck::testing::expectPanelSnapshot;
using vmxdeck::testing::loadBmpImage;
using vmxdeck::testing::PanelCanvas;
using vmxdeck::testing::ScratchDir;
using vmxdeck::testing::SnapshotMatch;

/* ==== Constants =========================================================== */

constexpr uint32_t kBgRgb          = 0x0D1117U;
constexpr uint32_t kSidebarBgRgb   = 0x11161DU;
constexpr uint32_t kBorderRgb      = 0x30363DU;
constexpr uint32_t kLedLitRgb      = 0x38BDF8U;
constexpr uint32_t kLedOffRgb      = 0x1E293BU;
constexpr uint32_t kNavAccentRgb   = 0x34D399U;
constexpr uint32_t kVolAccentRgb   = 0xA78BFAU;
constexpr uint32_t kPressedRingRgb = 0xFACC15U;
constexpr uint32_t kCapIdleRgb     = 0x161B22U;
constexpr uint32_t kNormalTextRgb  = 0xF0F6FCU;
constexpr uint32_t kHeadingTextRgb = 0x38BDF8U;
constexpr uint32_t kDimTextRgb     = 0x8B949EU;
constexpr uint32_t kGoodTextRgb    = 0x34D399U;
constexpr uint32_t kBadTextRgb     = 0xEF4444U;
constexpr uint32_t kWarnTextRgb    = 0xF59E0BU;
constexpr uint32_t kDisabledTxtRgb = 0x475569U;
constexpr uint32_t kLatchedFillRgb = 0x451A03U;
constexpr uint32_t kProgressRgb    = 0x166534U;
constexpr uint32_t kWhiteRgb       = 0xFFFFFFU;
constexpr uint16_t kRgb565Red      = 0xF800U;
constexpr uint16_t kRgb565Green    = 0x07E0U;
constexpr uint16_t kRgb565Blue     = 0x001FU;

/* ==== Internal Types ====================================================== */

/** @brief RAII RGB565 streaming texture filled with a solid colour. */
class SolidLcdTexture
{
  public:
    SolidLcdTexture(
        SDL_Renderer *pRenderer,
        uint16_t      fillRgb565
    )
    {
        m_pTex = SDL_CreateTexture(
            pRenderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING,
            static_cast<int>(kLcdWidth), static_cast<int>(kLcdHeight)
        );
        if (m_pTex != nullptr)
        {
            const std::vector<uint16_t> pixels(
                static_cast<size_t>(kLcdWidth) *
                    static_cast<size_t>(kLcdHeight),
                fillRgb565
            );
            (void)SDL_UpdateTexture(
                m_pTex, nullptr, pixels.data(), static_cast<int>(kLcdWidth) * 2
            );
        }
    }

    ~SolidLcdTexture()
    {
        if (m_pTex != nullptr)
        {
            SDL_DestroyTexture(m_pTex);
            m_pTex = nullptr;
        }
    }

    SolidLcdTexture(const SolidLcdTexture &)            = delete;
    SolidLcdTexture &operator=(const SolidLcdTexture &) = delete;
    SolidLcdTexture(SolidLcdTexture &&)                 = delete;
    SolidLcdTexture &operator=(SolidLcdTexture &&)      = delete;

    [[nodiscard]] SDL_Texture *get() const
    {
        return m_pTex;
    }

  private:
    SDL_Texture *m_pTex = nullptr;
};

/* ==== Forward Declarations ================================================ */

SDL_Rect knobBounds(const KnobWidget &knob, int margin);
void     clearCanvas(SDL_Renderer *pRenderer);

/* ==== Static Function Implementations ===================================== */

SDL_Rect
knobBounds
(
    const KnobWidget &knob,
    int               margin
)
{
    const int extent = knob.radius + margin;
    return SDL_Rect{
        .x = knob.cx - extent,
        .y = knob.cy - extent,
        .w = extent * 2,
        .h = extent * 2,
    };
}

void
clearCanvas
(
    SDL_Renderer *pRenderer
)
{
    (void)SDL_SetRenderDrawColor(pRenderer, 0, 0, 0, 255);
    (void)SDL_RenderClear(pRenderer);
}

} // namespace

/* ==== Tests =============================================================== */

TEST(
    DeckPanelRendererTest,
    StatusStripShowsLedAndConnectionState
)
{
    const PanelLayout layout = makeDeckLayout(false);
    PanelCanvas       canvas(layout.windowW, layout.windowH);
    ASSERT_TRUE(canvas.isValid());
    const SolidLcdTexture   lcd(canvas.renderer(), 0U);
    const DeckPanelRenderer renderer(layout);
    const KnobController    knobs(makeDeckKnobs(layout));

    const int      ledCx = layout.deckW - 245;
    const int      ledCy = 16;
    const SDL_Rect ledRect{
        .x = ledCx - 7,
        .y = ledCy - 7,
        .w = 14,
        .h = 14,
    };
    const SDL_Rect emuRect{
        .x = layout.deckW - 120,
        .y = 8,
        .w = 60,
        .h = 16,
    };

    PanelSnapshot snap;
    snap.bConnected = false;
    snap.bLedOn     = false;
    renderer.render(canvas.renderer(), lcd.get(), snap, knobs, {}, "");

    EXPECT_EQ(canvas.pixel(ledCx, ledCy), kLedOffRgb);
    EXPECT_EQ(canvas.count(ledRect, kLedLitRgb), 0);
    EXPECT_GT(canvas.count(emuRect, kBadTextRgb), 0);
    EXPECT_EQ(canvas.count(emuRect, kGoodTextRgb), 0);

    snap.bConnected = true;
    snap.bLedOn     = true;
    renderer.render(canvas.renderer(), lcd.get(), snap, knobs, {}, "");

    EXPECT_EQ(canvas.pixel(ledCx, ledCy), kLedLitRgb);
    EXPECT_GT(canvas.count(ledRect, kLedLitRgb), 40);
    EXPECT_GT(canvas.count(emuRect, kGoodTextRgb), 0);
    EXPECT_EQ(canvas.count(emuRect, kBadTextRgb), 0);
}

TEST(
    DeckPanelRendererTest,
    LcdTextureBezelAndBacklightDimming
)
{
    const PanelLayout layout = makeDeckLayout(false);
    PanelCanvas       canvas(layout.windowW, layout.windowH);
    ASSERT_TRUE(canvas.isValid());
    const SolidLcdTexture   lcd(canvas.renderer(), kRgb565Red);
    const DeckPanelRenderer renderer(layout);
    const KnobController    knobs(makeDeckKnobs(layout));

    const int lcdMidX = layout.lcd.x + (layout.lcd.w / 2);
    const int lcdMidY = layout.lcd.y + (layout.lcd.h / 2);

    PanelSnapshot snap;
    snap.bConnected   = true;
    snap.backlightPct = 100U;
    renderer.render(canvas.renderer(), lcd.get(), snap, knobs, {}, "");

    const uint32_t fullPx  = canvas.pixel(lcdMidX, lcdMidY);
    const uint32_t fullRed = (fullPx >> 16U) & 0xFFU;
    EXPECT_GE(fullRed, 248U);
    EXPECT_EQ(fullPx & 0x00FFFFU, 0U);
    EXPECT_EQ(canvas.pixel(layout.lcd.x, layout.lcd.y), fullPx);
    EXPECT_EQ(
        canvas.pixel(
            layout.lcd.x + layout.lcd.w - 1, layout.lcd.y + layout.lcd.h - 1
        ),
        fullPx
    );

    // Bezel sits 4 px outside layout.lcd on every side.
    EXPECT_EQ(canvas.pixel(layout.lcd.x - 4, layout.lcd.y - 4), kBorderRgb);
    EXPECT_EQ(
        canvas.pixel(layout.lcd.x + layout.lcd.w + 3, layout.lcd.y - 4),
        kBorderRgb
    );
    EXPECT_EQ(
        canvas.pixel(layout.lcd.x - 4, layout.lcd.y + layout.lcd.h + 3),
        kBorderRgb
    );
    EXPECT_EQ(canvas.pixel(layout.lcd.x - 1, lcdMidY), kBgRgb);

    snap.backlightPct = 50U;
    renderer.render(canvas.renderer(), lcd.get(), snap, knobs, {}, "");
    const uint32_t dimPx  = canvas.pixel(lcdMidX, lcdMidY);
    const uint32_t dimRed = (dimPx >> 16U) & 0xFFU;
    EXPECT_GT(dimRed, 0U);
    EXPECT_LT(dimRed, fullRed);
    EXPECT_EQ(dimPx & 0x00FFFFU, 0U);

    snap.backlightPct = 0U;
    renderer.render(canvas.renderer(), lcd.get(), snap, knobs, {}, "");
    EXPECT_EQ(canvas.pixel(lcdMidX, lcdMidY), 0U);
    EXPECT_EQ(canvas.pixel(layout.lcd.x, layout.lcd.y), 0U);
}

TEST(
    DeckPanelRendererTest,
    KnobPressHighlightAndRotationPointer
)
{
    const PanelLayout layout = makeDeckLayout(false);
    PanelCanvas       canvas(layout.windowW, layout.windowH);
    ASSERT_TRUE(canvas.isValid());
    const SolidLcdTexture   lcd(canvas.renderer(), 0U);
    const DeckPanelRenderer renderer(layout);
    KnobController          knobs(makeDeckKnobs(layout));
    const PanelSnapshot     snap;

    const KnobWidget *pNav = knobs.knob(kNavKnobId);
    const KnobWidget *pVol = knobs.knob(kVolKnobId);
    ASSERT_NE(pNav, nullptr);
    ASSERT_NE(pVol, nullptr);
    const SDL_Rect navRect = knobBounds(*pNav, 6);
    const SDL_Rect volRect = knobBounds(*pVol, 6);
    const SDL_Rect capRect = knobBounds(*pNav, -6);

    renderer.render(canvas.renderer(), lcd.get(), snap, knobs, {}, "");
    EXPECT_EQ(canvas.count(navRect, kPressedRingRgb), 0);
    EXPECT_EQ(canvas.count(volRect, kPressedRingRgb), 0);
    EXPECT_GT(canvas.count(navRect, kNavAccentRgb), 100);
    EXPECT_GT(canvas.count(volRect, kVolAccentRgb), 100);
    const std::string capBefore = canvas.art(capRect);

    // Pressing NAV turns only NAV's ring yellow.
    (void)knobs.setButton(kNavKnobId, true);
    renderer.render(canvas.renderer(), lcd.get(), snap, knobs, {}, "");
    EXPECT_GT(canvas.count(navRect, kPressedRingRgb), 100);
    EXPECT_EQ(canvas.count(navRect, kNavAccentRgb), 0);
    EXPECT_EQ(canvas.count(volRect, kPressedRingRgb), 0);
    EXPECT_GT(canvas.count(volRect, kVolAccentRgb), 100);

    // Pressing VOL turns only VOL's ring yellow.
    (void)knobs.setButton(kNavKnobId, false);
    (void)knobs.setButton(kVolKnobId, true);
    renderer.render(canvas.renderer(), lcd.get(), snap, knobs, {}, "");
    EXPECT_GT(canvas.count(volRect, kPressedRingRgb), 100);
    EXPECT_EQ(canvas.count(navRect, kPressedRingRgb), 0);

    // Rotating NAV moves its pointer inside the cap.
    (void)knobs.setButton(kVolKnobId, false);
    (void)knobs.rotateEncoder(kNavKnobId, 3);
    renderer.render(canvas.renderer(), lcd.get(), snap, knobs, {}, "");
    const std::string capAfter = canvas.art(capRect);
    EXPECT_NE(capBefore, capAfter);

    const KnobWidget *pNavAfter = knobs.knob(kNavKnobId);
    ASSERT_NE(pNavAfter, nullptr);
    const auto newAngle = static_cast<double>(pNavAfter->angleRad);
    const int  newPtrX =
        pNavAfter->cx + static_cast<int>(std::round(std::cos(newAngle) * 24.0));
    const int newPtrY =
        pNavAfter->cy + static_cast<int>(std::round(std::sin(newAngle) * 24.0));
    EXPECT_EQ(canvas.pixel(pNavAfter->cx, pNavAfter->cy - 24), kCapIdleRgb);
    EXPECT_EQ(canvas.pixel(newPtrX, newPtrY), kNavAccentRgb);
}

TEST(
    DeckPanelRendererTest,
    SidebarDrawnOnlyWhenLayoutIncludesUsbSidebar
)
{
    const PanelLayout noSide   = makeDeckLayout(false);
    const PanelLayout withSide = makeDeckLayout(true);
    PanelCanvas       canvas(withSide.windowW, withSide.windowH);
    ASSERT_TRUE(canvas.isValid());
    const SolidLcdTexture lcd(canvas.renderer(), 0U);
    const KnobController  knobs(makeDeckKnobs(noSide));
    const PanelSnapshot   snap;

    const std::vector<SidebarWidget> widgets = {
        SidebarWidget{
            .kind = SidebarWidgetKind::Label,
            .rect =
                PanelRect{
                    .x = withSide.sidebar.x,
                    .y = withSide.sidebar.y,
                    .w = withSide.sidebar.w,
                    .h = 12,
                },
            .text = "STATUS",
            .tone = SidebarTone::Heading,
        },
    };
    const SDL_Rect rightStrip{
        .x = noSide.deckW,
        .y = 0,
        .w = withSide.windowW - noSide.deckW,
        .h = withSide.windowH,
    };

    const DeckPanelRenderer rendererNoSide(noSide);
    rendererNoSide.render(
        canvas.renderer(), lcd.get(), snap, knobs, widgets, "TOUR TEXT"
    );
    EXPECT_EQ(canvas.count(rightStrip, kBgRgb), rightStrip.w * rightStrip.h);
    EXPECT_EQ(canvas.count(rightStrip, kSidebarBgRgb), 0);

    const DeckPanelRenderer rendererWithSide(withSide);
    rendererWithSide.render(
        canvas.renderer(), lcd.get(), snap, knobs, widgets, "TOUR TEXT"
    );
    EXPECT_EQ(canvas.pixel(withSide.deckW, withSide.windowH / 2), kBorderRgb);
    EXPECT_GT(canvas.count(rightStrip, kSidebarBgRgb), 10000);
    EXPECT_GT(canvas.count(rightStrip, kHeadingTextRgb), 0);
}

TEST(
    DeckPanelRendererTest,
    SidebarLabelsRenderEveryTone
)
{
    const PanelLayout layout = makeDeckLayout(true);
    PanelCanvas       canvas(layout.windowW, layout.windowH);
    ASSERT_TRUE(canvas.isValid());
    const SolidLcdTexture   lcd(canvas.renderer(), 0U);
    const DeckPanelRenderer renderer(layout);
    const KnobController    knobs(makeDeckKnobs(layout));
    const PanelSnapshot     snap;

    struct ToneSpec
    {
        SidebarTone tone;
        uint32_t    rgb;
    };
    static constexpr ToneSpec kTones[] = {
        {.tone = SidebarTone::Normal, .rgb = kNormalTextRgb},
        {.tone = SidebarTone::Heading, .rgb = kHeadingTextRgb},
        {.tone = SidebarTone::Dim, .rgb = kDimTextRgb},
        {.tone = SidebarTone::Good, .rgb = kGoodTextRgb},
        {.tone = SidebarTone::Bad, .rgb = kBadTextRgb},
        {.tone = SidebarTone::Warn, .rgb = kWarnTextRgb},
    };

    std::vector<SidebarWidget> widgets;
    int                        y = layout.sidebar.y + 8;
    for (const ToneSpec &spec : kTones)
    {
        widgets.push_back(
            SidebarWidget{
                .kind = SidebarWidgetKind::Label,
                .rect =
                    PanelRect{
                        .x = layout.sidebar.x,
                        .y = y,
                        .w = 120,
                        .h = 14,
                    },
                .text = "HELLO",
                .tone = spec.tone,
            }
        );
        y += 20;
    }

    renderer.render(canvas.renderer(), lcd.get(), snap, knobs, widgets, "");

    for (size_t i = 0U; i < widgets.size(); ++i)
    {
        const PanelRect &r = widgets[i].rect;
        const SDL_Rect   box{.x = r.x, .y = r.y, .w = r.w, .h = r.h};
        EXPECT_GT(canvas.count(box, kTones[i].rgb), 0) << "tone index " << i;
        for (size_t j = 0U; j < widgets.size(); ++j)
        {
            if (j != i)
            {
                EXPECT_EQ(canvas.count(box, kTones[j].rgb), 0)
                    << "unexpected colour from tone " << j << " in label " << i;
            }
        }
    }
}

TEST(
    DeckPanelRendererTest,
    SidebarButtonsShowEnabledDisabledAndLatchedStates
)
{
    const PanelLayout layout = makeDeckLayout(true);
    PanelCanvas       canvas(layout.windowW, layout.windowH);
    ASSERT_TRUE(canvas.isValid());
    const SolidLcdTexture   lcd(canvas.renderer(), 0U);
    const DeckPanelRenderer renderer(layout);
    const KnobController    knobs(makeDeckKnobs(layout));
    const PanelSnapshot     snap;

    const int                        x       = layout.sidebar.x;
    const int                        y       = layout.sidebar.y + 8;
    const std::vector<SidebarWidget> widgets = {
        SidebarWidget{
            .kind     = SidebarWidgetKind::ActionButton,
            .rect     = PanelRect{.x = x, .y = y, .w = 140, .h = 26},
            .text     = "ENABLED",
            .action   = SidebarAction::Reset,
            .bEnabled = true,
            .bLatched = false,
        },
        SidebarWidget{
            .kind     = SidebarWidgetKind::ActionButton,
            .rect     = PanelRect{.x = x, .y = y + 34, .w = 140, .h = 26},
            .text     = "DISABLED",
            .action   = SidebarAction::StartUpdate,
            .bEnabled = false,
            .bLatched = false,
        },
        SidebarWidget{
            .kind     = SidebarWidgetKind::ActionButton,
            .rect     = PanelRect{.x = x, .y = y + 68, .w = 140, .h = 26},
            .text     = "LATCHED",
            .action   = SidebarAction::ToggleSleep,
            .bEnabled = true,
            .bLatched = true,
        },
    };

    renderer.render(canvas.renderer(), lcd.get(), snap, knobs, widgets, "");

    const SDL_Rect enabledBox{.x = x, .y = y, .w = 140, .h = 26};
    EXPECT_EQ(canvas.pixel(x, y), kHeadingTextRgb);
    EXPECT_EQ(canvas.pixel(x + 2, y + 2), kCapIdleRgb);
    EXPECT_GT(canvas.count(enabledBox, kNormalTextRgb), 0);

    const SDL_Rect disabledBox{.x = x, .y = y + 34, .w = 140, .h = 26};
    EXPECT_EQ(canvas.pixel(x, y + 34), kBorderRgb);
    EXPECT_EQ(canvas.pixel(x + 2, y + 36), kCapIdleRgb);
    EXPECT_GT(canvas.count(disabledBox, kDisabledTxtRgb), 0);
    EXPECT_EQ(canvas.count(disabledBox, kNormalTextRgb), 0);

    const SDL_Rect latchedBox{.x = x, .y = y + 68, .w = 140, .h = 26};
    EXPECT_EQ(canvas.pixel(x, y + 68), kWarnTextRgb);
    EXPECT_EQ(canvas.pixel(x + 2, y + 70), kLatchedFillRgb);
    EXPECT_GT(canvas.count(latchedBox, kNormalTextRgb), 0);
}

TEST(
    DeckPanelRendererTest,
    SidebarProgressBarLevelsAndClamping
)
{
    const PanelLayout layout = makeDeckLayout(true);
    PanelCanvas       canvas(layout.windowW, layout.windowH);
    ASSERT_TRUE(canvas.isValid());
    const SolidLcdTexture   lcd(canvas.renderer(), 0U);
    const DeckPanelRenderer renderer(layout);
    const KnobController    knobs(makeDeckKnobs(layout));
    const PanelSnapshot     snap;

    // Interior width is 200 px (w - 4) so 50% maps cleanly to 100 px.
    const PanelRect barRect{
        .x = layout.sidebar.x,
        .y = layout.sidebar.y + 10,
        .w = 204,
        .h = 26,
    };
    const SDL_Rect leftHalf{
        .x = barRect.x + 2,
        .y = barRect.y + 2,
        .w = 100,
        .h = barRect.h - 4,
    };
    const SDL_Rect rightHalf{
        .x = barRect.x + 102,
        .y = barRect.y + 2,
        .w = 100,
        .h = barRect.h - 4,
    };
    const SDL_Rect fullBar{
        .x = barRect.x,
        .y = barRect.y,
        .w = barRect.w,
        .h = barRect.h,
    };
    const SDL_Rect pastBar{
        .x = barRect.x + barRect.w,
        .y = barRect.y,
        .w = 80,
        .h = barRect.h,
    };

    const auto renderPercent = [&](int pct)
    {
        const std::vector<SidebarWidget> widgets = {
            SidebarWidget{
                .kind    = SidebarWidgetKind::ProgressBar,
                .rect    = barRect,
                .text    = "FLASH",
                .percent = pct,
            },
        };
        renderer.render(canvas.renderer(), lcd.get(), snap, knobs, widgets, "");
    };

    renderPercent(-1);
    EXPECT_EQ(canvas.pixel(barRect.x, barRect.y), kBorderRgb);
    EXPECT_EQ(canvas.count(fullBar, kProgressRgb), 0);
    const int idleTextPixels = canvas.count(fullBar, kNormalTextRgb);

    renderPercent(0);
    EXPECT_EQ(canvas.count(fullBar, kProgressRgb), 0);
    EXPECT_GT(canvas.count(fullBar, kNormalTextRgb), idleTextPixels);

    renderPercent(50);
    EXPECT_GT(canvas.count(leftHalf, kProgressRgb), 1000);
    EXPECT_EQ(canvas.count(rightHalf, kProgressRgb), 0);

    renderPercent(100);
    EXPECT_GT(canvas.count(leftHalf, kProgressRgb), 1000);
    EXPECT_GT(canvas.count(rightHalf, kProgressRgb), 1000);

    renderPercent(150);
    EXPECT_GT(canvas.count(leftHalf, kProgressRgb), 1000);
    EXPECT_GT(canvas.count(rightHalf, kProgressRgb), 1000);
    EXPECT_EQ(canvas.count(pastBar, kProgressRgb), 0);
}

TEST(
    DeckPanelRendererTest,
    SidebarCaptionWrapsToFourLinesAndIsAbsentWhenEmpty
)
{
    const PanelLayout layout = makeDeckLayout(true);
    PanelCanvas       canvas(layout.windowW, layout.windowH);
    ASSERT_TRUE(canvas.isValid());
    const SolidLcdTexture   lcd(canvas.renderer(), 0U);
    const DeckPanelRenderer renderer(layout);
    const KnobController    knobs(makeDeckKnobs(layout));
    const PanelSnapshot     snap;

    const int      captionTop = layout.windowH - 72;
    const SDL_Rect captionArea{
        .x = layout.sidebar.x,
        .y = captionTop,
        .w = layout.sidebar.w,
        .h = layout.windowH - captionTop,
    };

    renderer.render(canvas.renderer(), lcd.get(), snap, knobs, {}, "");
    EXPECT_EQ(canvas.count(captionArea, kPressedRingRgb), 0);
    EXPECT_EQ(canvas.count(captionArea, kWhiteRgb), 0);

    const std::string longCaption =
        "FIRST LINE OF THE TOUR CAPTION TEXT HERE "
        "SECOND LINE OF THE TOUR CAPTION TEXT HERE "
        "THIRD LINE OF THE TOUR CAPTION TEXT HERE "
        "FOURTH LINE OF THE TOUR CAPTION TEXT HERE "
        "FIFTH LINE THAT MUST BE DROPPED COMPLETELY";
    renderer.render(canvas.renderer(), lcd.get(), snap, knobs, {}, longCaption);

    const SDL_Rect tourHeading{
        .x = layout.sidebar.x,
        .y = captionTop,
        .w = 40,
        .h = 10,
    };
    EXPECT_GT(canvas.count(tourHeading, kPressedRingRgb), 0);

    for (int line = 0; line < 4; ++line)
    {
        const SDL_Rect lineBand{
            .x = layout.sidebar.x,
            .y = captionTop + 16 + (line * 12),
            .w = layout.sidebar.w,
            .h = 8,
        };
        EXPECT_GT(canvas.count(lineBand, kWhiteRgb), 0) << "line " << line;
    }

    const int      belowLinesY = captionTop + 16 + (4 * 12);
    const SDL_Rect belowLines{
        .x = layout.sidebar.x,
        .y = belowLinesY,
        .w = layout.sidebar.w,
        .h = layout.windowH - belowLinesY,
    };
    EXPECT_EQ(canvas.count(belowLines, kWhiteRgb), 0);
}

TEST(
    DeckPanelRendererTest,
    DrawTextMapsNonAsciiAndDelToQuestionMark
)
{
    PanelCanvas canvas(24, 16);
    ASSERT_TRUE(canvas.isValid());
    const SDL_Rect  box{.x = 0, .y = 0, .w = 12, .h = 12};
    const SDL_Color white{.r = 255, .g = 255, .b = 255, .a = 255};

    clearCanvas(canvas.renderer());
    drawText(canvas.renderer(), 2, 2, "?", 1, white);
    EXPECT_GT(canvas.count(box, kWhiteRgb), 0);
    const std::string expected = canvas.art(box);

    clearCanvas(canvas.renderer());
    drawText(canvas.renderer(), 2, 2, "\x80", 1, white);
    EXPECT_EQ(canvas.art(box), expected);

    clearCanvas(canvas.renderer());
    drawText(canvas.renderer(), 2, 2, "\x7F", 1, white);
    EXPECT_EQ(canvas.art(box), expected);
}

TEST(
    DeckPanelRendererTest,
    CirclePrimitivesAreSymmetric
)
{
    PanelCanvas canvas(51, 51);
    ASSERT_TRUE(canvas.isValid());
    const SDL_Color cyan{.r = 56, .g = 189, .b = 248, .a = 255};
    constexpr int   kCx     = 25;
    constexpr int   kCy     = 25;
    constexpr int   kRadius = 10;

    clearCanvas(canvas.renderer());
    drawFilledCircle(canvas.renderer(), kCx, kCy, kRadius, cyan);
    EXPECT_EQ(canvas.pixel(kCx, kCy), kLedLitRgb);
    EXPECT_EQ(canvas.pixel(kCx + kRadius + 2, kCy), 0U);
    for (int dy = -kRadius - 2; dy <= kRadius + 2; ++dy)
    {
        for (int dx = -kRadius - 2; dx <= kRadius + 2; ++dx)
        {
            const uint32_t px = canvas.pixel(kCx + dx, kCy + dy);
            EXPECT_EQ(px, canvas.pixel(kCx - dx, kCy + dy));
            EXPECT_EQ(px, canvas.pixel(kCx + dx, kCy - dy));
        }
    }

    clearCanvas(canvas.renderer());
    drawCircleOutline(canvas.renderer(), kCx, kCy, kRadius, cyan);
    EXPECT_EQ(canvas.pixel(kCx, kCy), 0U);
    EXPECT_EQ(canvas.pixel(kCx + kRadius, kCy), kLedLitRgb);
    EXPECT_EQ(canvas.pixel(kCx - kRadius, kCy), kLedLitRgb);
    EXPECT_EQ(canvas.pixel(kCx, kCy + kRadius), kLedLitRgb);
    EXPECT_EQ(canvas.pixel(kCx, kCy - kRadius), kLedLitRgb);
    for (int dy = -kRadius - 2; dy <= kRadius + 2; ++dy)
    {
        for (int dx = -kRadius - 2; dx <= kRadius + 2; ++dx)
        {
            const uint32_t px = canvas.pixel(kCx + dx, kCy + dy);
            EXPECT_EQ(px, canvas.pixel(kCx - dx, kCy + dy));
            EXPECT_EQ(px, canvas.pixel(kCx + dx, kCy - dy));
        }
    }
}

TEST(
    DeckPanelRendererTest,
    SaveBmpWritesReadableFilesAndIgnoresMissingDirectory
)
{
    const ScratchDir scratch;
    ASSERT_FALSE(scratch.path().empty());

    // RGB565 framebuffer BMP: left red, top-right green, bottom-right blue.
    constexpr int         kFbW = 16;
    constexpr int         kFbH = 8;
    std::vector<uint16_t> fb(
        static_cast<size_t>(kFbW) * static_cast<size_t>(kFbH), kRgb565Red
    );
    for (int y = 0; y < kFbH; ++y)
    {
        for (int x = kFbW / 2; x < kFbW; ++x)
        {
            const size_t idx =
                (static_cast<size_t>(y) * static_cast<size_t>(kFbW)) +
                static_cast<size_t>(x);
            fb[idx] = (y < (kFbH / 2)) ? kRgb565Green : kRgb565Blue;
        }
    }
    const std::filesystem::path fbPath = scratch.path() / "fb.bmp";
    saveFramebufferBmp(fb, kFbW, kFbH, fbPath.string().c_str());
    const auto loadedFb = loadBmpImage(fbPath);
    ASSERT_TRUE(loadedFb.has_value());
    EXPECT_EQ(loadedFb->width, kFbW);
    EXPECT_EQ(loadedFb->height, kFbH);
    EXPECT_EQ(loadedFb->pixel(2, 2), 0xFF0000U);
    EXPECT_EQ(loadedFb->pixel(12, 1), 0x00FF00U);
    EXPECT_EQ(loadedFb->pixel(12, 6), 0x0000FFU);

    // Window renderer BMP.
    PanelCanvas canvas(32, 24);
    ASSERT_TRUE(canvas.isValid());
    fillRect(
        canvas.renderer(), SDL_Rect{.x = 0, .y = 0, .w = 32, .h = 24},
        SDL_Color{.r = 0x12, .g = 0x34, .b = 0x56, .a = 255}
    );
    fillRect(
        canvas.renderer(), SDL_Rect{.x = 8, .y = 6, .w = 10, .h = 8},
        SDL_Color{.r = 0xAB, .g = 0xCD, .b = 0xEF, .a = 255}
    );
    const std::filesystem::path winPath = scratch.path() / "win.bmp";
    saveWindowBmp(canvas.renderer(), winPath.string());
    const auto loadedWin = loadBmpImage(winPath);
    ASSERT_TRUE(loadedWin.has_value());
    EXPECT_EQ(loadedWin->width, 32);
    EXPECT_EQ(loadedWin->height, 24);
    EXPECT_EQ(loadedWin->pixel(0, 0), 0x123456U);
    EXPECT_EQ(loadedWin->pixel(10, 8), 0xABCDEFU);

    // Saving into a nonexistent directory leaves no file.
    const std::filesystem::path missingPath =
        scratch.path() / "no_such_dir" / "win.bmp";
    saveWindowBmp(canvas.renderer(), missingPath.string());
    EXPECT_FALSE(std::filesystem::exists(missingPath));
}

TEST(
    DeckPanelRendererTest,
    StatusStripSnapshotsMatchGolden
)
{
    const PanelLayout layout = makeDeckLayout(false);
    PanelCanvas       canvas(layout.windowW, layout.windowH);
    ASSERT_TRUE(canvas.isValid());
    const SolidLcdTexture   lcd(canvas.renderer(), 0U);
    const DeckPanelRenderer renderer(layout);
    const KnobController    knobs(makeDeckKnobs(layout));
    const SDL_Rect          strip{.x = 0, .y = 0, .w = layout.deckW, .h = 28};

    PanelSnapshot snap;
    snap.bConnected   = false;
    snap.bLedOn       = false;
    snap.backlightPct = 100U;
    renderer.render(canvas.renderer(), lcd.get(), snap, knobs, {}, "");
    expectPanelSnapshot("panel_status_waiting", canvas.art(strip));

    snap.bConnected   = true;
    snap.bLedOn       = true;
    snap.backlightPct = 100U;
    renderer.render(canvas.renderer(), lcd.get(), snap, knobs, {}, "");
    expectPanelSnapshot("panel_status_live", canvas.art(strip));
}

TEST(
    DeckPanelRendererTest,
    KnobSnapshotsMatchGolden
)
{
    const PanelLayout layout = makeDeckLayout(false);
    PanelCanvas       canvas(layout.windowW, layout.windowH);
    ASSERT_TRUE(canvas.isValid());
    const SolidLcdTexture   lcd(canvas.renderer(), 0U);
    const DeckPanelRenderer renderer(layout);
    KnobController          knobs(makeDeckKnobs(layout));
    const PanelSnapshot     snap;

    const KnobWidget *pNav = knobs.knob(kNavKnobId);
    ASSERT_NE(pNav, nullptr);
    const SDL_Rect knobWithTitle{
        .x = pNav->cx - 48,
        .y = pNav->cy - 48,
        .w = 96,
        .h = 122,
    };

    renderer.render(canvas.renderer(), lcd.get(), snap, knobs, {}, "");
    expectPanelSnapshot(
        "panel_knob_idle", canvas.art(knobWithTitle), SnapshotMatch::RoundShapes
    );

    (void)knobs.setButton(kNavKnobId, true);
    renderer.render(canvas.renderer(), lcd.get(), snap, knobs, {}, "");
    expectPanelSnapshot(
        "panel_knob_pressed", canvas.art(knobWithTitle),
        SnapshotMatch::RoundShapes
    );
}

TEST(
    DeckPanelRendererTest,
    SidebarSnapshotMatchesGolden
)
{
    const PanelLayout layout = makeDeckLayout(true);
    PanelCanvas       canvas(layout.windowW, layout.windowH);
    ASSERT_TRUE(canvas.isValid());
    const SolidLcdTexture   lcd(canvas.renderer(), 0U);
    const DeckPanelRenderer renderer(layout);
    const KnobController    knobs(makeDeckKnobs(layout));
    const PanelSnapshot     snap;

    const int                        x       = layout.sidebar.x;
    const int                        y0      = layout.sidebar.y;
    const std::vector<SidebarWidget> widgets = {
        SidebarWidget{
            .kind = SidebarWidgetKind::Label,
            .rect = PanelRect{.x = x, .y = y0, .w = 160, .h = 12},
            .text = "BENCH",
            .tone = SidebarTone::Heading,
        },
        SidebarWidget{
            .kind     = SidebarWidgetKind::ActionButton,
            .rect     = PanelRect{.x = x, .y = y0 + 16, .w = 160, .h = 22},
            .text     = "RESET",
            .action   = SidebarAction::Reset,
            .bEnabled = true,
            .bLatched = false,
        },
        SidebarWidget{
            .kind     = SidebarWidgetKind::ActionButton,
            .rect     = PanelRect{.x = x, .y = y0 + 42, .w = 160, .h = 22},
            .text     = "UPDATE",
            .action   = SidebarAction::StartUpdate,
            .bEnabled = false,
            .bLatched = false,
        },
        SidebarWidget{
            .kind     = SidebarWidgetKind::ActionButton,
            .rect     = PanelRect{.x = x, .y = y0 + 68, .w = 160, .h = 22},
            .text     = "WAKE",
            .action   = SidebarAction::ToggleSleep,
            .bEnabled = true,
            .bLatched = true,
        },
        SidebarWidget{
            .kind    = SidebarWidgetKind::ProgressBar,
            .rect    = PanelRect{.x = x, .y = y0 + 94, .w = 160, .h = 22},
            .text    = "FLASH",
            .percent = 60,
        },
    };
    renderer.render(canvas.renderer(), lcd.get(), snap, knobs, widgets, "");

    const SDL_Rect region{
        .x = x - 4,
        .y = y0 - 4,
        .w = 168,
        .h = 124,
    };
    expectPanelSnapshot("panel_sidebar", canvas.art(region));
}
