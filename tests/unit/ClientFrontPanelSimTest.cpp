/**
 * @file ClientFrontPanelSimTest.cpp
 * @brief Unit tests for `vmxdeck::client_front_panel_sim`: the window's
 *        layout, the knobs' input and the computer's sidebar. Embr tests the
 *        bridge, its protocol, the USB host link and the faults.
 */

/* ==== Library Includes ==================================================== */
#include <gtest/gtest.h>
#include <vmxdeck/client_front_panel_sim/HostSidebar.h>
#include <vmxdeck/client_front_panel_sim/KnobController.h>
#include <vmxdeck/client_front_panel_sim/PanelLayout.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace
{

using namespace vmxdeck::client_front_panel_sim;

} // namespace

/* ==== Tests =============================================================== */

TEST(
    ClientFrontPanelSimTest,
    PanelLayoutMatchesTheReferenceEnclosure
)
{
    // 320x240 at 2x is the original 700x692 enclosure.
    const PanelLayout ref = computePanelLayout(320U, 240U);
    EXPECT_EQ(ref.scale, 2);
    EXPECT_EQ(ref.windowW, 700);
    EXPECT_EQ(ref.windowH, 692);
    EXPECT_EQ(ref.lcd.x, 30);
    EXPECT_EQ(ref.lcd.y, 36);
    EXPECT_EQ(ref.lcd.w, 640);
    EXPECT_EQ(ref.lcd.h, 480);
    EXPECT_EQ(ref.knobY, 586);
    EXPECT_EQ(ref.knob1X, 185);
    EXPECT_EQ(ref.knob2X, 515);
    EXPECT_EQ(ref.hostSidebar.w, 0); // no host controls asked for

    // The host controls add a strip on the right; the deck stays put.
    const PanelLayout side = computePanelLayout(320U, 240U, true);
    EXPECT_EQ(side.windowW, 1020);
    EXPECT_EQ(side.windowH, ref.windowH);
    EXPECT_EQ(side.lcd.x, ref.lcd.x);
    EXPECT_EQ(side.knob1X, ref.knob1X);
    EXPECT_EQ(side.knob2X, ref.knob2X);
    EXPECT_GE(side.hostSidebar.x, ref.windowW);
    EXPECT_LE(side.hostSidebar.x + side.hostSidebar.w, side.windowW);
    EXPECT_LE(side.hostSidebar.y + side.hostSidebar.h, side.windowH);

    // The default controller places its knobs for the board's panel.
    const PanelLayout board = computePanelLayout(kLcdWidth, kLcdHeight);
    const FrontPanelInputController ctrl;
    EXPECT_EQ(ctrl.knob1().cx, board.knob1X);
    EXPECT_EQ(ctrl.knob2().cx, board.knob2X);
    EXPECT_EQ(ctrl.knob1().cy, board.knobY);
    EXPECT_EQ(ctrl.knob2().cy, board.knobY);
}

TEST(
    ClientFrontPanelSimTest,
    PanelLayoutGrowsWithTheLcd
)
{
    struct Case
    {
        uint16_t w;
        uint16_t h;
        int      scale;
    };
    for (const Case &c : {
             Case{.w = 240U, .h = 240U, .scale = 2},
             Case{.w = 400U, .h = 300U, .scale = 2},
             Case{.w = 480U, .h = 320U, .scale = 1},
             Case{.w = 800U, .h = 480U, .scale = 1},
         })
    {
        const PanelLayout lay = computePanelLayout(c.w, c.h);
        SCOPED_TRACE(testing::Message() << c.w << "x" << c.h);
        EXPECT_EQ(lay.scale, c.scale);
        EXPECT_EQ(lay.lcd.w, c.w * c.scale);
        EXPECT_EQ(lay.lcd.h, c.h * c.scale);

        // LCD centred with at least 30 px either side, inside the window.
        EXPECT_GE(lay.lcd.x, 30);
        EXPECT_EQ(lay.lcd.x, lay.windowW - (lay.lcd.x + lay.lcd.w));
        EXPECT_GE(lay.windowW, 700);

        // Knobs below the LCD, apart, and fully inside the window.
        const int r = 42 + kKnobHitPadding;
        EXPECT_GT(lay.knobY - r, lay.lcd.y + lay.lcd.h);
        EXPECT_LT(lay.knobY + r, lay.windowH);
        EXPECT_LT(lay.knob1X + r, lay.knob2X - r);
        EXPECT_GE(lay.knob1X - r, 0);
        EXPECT_LE(lay.knob2X + r, lay.windowW);
    }
}

