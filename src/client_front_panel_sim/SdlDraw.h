/**
 * @file SdlDraw.h
 * @brief Private SDL2 drawing primitives and BMP capture helpers for
 *        `client_front_panel_sim`.
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <SDL.h>

/* ==== Standard Library Includes =========================================== */
#include <cstdint>
#include <span>
#include <string_view>

namespace vmxdeck::client_front_panel_sim::detail
{

/** @brief Draws ASCII text using the built-in 5x7 bitmap font. */
void drawText(
    SDL_Renderer *pRenderer,
    int           x,
    int           y,
    const char   *pText,
    int           scale,
    SDL_Color     col
);

/** @brief Draws a filled rectangle. */
void fillRect(SDL_Renderer *pRenderer, const SDL_Rect &rect, SDL_Color col);

/** @brief Draws a 1 px rectangle outline. */
void outlineRect(SDL_Renderer *pRenderer, const SDL_Rect &rect, SDL_Color col);

/** @brief Draws a filled circle centred at (@p cx, @p cy). */
void
drawFilledCircle(SDL_Renderer *pRenderer, int cx, int cy, int r, SDL_Color col);

/** @brief Draws a 1 px circle outline centred at (@p cx, @p cy). */
void drawCircleOutline(
    SDL_Renderer *pRenderer,
    int           cx,
    int           cy,
    int           r,
    SDL_Color     col
);

/** @brief Saves an RGB565 framebuffer as a BMP file. */
void saveFramebufferBmp(
    std::span<const uint16_t> fb,
    int                       width,
    int                       height,
    const char               *pPath
);

/** @brief Reads the current renderer surface and saves it as a BMP file. */
void saveWindowBmp(SDL_Renderer *pRenderer, std::string_view path);

} // namespace vmxdeck::client_front_panel_sim::detail
