/**
 * @file DeckPanelApp.h
 * @brief Interactive SDL2 application loop for VMX Deck's virtual front panel.
 */
#pragma once

namespace vmxdeck::client_front_panel_sim::detail
{

/**
 * @brief Runs the interactive SDL2 front-panel simulator.
 * @return Process exit code (`0` on normal exit, `1` on error).
 */
int runDeckPanelApp(int argc, const char *const *ppArgv);

} // namespace vmxdeck::client_front_panel_sim::detail
