/**
 * @file DeckPanelSpec.cpp
 * @brief VMX Deck front-panel definitions on top of Embr's digital twins.
 * @ingroup vmxdeck_client_front_panel_sim
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_front_panel_sim/DeckPanelSpec.h>

namespace vmxdeck::client_front_panel_sim
{

embr::sim::PanelLayout
makeDeckLayout
(
    bool bHostSidebar
)
{
    return embr::sim::computePanelLayout(
        kLcdWidth, kLcdHeight, 2U, bHostSidebar
    );
}

std::vector<embr::sim::KnobWidget>
makeDeckKnobs
(
    const embr::sim::PanelLayout &layout
)
{
    const int k1X = !layout.knobXs.empty() ? layout.knobXs[0] : 0;
    const int k2X = (layout.knobXs.size() >= 2U) ? layout.knobXs[1] : 0;
    return {
        embr::sim::KnobWidget{
            .id                    = kNavKnobId,
            .cx                    = k1X,
            .cy                    = layout.knobY,
            .radius                = 42,
            .title                 = "K1: NAV",
            .subtitle              = "W/S TURN  TAB: MODE  L: SLEEP",
            .wheelSign             = -1,
            .dragSign              = 1,
            .rightClickLongPressMs = embr::sim::kDefaultLongPressMs,
        },
        embr::sim::KnobWidget{
            .id                    = kVolKnobId,
            .cx                    = k2X,
            .cy                    = layout.knobY,
            .radius                = 42,
            .title                 = "K2: VOL",
            .subtitle              = "A/D TURN  M/CLICK: MUTE",
            .wheelSign             = 1,
            .dragSign              = -1,
            .rightClickLongPressMs = 0U,
        },
    };
}

embr::boot::BenchSidebarLabels
makeDeckSidebarLabels()
{
    return embr::boot::BenchSidebarLabels{
        .noUsbHint        = "NO USB HOST (RUN THE DECK ON USB-C)",
        .resetHoldButton  = "RESET+VOL",
        .deviceOnlyChecks = "DECK ONLY",
        .bothChecks       = "COMPUTER, THEN DECK",
    };
}

embr::boot::BenchHostConfig
makeDeckBenchConfig
(
    const embr::sim::PanelSimOptions &opts,
    const embr::sim::PanelLayout     &layout
)
{
    return embr::boot::BenchHostConfig{
        .host           = opts.host,
        .usbCommandPort = opts.usbPort,
        .usbDataPort    = opts.usbDataPort,
        .packageDir     = opts.packageDir,
        .sidebarArea    = layout.sidebar,
        .consentPrompt  = "PRESS THE VOL KNOB TO ACCEPT",
        .labels         = makeDeckSidebarLabels(),
        .holdButtonId   = kVolKnobId,
        .holdDurationMs = kHoldVolKnobMs,
    };
}

embr::boot::SidebarAction
parseDeckSidebarAction
(
    std::string_view name
)
{
    return embr::boot::sidebarActionFromName(name, kResetHoldActionName);
}

bool
validateDeckSteps
(
    const std::vector<embr::sim::TimedStep> &steps,
    std::string                             &error
)
{
    error.clear();
    for (const embr::sim::TimedStep &step : steps)
    {
        if (step.kind != embr::sim::TimedStep::Kind::Press)
        {
            continue;
        }
        if (step.value == kVolPressActionName)
        {
            continue;
        }
        if (parseDeckSidebarAction(step.value) ==
            embr::boot::SidebarAction::None)
        {
            error = "No sidebar action " + step.value;
            return false;
        }
    }
    return true;
}

} // namespace vmxdeck::client_front_panel_sim
