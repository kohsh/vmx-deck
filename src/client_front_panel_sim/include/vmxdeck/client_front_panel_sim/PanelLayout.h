/**
 * @file PanelLayout.h
 * @brief SDL2-free window geometry of the virtual front panel, computed from
 *        the LCD size.
 * @ingroup vmxdeck_client_front_panel_sim
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmxdeck/board/spec.h>

/* ==== Standard Library Includes =========================================== */
#include <cstdint>

namespace vmxdeck::client_front_panel_sim
{

/**
 * @defgroup vmxdeck_client_front_panel_sim Client Front-Panel Simulator (C++20)
 * @brief The deck's front panel on a desktop, for Renode emulation.
 *
 * A unit-tested core library (`vmxdeck::client_front_panel_sim`: the
 * window's layout, the knobs' drag and long-press mechanics, the computer's
 * sidebar) and a thin SDL2 application (`client_front_panel_sim`), on
 * Embr's @ref embr_sim_panel (the bridge to `EmbrPanelBridge.cs`) and
 * @ref embr_boot_bench (firmware updates with faults).
 * @{
 */

/// LCD width in pixels, from the active board's @ref VMXDECK_BOARD_DISPLAY_WIDTH.
inline constexpr uint16_t kLcdWidth = VMXDECK_BOARD_DISPLAY_WIDTH;

/// LCD height in pixels, from the active board's
/// @ref VMXDECK_BOARD_DISPLAY_HEIGHT.
inline constexpr uint16_t kLcdHeight = VMXDECK_BOARD_DISPLAY_HEIGHT;

/// Axis-aligned rectangle in window pixels.
struct PanelRect
{
    int x = 0; ///< Left edge.
    int y = 0; ///< Top edge.
    int w = 0; ///< Width.
    int h = 0; ///< Height.
};

/**
 * @brief Where the enclosure window places the LCD, knobs and status text.
 *
 * Computed by @ref computePanelLayout() from the board's panel size, so the
 * window grows with the LCD. For the 320x240 reference panel it is the
 * original 700x692 enclosure.
 */
struct PanelLayout
{
    int       scale   = 1; ///< Integer LCD upscaling factor (1 or 2).
    int       windowW = 0; ///< Window width.
    int       windowH = 0; ///< Window height.
    PanelRect lcd;         ///< Scaled LCD viewport.
    int       knobY  = 0;  ///< Centre Y of both knobs.
    int       knob1X = 0;  ///< Centre X of K1 (NAV).
    int       knob2X = 0;  ///< Centre X of K2 (VOL).
    /** @brief The host controls (HostSidebar), right of the deck; empty
     *         without them. */
    PanelRect hostSidebar;
};

/**
 * @brief Compute the enclosure layout for an LCD of @p lcdWidth x
 *        @p lcdHeight pixels.
 *
 * Panels up to 400x300 are shown at 2x, larger ones at 1x. The deck is at
 * least 700 px wide with a 30 px margin either side of the LCD; the knob row
 * sits 70 px below it and the window ends 176 px below it. With
 * @p bHostSidebar the window is 320 px wider, the host controls in that
 * strip; the deck keeps its place.
 *
 * @param lcdWidth     Panel width in pixels.
 * @param lcdHeight    Panel height in pixels.
 * @param bHostSidebar Make room for the host controls.
 * @return Window, LCD, knob and sidebar geometry.
 */
[[nodiscard]] PanelLayout computePanelLayout(
    uint16_t lcdWidth,
    uint16_t lcdHeight,
    bool     bHostSidebar = false
);

/** @} */

} // namespace vmxdeck::client_front_panel_sim