TEST(
    ClientFrontPanelSimTest,
    KnobControllerWheelDragClickAndLongPress
)
{
    FrontPanelInputController ctrl;
    const KnobWidget          k1 = ctrl.knob1();
    const KnobWidget          k2 = ctrl.knob2();

    // Hit testing inside vs outside padded radius.
    EXPECT_TRUE(hitKnob(k1, k1.cx, k1.cy));
    EXPECT_TRUE(hitKnob(k1, k1.cx + k1.radius + kKnobHitPadding, k1.cy));
    EXPECT_FALSE(hitKnob(k1, k1.cx + k1.radius + kKnobHitPadding + 1, k1.cy));

    // Wheel up on K1 -> navigate up (-1); wheel up on K2 -> volume up (+1).
    const auto w1 = ctrl.onMouseWheel(k1.cx, k1.cy, 1);
    ASSERT_EQ(w1.size(), 1U);
    EXPECT_EQ(w1[0], (PanelCommand{PanelCommand::Kind::Encoder, 1U, -1}));

    const auto w2 = ctrl.onMouseWheel(k2.cx, k2.cy, 1);
    ASSERT_EQ(w2.size(), 1U);
    EXPECT_EQ(w2[0], (PanelCommand{PanelCommand::Kind::Encoder, 2U, 1}));

    // Pure click on K1: press on down, release on up.
    const auto down1 = ctrl.onMouseDown(k1.cx, k1.cy, true, false, 100U);
    ASSERT_EQ(down1.size(), 1U);
    EXPECT_EQ(down1[0], (PanelCommand{PanelCommand::Kind::Button, 1U, 1}));
    EXPECT_TRUE(ctrl.knob1().bPressed);

    const auto up1 = ctrl.onMouseUp(true);
    ASSERT_EQ(up1.size(), 1U);
    EXPECT_EQ(up1[0], (PanelCommand{PanelCommand::Kind::Button, 1U, 0}));
    EXPECT_FALSE(ctrl.knob1().bPressed);

    // Click-and-drag upward on K2 cancels button press first and emits
    // positive volume detents.
    const auto down2 = ctrl.onMouseDown(k2.cx, k2.cy, true, false, 200U);
    ASSERT_EQ(down2.size(), 1U);
    EXPECT_EQ(down2[0], (PanelCommand{PanelCommand::Kind::Button, 2U, 1}));

    const auto drag2 = ctrl.onMouseMove(k2.cy - (kPixelsPerDetent * 2));
    ASSERT_EQ(drag2.size(), 2U);
    EXPECT_EQ(drag2[0], (PanelCommand{PanelCommand::Kind::Button, 2U, 0}));
    EXPECT_EQ(drag2[1], (PanelCommand{PanelCommand::Kind::Encoder, 2U, 2}));
    EXPECT_FALSE(ctrl.knob2().bPressed);

    // Mouse up after drag-cancelled click does not emit a duplicate button
    // release.
    EXPECT_TRUE(ctrl.onMouseUp(true).empty());

    // Right-click on K1 triggers timed 850 ms long-press released by tick().
    const auto hold = ctrl.onMouseDown(k1.cx, k1.cy, false, true, 1000U);
    ASSERT_EQ(hold.size(), 1U);
    EXPECT_EQ(hold[0], (PanelCommand{PanelCommand::Kind::Button, 1U, 1}));
    EXPECT_TRUE(ctrl.isTimedHoldActive());
    EXPECT_TRUE(ctrl.tick(1849U).empty());

    const auto rel = ctrl.tick(1850U);
    ASSERT_EQ(rel.size(), 1U);
    EXPECT_EQ(rel[0], (PanelCommand{PanelCommand::Kind::Button, 1U, 0}));
    EXPECT_FALSE(ctrl.isTimedHoldActive());
    EXPECT_FALSE(ctrl.knob1().bPressed);

    // Direct setButton() + invalid channel guard.
    const auto btnDown = ctrl.setButton(1U, true);
    ASSERT_EQ(btnDown.size(), 1U);
    EXPECT_EQ(btnDown[0], (PanelCommand{PanelCommand::Kind::Button, 1U, 1}));
    EXPECT_TRUE(ctrl.knob1().bPressed);

    const auto btnUp = ctrl.setButton(1U, false);
    ASSERT_EQ(btnUp.size(), 1U);
    EXPECT_EQ(btnUp[0], (PanelCommand{PanelCommand::Kind::Button, 1U, 0}));
    EXPECT_FALSE(ctrl.knob1().bPressed);
    EXPECT_TRUE(ctrl.setButton(9U, true).empty());

    // Custom geometry constructor preserves caller-specified knob centers.
    KnobWidget customK1{};
    customK1.id = 1U;
    customK1.cx = 111;
    customK1.cy = 222;
    KnobWidget customK2{};
    customK2.id = 2U;
    customK2.cx = 333;
    customK2.cy = 444;
    const FrontPanelInputController customCtrl(customK1, customK2);
    EXPECT_EQ(customCtrl.knob1().cx, 111);
    EXPECT_EQ(customCtrl.knob2().cy, 444);
}

