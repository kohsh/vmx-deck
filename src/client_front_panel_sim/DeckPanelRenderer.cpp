/**
 * @file DeckPanelRenderer.cpp
 * @brief SDL2 rendering of the VMX Deck enclosure, knobs and Embr bench sidebar.
 */

/* ==== Application Includes ================================================ */
#include "DeckPanelRenderer.h"

#include "SdlDraw.h"

/* ==== Library Includes ==================================================== */
#include <embr/sim/panel/PanelCli.h>
#include <embr/sim/panel/PanelProtocol.h>
#include <vmxdeck/client_front_panel_sim/DeckPanelSpec.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>

namespace vmxdeck::client_front_panel_sim::detail
{

namespace
{

SDL_Color
toneColor
(
    embr::boot::SidebarTone tone,
    bool                    bEnabled
)
{
    if (!bEnabled)
    {
        return SDL_Color{.r = 71, .g = 85, .b = 105, .a = 255};
    }
    switch (tone)
    {
        case embr::boot::SidebarTone::Heading:
            return SDL_Color{.r = 56, .g = 189, .b = 248, .a = 255};
        case embr::boot::SidebarTone::Dim:
            return SDL_Color{.r = 139, .g = 148, .b = 158, .a = 255};
        case embr::boot::SidebarTone::Good:
            return SDL_Color{.r = 52, .g = 211, .b = 153, .a = 255};
        case embr::boot::SidebarTone::Bad:
            return SDL_Color{.r = 239, .g = 68, .b = 68, .a = 255};
        case embr::boot::SidebarTone::Warn:
            return SDL_Color{.r = 245, .g = 158, .b = 11, .a = 255};
        case embr::boot::SidebarTone::Normal: break;
    }
    return SDL_Color{.r = 240, .g = 246, .b = 252, .a = 255};
}

void
drawKnob
(
    SDL_Renderer                *pRenderer,
    const embr::sim::KnobWidget &knob,
    SDL_Color                    accent
)
{
    const SDL_Color ringCol =
        knob.bPressed ? SDL_Color{.r = 250, .g = 204, .b = 21, .a = 255}
                      : accent;
    drawFilledCircle(
        pRenderer, knob.cx, knob.cy, knob.radius + 4,
        SDL_Color{.r = 30, .g = 41, .b = 59, .a = 255}
    );
    drawCircleOutline(pRenderer, knob.cx, knob.cy, knob.radius + 4, ringCol);
    drawCircleOutline(pRenderer, knob.cx, knob.cy, knob.radius + 3, ringCol);

    const SDL_Color capCol =
        knob.bPressed ? SDL_Color{.r = 51, .g = 65, .b = 85, .a = 255}
                      : SDL_Color{.r = 22, .g = 27, .b = 34, .a = 255};
    drawFilledCircle(pRenderer, knob.cx, knob.cy, knob.radius - 4, capCol);
    drawCircleOutline(
        pRenderer, knob.cx, knob.cy, knob.radius - 4,
        SDL_Color{.r = 71, .g = 85, .b = 105, .a = 255}
    );

    const auto angle    = static_cast<double>(knob.angleRad);
    const auto outerRad = static_cast<double>(knob.radius - 9);
    const int  ix0 =
        knob.cx + static_cast<int>(std::round(std::cos(angle) * 10.0));
    const int iy0 =
        knob.cy + static_cast<int>(std::round(std::sin(angle) * 10.0));
    const int ix1 =
        knob.cx + static_cast<int>(std::round(std::cos(angle) * outerRad));
    const int iy1 =
        knob.cy + static_cast<int>(std::round(std::sin(angle) * outerRad));
    SDL_SetRenderDrawColor(pRenderer, ringCol.r, ringCol.g, ringCol.b, 255);
    for (int offset = -1; offset <= 1; ++offset)
    {
        SDL_RenderDrawLine(pRenderer, ix0 + offset, iy0, ix1 + offset, iy1);
        SDL_RenderDrawLine(pRenderer, ix0, iy0 + offset, ix1, iy1 + offset);
    }

    const int titleW = static_cast<int>(knob.title.size()) * 12;
    drawText(
        pRenderer, knob.cx - (titleW / 2), knob.cy + knob.radius + 14,
        knob.title.c_str(), 2, SDL_Color{.r = 240, .g = 246, .b = 252, .a = 255}
    );
    const int subW = static_cast<int>(knob.subtitle.size()) * 6;
    drawText(
        pRenderer, knob.cx - (subW / 2), knob.cy + knob.radius + 34,
        knob.subtitle.c_str(), 1,
        SDL_Color{.r = 139, .g = 148, .b = 158, .a = 255}
    );
}

void
drawSidebarWidget
(
    SDL_Renderer                    *pRenderer,
    const embr::boot::SidebarWidget &w
)
{
    const SDL_Rect rect{
        .x = w.rect.x,
        .y = w.rect.y,
        .w = w.rect.w,
        .h = w.rect.h,
    };
    const int       textW  = static_cast<int>(w.text.size()) * 6;
    const int       textY  = w.rect.y + ((w.rect.h - 7) / 2);
    const SDL_Color border = {.r = 48, .g = 54, .b = 61, .a = 255};
    switch (w.kind)
    {
        case embr::boot::SidebarWidgetKind::Label:
            drawText(
                pRenderer, w.rect.x, textY, w.text.c_str(), 1,
                toneColor(w.tone, true)
            );
            break;
        case embr::boot::SidebarWidgetKind::ActionButton:
        {
            fillRect(
                pRenderer, rect,
                w.bLatched ? SDL_Color{.r = 69, .g = 26, .b = 3, .a = 255}
                           : SDL_Color{.r = 22, .g = 27, .b = 34, .a = 255}
            );
            SDL_Color outline = border;
            if (w.bEnabled)
            {
                outline = toneColor(
                    w.bLatched ? embr::boot::SidebarTone::Warn
                               : embr::boot::SidebarTone::Heading,
                    true
                );
            }
            outlineRect(pRenderer, rect, outline);
            drawText(
                pRenderer, w.rect.x + ((w.rect.w - textW) / 2), textY,
                w.text.c_str(), 1,
                toneColor(embr::boot::SidebarTone::Normal, w.bEnabled)
            );
            break;
        }
        case embr::boot::SidebarWidgetKind::ProgressBar:
        {
            outlineRect(pRenderer, rect, border);
            if (w.percent >= 0)
            {
                const SDL_Rect fill{
                    .x = rect.x + 2,
                    .y = rect.y + 2,
                    .w = ((rect.w - 4) * std::min(w.percent, 100)) / 100,
                    .h = rect.h - 4,
                };
                // SDL 2 draws a rectangle of no width as one column.
                if (fill.w > 0)
                {
                    fillRect(
                        pRenderer, fill,
                        SDL_Color{.r = 22, .g = 101, .b = 52, .a = 255}
                    );
                }
            }
            std::string label = w.text;
            if (w.percent >= 0)
            {
                label += "  " + std::to_string(w.percent) + "%";
            }
            const int labelW = static_cast<int>(label.size()) * 6;
            drawText(
                pRenderer, w.rect.x + ((w.rect.w - labelW) / 2), textY,
                label.c_str(), 1,
                toneColor(embr::boot::SidebarTone::Normal, true)
            );
            break;
        }
    }
}

} // namespace

DeckPanelRenderer::DeckPanelRenderer
(
    embr::sim::PanelLayout layout
)
: m_layout(std::move(layout))
{
}

void
DeckPanelRenderer::render
(
    SDL_Renderer                              *pRenderer,
    SDL_Texture                               *pLcdTex,
    const embr::sim::PanelSnapshot            &snap,
    const embr::sim::KnobController           &knobs,
    std::span<const embr::boot::SidebarWidget> sidebarWidgets,
    std::string_view                           caption
) const
{
    SDL_SetRenderDrawColor(pRenderer, 13, 17, 23, 255);
    SDL_RenderClear(pRenderer);

    const int deckRight = m_layout.deckW;
    drawText(
        pRenderer, 30, 12, "STM32F411CE + GMT020-02 (RENODE ELF)", 1,
        SDL_Color{.r = 139, .g = 148, .b = 158, .a = 255}
    );

    drawFilledCircle(
        pRenderer, deckRight - 245, 16, 5,
        snap.bLedOn ? SDL_Color{.r = 56, .g = 189, .b = 248, .a = 255}
                    : SDL_Color{.r = 30, .g = 41, .b = 59, .a = 255}
    );
    drawText(
        pRenderer, deckRight - 234, 12, "PC13", 1,
        SDL_Color{.r = 139, .g = 148, .b = 158, .a = 255}
    );

    char blBuf[16];
    std::snprintf(
        blBuf, sizeof(blBuf), "BL:%3u%%",
        static_cast<unsigned>(snap.backlightPct)
    );
    drawText(
        pRenderer, deckRight - 188, 12, blBuf, 1,
        SDL_Color{.r = 245, .g = 158, .b = 11, .a = 255}
    );

    drawText(
        pRenderer, deckRight - 116, 12,
        snap.bConnected ? "EMU:LIVE" : "EMU:WAIT", 1,
        snap.bConnected ? SDL_Color{.r = 52, .g = 211, .b = 153, .a = 255}
                        : SDL_Color{.r = 239, .g = 68, .b = 68, .a = 255}
    );

    const SDL_Rect bezel{
        .x = m_layout.lcd.x - 4,
        .y = m_layout.lcd.y - 4,
        .w = m_layout.lcd.w + 8,
        .h = m_layout.lcd.h + 8,
    };
    outlineRect(
        pRenderer, bezel, SDL_Color{.r = 48, .g = 54, .b = 61, .a = 255}
    );

    const SDL_Rect lcdDst{
        .x = m_layout.lcd.x,
        .y = m_layout.lcd.y,
        .w = m_layout.lcd.w,
        .h = m_layout.lcd.h,
    };
    SDL_RenderCopy(pRenderer, pLcdTex, nullptr, &lcdDst);

    const uint8_t alpha = embr::sim::backlightOverlayAlpha(snap.backlightPct);
    if (alpha > 0U)
    {
        fillRect(
            pRenderer, lcdDst, SDL_Color{.r = 0, .g = 0, .b = 0, .a = alpha}
        );
    }

    for (const embr::sim::KnobWidget &knob : knobs.knobs())
    {
        const SDL_Color accent =
            (knob.id == kNavKnobId)
                ? SDL_Color{.r = 52, .g = 211, .b = 153, .a = 255}
                : SDL_Color{.r = 167, .g = 139, .b = 250, .a = 255};
        drawKnob(pRenderer, knob, accent);
    }

    if (m_layout.sidebar.w > 0)
    {
        drawSidebar(pRenderer, sidebarWidgets, caption);
    }

    drawText(
        pRenderer, (deckRight / 2) - 175, m_layout.windowH - 18,
        "WHEEL/DRAG: ROTATE   CLICK: PUSH   F12: SCREENSHOT", 1,
        SDL_Color{.r = 100, .g = 116, .b = 139, .a = 255}
    );
}

void
DeckPanelRenderer::drawSidebar
(
    SDL_Renderer                              *pRenderer,
    std::span<const embr::boot::SidebarWidget> widgets,
    std::string_view                           caption
) const
{
    const auto    &area = m_layout.sidebar;
    const SDL_Rect panel{
        .x = area.x - 10,
        .y = 0,
        .w = area.w + 20,
        .h = m_layout.windowH,
    };
    fillRect(pRenderer, panel, SDL_Color{.r = 17, .g = 22, .b = 29, .a = 255});
    SDL_SetRenderDrawColor(pRenderer, 48, 54, 61, 255);
    SDL_RenderDrawLine(pRenderer, panel.x, 0, panel.x, panel.h);
    drawText(
        pRenderer, area.x, 12, "HOST CONTROLS", 1,
        SDL_Color{.r = 139, .g = 148, .b = 158, .a = 255}
    );
    for (const embr::boot::SidebarWidget &w : widgets)
    {
        drawSidebarWidget(pRenderer, w);
    }
    if (!caption.empty())
    {
        constexpr size_t kCharsPerLine = 48U;
        constexpr int    kLineH        = 12;
        constexpr size_t kMaxLines     = 4U;
        const auto       lines =
            embr::sim::wrapPanelText(caption, kCharsPerLine, kMaxLines);
        const int top =
            m_layout.windowH - 24 - (kLineH * static_cast<int>(kMaxLines));
        drawText(
            pRenderer, area.x, top, "TOUR", 1,
            SDL_Color{.r = 250, .g = 204, .b = 21, .a = 255}
        );
        int y = top + 16;
        for (const std::string &line : lines)
        {
            drawText(
                pRenderer, area.x, y, line.c_str(), 1,
                SDL_Color{.r = 255, .g = 255, .b = 255, .a = 255}
            );
            y += kLineH;
        }
    }
}

} // namespace vmxdeck::client_front_panel_sim::detail
