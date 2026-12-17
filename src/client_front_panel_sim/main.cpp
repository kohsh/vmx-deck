/**
 * @file client_front_panel_sim/main.cpp
 * @brief Entry point for VMX Deck's interactive SDL2 virtual front panel.
 * @ingroup vmxdeck_client_front_panel_sim
 */

/* ==== Application Includes ================================================ */
#include "DeckPanelApp.h"

/* ==== Standard Library Includes =========================================== */
#include <cstdio>
#include <exception>

int
main
(
    int    argc,
    char **argv // NOLINT(misc-const-correctness)
)
{
    try
    {
        return vmxdeck::client_front_panel_sim::detail::runDeckPanelApp(
            argc, argv
        );
    }
    catch (const std::exception &ex)
    {
        std::fprintf(stderr, "Fatal error: %s\n", ex.what());
        return 1;
    }
    catch (...)
    {
        std::fprintf(stderr, "Fatal unknown error\n");
        return 1;
    }
}