TEST(
    ClientFrontPanelSimTest,
    HostSidebarLaysOutItsWidgetsInsideItsArea
)
{
    const PanelLayout lay = computePanelLayout(320U, 240U, true);
    const HostSidebar sidebar(
        lay.hostSidebar, {"01-good-1.0.0", "02-good-1.1.0"}
    );
    UsbHostState usb;
    usb.bConnected  = true;
    usb.bConfigured = true;
    BenchState bench;
    bench.info = {"BOOTLOADER 0.1.0  PROTOCOL 1.0"};
    bench.job  = "UPDATE";
    bench.result =
        "a result long enough to wrap onto a second line of the sidebar's text";

    const auto  widgets = sidebar.widgets(usb, bench);
    const auto &area    = lay.hostSidebar;
    for (const SidebarWidget &w : widgets)
    {
        SCOPED_TRACE(w.text);
        EXPECT_GE(w.rect.x, area.x);
        EXPECT_GE(w.rect.y, area.y);
        EXPECT_LE(w.rect.x + w.rect.w, area.x + area.w);
        EXPECT_LE(w.rect.y + w.rect.h, area.y + area.h);
        if (w.kind != SidebarWidgetKind::ProgressBar)
        {
            // Labels fit their widget.
            EXPECT_LE(
                static_cast<int>(w.text.size()) * kSidebarCharW, w.rect.w
            );
        }
    }
    // Buttons don't overlap.
    for (size_t i = 0; i < widgets.size(); ++i)
    {
        for (size_t j = i + 1; j < widgets.size(); ++j)
        {
            const auto &a = widgets[i].rect;
            const auto &b = widgets[j].rect;
            if (widgets[i].kind != SidebarWidgetKind::Button ||
                widgets[j].kind != SidebarWidgetKind::Button)
            {
                continue;
            }
            EXPECT_TRUE(
                a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y ||
                b.y + b.h <= a.y
            ) << widgets[i].text
              << " / " << widgets[j].text;
        }
    }
    // Every action has its button.
    for (const SidebarAction action : {
             SidebarAction::ToggleSleep,
             SidebarAction::OpenPort,
             SidebarAction::ClosePort,
             SidebarAction::Touch,
             SidebarAction::Reset,
             SidebarAction::ResetHoldingKnob,
             SidebarAction::PowerCycle,
             SidebarAction::ReadInfo,
             SidebarAction::RebootToApp,
             SidebarAction::StayInBootloader,
             SidebarAction::PreviousPackage,
             SidebarAction::NextPackage,
             SidebarAction::PreviousFault,
             SidebarAction::NextFault,
             SidebarAction::EarlierFault,
             SidebarAction::LaterFault,
             SidebarAction::ToggleHostChecks,
             SidebarAction::StartUpdate,
         })
    {
        EXPECT_TRUE(
            std::ranges::any_of(
                widgets,
                [action](const SidebarWidget &w) { return w.action == action; }
            )
        ) << static_cast<int>(action);
    }
}

