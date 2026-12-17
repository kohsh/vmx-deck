/**
 * @file DeckPanelSpec.h
 * @brief VMX Deck front-panel configuration on top of Embr's 1:1 digital twin
 *        drop-ins (`embr::sim_panel` and `embr::boot_bench`).
 * @ingroup vmxdeck_client_front_panel_sim
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <embr/boot/bench/BenchHost.h>
#include <embr/boot/bench/BenchSidebar.h>
#include <embr/sim/panel/KnobController.h>
#include <embr/sim/panel/PanelCli.h>
#include <embr/sim/panel/PanelLayout.h>
#include <vmxdeck/board/spec.h>

/* ==== Standard Library Includes =========================================== */
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace vmxdeck::client_front_panel_sim
{

/**
 * @defgroup vmxdeck_client_front_panel_sim Client Front-Panel Simulator (C++20)
 * @brief The VMX Deck's virtual front panel for Renode emulation.
 *
 * Supplies only VMX Deck's board geometry, two-knob definitions, sidebar labels
 * and SDL2 presentation shell; the Renode bridge, layout, multi-knob input,
 * CLI scripting, USB host link and firmware bench sidebar come from Embr's
 * @ref embr_sim_panel and @ref embr_boot_bench digital twin drop-ins.
 * @{
 */

/// LCD width in pixels, from the active board's @ref VMXDECK_BOARD_DISPLAY_WIDTH.
inline constexpr uint16_t kLcdWidth = VMXDECK_BOARD_DISPLAY_WIDTH;

/// LCD height in pixels, from the active board's
/// @ref VMXDECK_BOARD_DISPLAY_HEIGHT.
inline constexpr uint16_t kLcdHeight = VMXDECK_BOARD_DISPLAY_HEIGHT;

/// Channel ID of K1 (NAV encoder & push switch, `TIM4` / `PB8`).
inline constexpr uint8_t kNavKnobId = 1U;

/// Channel ID of K2 (VOL encoder & push switch, `TIM3` / `PB3`, bootloader hold).
inline constexpr uint8_t kVolKnobId = 2U;

/// Duration (ms) for a scripted `vol-knob` press.
inline constexpr uint32_t kVolPressMs = 300U;

/// Duration (ms) `RESET+VOL` holds K2 across reset (emulated time runs slower).
inline constexpr uint32_t kHoldVolKnobMs = 8000U;

/// Scripted `--press` name for `RESET+VOL`.
inline constexpr std::string_view kResetHoldActionName = "reset-vol";

/// Scripted `--press` name for a brief K2 (VOL) button press.
inline constexpr std::string_view kVolPressActionName = "vol-knob";

/**
 * @brief Computes VMX Deck's panel layout for @ref kLcdWidth x @ref kLcdHeight
 *        with its two rotary knobs and optional USB bench sidebar.
 */
[[nodiscard]] embr::sim::PanelLayout makeDeckLayout(bool bHostSidebar = false);

/**
 * @brief Builds VMX Deck's K1 (NAV) and K2 (VOL) `embr::sim::KnobWidget`
 *        definitions at the positions given by @p layout.
 */
[[nodiscard]] std::vector<embr::sim::KnobWidget>
makeDeckKnobs(const embr::sim::PanelLayout &layout);

/** @brief VMX Deck-specific labels for Embr's `embr::boot::BenchSidebar`. */
[[nodiscard]] embr::boot::BenchSidebarLabels makeDeckSidebarLabels();

/**
 * @brief Builds an `embr::boot::BenchHostConfig` for VMX Deck's USB-C bench
 *        sidebar (K2 hold button, consent prompt and deck labels).
 */
[[nodiscard]] embr::boot::BenchHostConfig makeDeckBenchConfig(
    const embr::sim::PanelSimOptions &opts,
    const embr::sim::PanelLayout     &layout
);

/**
 * @brief Maps a VMX Deck `--press` sidebar action name (`touch`, `reset-vol`,
 *        `update`, …) to an `embr::boot::SidebarAction`.
 */
[[nodiscard]] embr::boot::SidebarAction
parseDeckSidebarAction(std::string_view name);

/**
 * @brief Validates every `TimedStep::Kind::Press` in @p steps against VMX Deck's
 *        supported actions (`vol-knob` or a known sidebar action).
 */
[[nodiscard]] bool validateDeckSteps(
    const std::vector<embr::sim::TimedStep> &steps,
    std::string                             &error
);

/** @} */

} // namespace vmxdeck::client_front_panel_sim
