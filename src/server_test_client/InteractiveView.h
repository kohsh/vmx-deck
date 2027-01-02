/**
 * @file InteractiveView.h
 * @ingroup vmxdeck_server_test_client
 * @brief FTXUI panels rendered by the interactive `server_test_client`.
 */
#pragma once

/* ==== Application Includes ================================================ */
#include "InteractiveState.h"
#include "MixerRows.h"

/* ==== Library Includes ==================================================== */
#include <ftxui/dom/elements.hpp>
#include <vmxdeck/server_test_client/ClientModel.h>

/* ==== Standard Library Includes =========================================== */
#include <cstddef>
#include <string>
#include <vector>

namespace ftxui
{
class Screen;
} // namespace ftxui

namespace vmxdeck::server_test_client
{

/** @brief Connection state, endpoint and wire statistics bar. */
ftxui::Element
renderHeader(const ClientSnapshot &snap, bool bManuallyDisconnected);

/** @brief Device/session mixer with volumes, mute state and peak meters. */
ftxui::Element renderMixerPanel(
    const ClientSnapshot        &snap,
    const std::vector<MixerRow> &rows,
    size_t                       selectedIndex
);

/** @brief Scrollable, colour-coded protocol event log. */
ftxui::Element
renderProtocolLogPanel(const ClientSnapshot &snap, bool bLogFrozen);

/** @brief Key help and the latest status message. */
ftxui::Element
renderFooter(const std::string &statusMessage, bool bHasTcpTransport);

/** @brief Composes the complete interactive frame (header, mixer, log, footer). */
ftxui::Element renderInteractiveFrame(
    const ClientSnapshot        &snap,
    const std::vector<MixerRow> &rows,
    size_t                       selectedIndex,
    const InteractiveState      &ui,
    bool                         bHasTcpTransport
);

/**
 * @brief Converts an FTXUI `ftxui::Screen` to plain UTF-8 text by stripping
 *        ANSI escape sequences and carriage returns from `Screen::ToString()`.
 */
std::string screenToPlainText(const ftxui::Screen &screen);

/**
 * @brief Renders one interactive frame into an offscreen `ftxui::Screen` of
 *        fixed size (@p width x @p height) and returns its plain UTF-8 text.
 */
std::string renderInteractiveScreenText(
    const ClientSnapshot &snap,
    InteractiveState     &ui,
    bool                  bHasTcpTransport,
    int                   width,
    int                   height
);

} // namespace vmxdeck::server_test_client
