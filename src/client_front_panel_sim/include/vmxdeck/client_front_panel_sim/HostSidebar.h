/**
 * @file HostSidebar.h
 * @brief The computer's controls beside the front panel: the USB host, the
 *        board's reset and power, and firmware updates with faults. A model
 *        of widgets the SDL shell draws and clicks, testable without SDL.
 * @ingroup vmxdeck_client_front_panel_sim
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <embr/boot/bench/FirmwareBench.h>
#include <embr/sim/panel/UsbHostLink.h>
#include <vmxdeck/client_front_panel_sim/PanelLayout.h>

/* ==== Standard Library Includes =========================================== */
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace vmxdeck::client_front_panel_sim
{

/**
 * @addtogroup vmxdeck_client_front_panel_sim
 * @{
 */

// The sidebar drives Embr's firmware bench and USB host link.
using embr::boot::BenchState;
using embr::boot::FaultPlan;
using embr::boot::kUpdateFaultCount;
using embr::boot::UpdateFault;
using embr::boot::updateFaultLabel;
using embr::sim::UsbHostCommand;
using embr::sim::UsbHostState;

/** @brief What a sidebar button does. */
enum class SidebarAction : uint8_t
{
    None,
    ToggleSleep,      ///< The computer sleeps or wakes.
    OpenPort,         ///< An app opens the serial port.
    ClosePort,        ///< It closes it.
    Touch,            ///< The 1200-baud touch.
    Reset,            ///< The reset button.
    ResetHoldingKnob, ///< Reset with the VOL knob held (into the bootloader).
    PowerCycle,       ///< Power off and on.
    ReadInfo,         ///< Ask the bootloader what it holds.
    RebootToApp,      ///< Restart the device into its app.
    StayInBootloader, ///< Restart it into the bootloader.
    PreviousPackage,  ///< Choose the package before.
    NextPackage,      ///< Choose the package after.
    PreviousFault,    ///< Choose the fault before.
    NextFault,        ///< Choose the fault after.
    EarlierFault,     ///< Make the fault happen earlier in the upload.
    LaterFault,       ///< Make it happen later.
    ToggleHostChecks, ///< Let the computer check the image, or only the deck.
    StartUpdate,      ///< Update to the chosen package.
};

/** @brief How a widget looks. */
enum class SidebarTone : uint8_t
{
    Plain,
    Heading,
    Dim,
    Good,
    Bad,
    Warn,
};

/** @brief What a widget is. */
enum class SidebarWidgetKind : uint8_t
{
    Text,
    Button,
    ProgressBar,
};

/** @brief One thing to draw in the sidebar. */
struct SidebarWidget
{
    SidebarWidgetKind kind = SidebarWidgetKind::Text;
    PanelRect         rect;
    std::string       text;
    SidebarAction     action   = SidebarAction::None;
    SidebarTone       tone     = SidebarTone::Plain;
    bool              bEnabled = true;
    /** @brief A button that shows a state that is on (the computer asleep). */
    bool bLatched = false;
    /** @brief For a progress bar: 0–100, or -1 for none. */
    int percent = -1;
};

/**
 * @brief The action named @p name (`touch`, `reset`, `update`, ...), for
 *        scripting the panel (`--press`); None if there is no such name.
 */
[[nodiscard]] SidebarAction sidebarActionFromName(std::string_view name);

/** @brief Width of a character of sidebar text (the 5x7 font at scale 1). */
inline constexpr int kSidebarCharW = 6;

/**
 * @brief The sidebar's widgets and the choices made in it (the package,
 *        the fault and when it happens).
 */
class HostSidebar
{
  public:
    /**
     * @param area         Where the sidebar goes (PanelLayout::hostSidebar).
     * @param packageNames The packages offered, in order.
     */
    HostSidebar(PanelRect area, std::vector<std::string> packageNames);

    /** @brief The widgets for the host's and the bench's current state. */
    [[nodiscard]] std::vector<SidebarWidget>
    widgets(const UsbHostState &usb, const BenchState &bench) const;

    /** @brief The action of the enabled button at (@p x, @p y), if any. */
    [[nodiscard]] static SidebarAction
    actionAt(const std::vector<SidebarWidget> &widgets, int x, int y);

    /**
     * @brief Applies a choice (package, fault, its timing).
     * @return False if @p action isn't a choice (the caller carries it out).
     */
    bool choose(SidebarAction action);

    /** @brief The chosen package's index (-1 if there are none). */
    [[nodiscard]] int packageIndex() const;

    /** @brief The chosen fault and when it happens. */
    [[nodiscard]] FaultPlan faultPlan() const;

  private:
    PanelRect                m_area;
    std::vector<std::string> m_packages;
    int                      m_package = 0;
    FaultPlan                m_plan;
};

/** @} */

} // namespace vmxdeck::client_front_panel_sim