TEST(
    ClientFrontPanelSimTest,
    HostSidebarEnablesWhatTheStateAllowsAndClicksHitButtons
)
{
    const PanelLayout lay = computePanelLayout(320U, 240U, true);
    const HostSidebar sidebar(lay.hostSidebar, {"01-good-1.0.0"});
    const auto        find = [](const std::vector<SidebarWidget> &widgets,
                                SidebarAction action) -> const SidebarWidget &
    {
        return *std::ranges::find_if(
            widgets,
            [action](const SidebarWidget &w) { return w.action == action; }
        );
    };

    // No USB host: nothing to press.
    auto widgets = sidebar.widgets(UsbHostState{}, BenchState{});
    EXPECT_FALSE(find(widgets, SidebarAction::Reset).bEnabled);
    EXPECT_FALSE(find(widgets, SidebarAction::StartUpdate).bEnabled);
    const auto &reset = find(widgets, SidebarAction::Reset);
    EXPECT_EQ(
        HostSidebar::actionAt(widgets, reset.rect.x + 1, reset.rect.y + 1),
        SidebarAction::None
    );

    // Connected and idle: all of it.
    UsbHostState usb;
    usb.bConnected    = true;
    widgets           = sidebar.widgets(usb, BenchState{});
    const auto &start = find(widgets, SidebarAction::StartUpdate);
    EXPECT_TRUE(start.bEnabled);
    EXPECT_EQ(
        HostSidebar::actionAt(widgets, start.rect.x + 2, start.rect.y + 2),
        SidebarAction::StartUpdate
    );
    EXPECT_EQ(HostSidebar::actionAt(widgets, 0, 0), SidebarAction::None);
    // One package: no choosing; no fault: no timing.
    EXPECT_FALSE(find(widgets, SidebarAction::NextPackage).bEnabled);
    EXPECT_FALSE(find(widgets, SidebarAction::LaterFault).bEnabled);

    // A job running: no second job, but the board's buttons still work
    // (faults by hand).
    BenchState busy;
    busy.bBusy   = true;
    busy.job     = "UPDATE";
    busy.percent = 40;
    widgets      = sidebar.widgets(usb, busy);
    EXPECT_FALSE(find(widgets, SidebarAction::StartUpdate).bEnabled);
    EXPECT_FALSE(find(widgets, SidebarAction::ReadInfo).bEnabled);
    EXPECT_TRUE(find(widgets, SidebarAction::PowerCycle).bEnabled);
    const auto bar = std::ranges::find_if(
        widgets, [](const SidebarWidget &w)
        { return w.kind == SidebarWidgetKind::ProgressBar; }
    );
    ASSERT_NE(bar, widgets.end());
    EXPECT_EQ(bar->percent, 40);

    // Asleep: the toggle says WAKE and shows it is latched.
    usb.bSuspended = true;
    widgets        = sidebar.widgets(usb, BenchState{});
    EXPECT_EQ(find(widgets, SidebarAction::ToggleSleep).text, "WAKE");
    EXPECT_TRUE(find(widgets, SidebarAction::ToggleSleep).bLatched);
}

