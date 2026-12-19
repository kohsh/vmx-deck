/**
 * @file ClientFrontPanelSimTest.cpp
 * @brief Unit tests for VMX Deck's front-panel specification
 *        (`vmxdeck::client_front_panel_sim::DeckPanelSpec`). Generic panel
 *        layout, multi-knob input, CLI parsing, USB host link, bench sidebar
 *        and `BenchHost` are tested in Embr (`embr_sim_panel_tests` and
 *        `embr_boot_bench_tests`).
 */

/* ==== Library Includes ==================================================== */
#include <gtest/gtest.h>
#include <vmxdeck/client_front_panel_sim/DeckPanelSpec.h>

/* ==== Standard Library Includes =========================================== */
#include <string>
#include <vector>

namespace
{

using namespace vmxdeck::client_front_panel_sim;

} // namespace

TEST(
    ClientFrontPanelSimTest,
    DeckLayoutAndKnobsMatchBoardSpec
)
{
    const embr::sim::PanelLayout lay = makeDeckLayout(false);
    EXPECT_EQ(lay.lcd.w, static_cast<int>(kLcdWidth) * lay.scale);
    EXPECT_EQ(lay.lcd.h, static_cast<int>(kLcdHeight) * lay.scale);
    EXPECT_EQ(lay.sidebar.w, 0);

    const embr::sim::PanelLayout withSide = makeDeckLayout(true);
    EXPECT_EQ(withSide.deckW, lay.deckW);
    EXPECT_GT(withSide.sidebar.w, 0);

    const auto knobs = makeDeckKnobs(lay);
    ASSERT_EQ(knobs.size(), 2U);
    EXPECT_EQ(knobs[0].id, kNavKnobId);
    EXPECT_EQ(knobs[0].title, "K1: NAV");
    EXPECT_EQ(knobs[0].wheelSign, -1);
    EXPECT_EQ(knobs[0].dragSign, 1);
    EXPECT_EQ(knobs[0].rightClickLongPressMs, embr::sim::kDefaultLongPressMs);

    EXPECT_EQ(knobs[1].id, kVolKnobId);
    EXPECT_EQ(knobs[1].title, "K2: VOL");
    EXPECT_EQ(knobs[1].wheelSign, 1);
    EXPECT_EQ(knobs[1].dragSign, -1);
    EXPECT_EQ(knobs[1].rightClickLongPressMs, 0U);
}

TEST(
    ClientFrontPanelSimTest,
    DeckSidebarConfigAndStepValidation
)
{
    const embr::sim::PanelLayout lay = makeDeckLayout(true);
    embr::sim::PanelSimOptions   opts;
    opts.host        = "127.0.0.1";
    opts.usbPort     = 9102U;
    opts.usbDataPort = 9101U;
    opts.packageDir  = "/tmp/vmxdeck-packages";

    const embr::boot::BenchHostConfig cfg = makeDeckBenchConfig(opts, lay);
    EXPECT_EQ(cfg.holdButtonId, kVolKnobId);
    EXPECT_EQ(cfg.holdDurationMs, kHoldVolKnobMs);
    EXPECT_EQ(cfg.packageDir, "/tmp/vmxdeck-packages");
    EXPECT_EQ(cfg.labels.resetHoldButton, "RESET+VOL");
    EXPECT_EQ(cfg.labels.deviceOnlyChecks, "DECK ONLY");

    EXPECT_EQ(
        parseDeckSidebarAction("reset-vol"),
        embr::boot::SidebarAction::ResetHoldingButton
    );
    EXPECT_EQ(
        parseDeckSidebarAction("touch"), embr::boot::SidebarAction::Touch
    );
    EXPECT_EQ(
        parseDeckSidebarAction("update"), embr::boot::SidebarAction::StartUpdate
    );
    EXPECT_EQ(
        parseDeckSidebarAction("unknown"), embr::boot::SidebarAction::None
    );

    const std::vector<embr::sim::TimedStep> validSteps = {
        {
            .atMs  = 100U,
            .kind  = embr::sim::TimedStep::Kind::Press,
            .value = "vol-knob",
        },
        {
            .atMs  = 200U,
            .kind  = embr::sim::TimedStep::Kind::Press,
            .value = "reset-vol",
        },
        {
            .atMs  = 250U,
            .kind  = embr::sim::TimedStep::Kind::Press,
            .value = "touch",
        },
        {
            .atMs  = 300U,
            .kind  = embr::sim::TimedStep::Kind::Snapshot,
            .value = "out.bmp",
        },
    };
    std::string error;
    EXPECT_TRUE(validateDeckSteps(validSteps, error)) << error;

    const std::vector<embr::sim::TimedStep> badSteps = {
        {
            .atMs  = 100U,
            .kind  = embr::sim::TimedStep::Kind::Press,
            .value = "nonsense",
        },
    };
    EXPECT_FALSE(validateDeckSteps(badSteps, error));
    EXPECT_FALSE(error.empty());
}
