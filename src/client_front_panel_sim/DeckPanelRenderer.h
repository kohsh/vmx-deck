/**
 * @file DeckPanelRenderer.h
 * @brief SDL2 rendering of the VMX Deck enclosure, knobs, Embr bench sidebar
 *        and tour caption.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <SDL.h>
#include <embr/boot/bench/BenchSidebar.h>
#include <embr/sim/panel/KnobController.h>
#include <embr/sim/panel/PanelLayout.h>
#include <embr/sim/panel/RenodeBridgeClient.h>

/* ==== Standard Library Includes =========================================== */
#include <span>
#include <string_view>

namespace vmxdeck::client_front_panel_sim::detail
{

/** @brief Renders one frame of the virtual VMX Deck front panel. */
class DeckPanelRenderer
{
  public:
    explicit DeckPanelRenderer(embr::sim::PanelLayout layout);

    void render(
        SDL_Renderer                              *pRenderer,
        SDL_Texture                               *pLcdTex,
        const embr::sim::PanelSnapshot            &snap,
        const embr::sim::KnobController           &knobs,
        std::span<const embr::boot::SidebarWidget> sidebarWidgets,
        std::string_view                           caption
    ) const;

  private:
    void drawSidebar(
        SDL_Renderer                              *pRenderer,
        std::span<const embr::boot::SidebarWidget> widgets,
        std::string_view                           caption
    ) const;

    embr::sim::PanelLayout m_layout;
};

} // namespace vmxdeck::client_front_panel_sim::detail