TEST(
    ClientFrontPanelSimTest,
    HostSidebarChoosesThePackageTheFaultAndItsTiming
)
{
    HostSidebar sidebar(
        PanelRect{.x = 0, .y = 0, .w = 300, .h = 600}, {"a", "b", "c"}
    );
    EXPECT_EQ(sidebar.packageIndex(), 0);
    EXPECT_TRUE(sidebar.choose(SidebarAction::PreviousPackage));
    EXPECT_EQ(sidebar.packageIndex(), 2); // wraps
    EXPECT_TRUE(sidebar.choose(SidebarAction::NextPackage));
    EXPECT_EQ(sidebar.packageIndex(), 0);

    EXPECT_EQ(sidebar.faultPlan().fault, UpdateFault::None);
    EXPECT_TRUE(sidebar.choose(SidebarAction::NextFault));
    EXPECT_EQ(sidebar.faultPlan().fault, UpdateFault::ResetDevice);
    EXPECT_TRUE(sidebar.choose(SidebarAction::PreviousFault));
    EXPECT_TRUE(sidebar.choose(SidebarAction::PreviousFault));
    EXPECT_EQ(sidebar.faultPlan().fault, UpdateFault::CorruptData); // wraps

    EXPECT_FALSE(sidebar.faultPlan().bSkipHostChecks);
    EXPECT_TRUE(sidebar.choose(SidebarAction::ToggleHostChecks));
    EXPECT_TRUE(sidebar.faultPlan().bSkipHostChecks);

    EXPECT_EQ(sidebar.faultPlan().atPercent, 50);
    for (int i = 0; i < 8; ++i)
    {
        EXPECT_TRUE(sidebar.choose(SidebarAction::LaterFault));
    }
    EXPECT_EQ(sidebar.faultPlan().atPercent, 100); // capped
    for (int i = 0; i < 12; ++i)
    {
        EXPECT_TRUE(sidebar.choose(SidebarAction::EarlierFault));
    }
    EXPECT_EQ(sidebar.faultPlan().atPercent, 0);

    // Not a choice: the caller carries it out.
    EXPECT_FALSE(sidebar.choose(SidebarAction::Reset));
    EXPECT_FALSE(sidebar.choose(SidebarAction::StartUpdate));

    HostSidebar none(PanelRect{.x = 0, .y = 0, .w = 300, .h = 600}, {});
    EXPECT_EQ(none.packageIndex(), -1);
    EXPECT_TRUE(none.choose(SidebarAction::NextPackage));
    EXPECT_EQ(none.packageIndex(), -1);
}

TEST(
    ClientFrontPanelSimTest,
    SidebarActionNamesAndUsbHostCommandsRoundTrip
)
{
    EXPECT_EQ(sidebarActionFromName("touch"), SidebarAction::Touch);
    EXPECT_EQ(
        sidebarActionFromName("reset-vol"), SidebarAction::ResetHoldingKnob
    );
    EXPECT_EQ(sidebarActionFromName("update"), SidebarAction::StartUpdate);
    EXPECT_EQ(
        sidebarActionFromName("host-checks"), SidebarAction::ToggleHostChecks
    );
    EXPECT_EQ(sidebarActionFromName("nonsense"), SidebarAction::None);

    EXPECT_EQ(usbHostCommandText(UsbHostCommand::Touch), "touch");
    EXPECT_EQ(usbHostCommandText(UsbHostCommand::Reset), "reset");
    EXPECT_EQ(usbHostCommandText(UsbHostCommand::PowerCycle), "powercycle");
    EXPECT_EQ(usbHostCommandText(UsbHostCommand::OpenPort), "open");
    EXPECT_EQ(usbHostCommandText(UsbHostCommand::ClosePort), "close");

    EXPECT_STREQ(updateFaultLabel(UpdateFault::PowerCut), "POWER CUT");
}
