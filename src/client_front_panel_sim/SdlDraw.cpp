/**
 * @file SdlDraw.cpp
 * @brief Private SDL2 drawing primitives and BMP capture helpers.
 */

/* ==== Application Includes ================================================ */
#include "SdlDraw.h"

/* ==== Standard Library Includes =========================================== */
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <string>

namespace vmxdeck::client_front_panel_sim::detail
{

namespace
{

const uint8_t *
font5x7Glyph
(
    char ch
)
{
    static constexpr uint8_t kFont5x7[95][5] = {
        {0x00U, 0x00U, 0x00U, 0x00U, 0x00U}, // ' '
        {0x00U, 0x00U, 0x5FU, 0x00U, 0x00U}, // '!'
        {0x00U, 0x07U, 0x00U, 0x07U, 0x00U}, // '"'
        {0x14U, 0x7FU, 0x14U, 0x7FU, 0x14U}, // '#'
        {0x24U, 0x2AU, 0x7FU, 0x2AU, 0x12U}, // '$'
        {0x23U, 0x13U, 0x08U, 0x64U, 0x62U}, // '%'
        {0x36U, 0x49U, 0x55U, 0x22U, 0x50U}, // '&'
        {0x00U, 0x05U, 0x03U, 0x00U, 0x00U}, // '\''
        {0x00U, 0x1CU, 0x22U, 0x41U, 0x00U}, // '('
        {0x00U, 0x41U, 0x22U, 0x1CU, 0x00U}, // ')'
        {0x14U, 0x08U, 0x3EU, 0x08U, 0x14U}, // '*'
        {0x08U, 0x08U, 0x3EU, 0x08U, 0x08U}, // '+'
        {0x00U, 0x50U, 0x30U, 0x00U, 0x00U}, // ','
        {0x08U, 0x08U, 0x08U, 0x08U, 0x08U}, // '-'
        {0x00U, 0x60U, 0x60U, 0x00U, 0x00U}, // '.'
        {0x20U, 0x10U, 0x08U, 0x04U, 0x02U}, // '/'
        {0x3EU, 0x51U, 0x49U, 0x45U, 0x3EU}, // '0'
        {0x00U, 0x42U, 0x7FU, 0x40U, 0x00U}, // '1'
        {0x42U, 0x61U, 0x51U, 0x49U, 0x46U}, // '2'
        {0x21U, 0x41U, 0x45U, 0x4BU, 0x31U}, // '3'
        {0x18U, 0x14U, 0x12U, 0x7FU, 0x10U}, // '4'
        {0x27U, 0x45U, 0x45U, 0x45U, 0x39U}, // '5'
        {0x3CU, 0x4AU, 0x49U, 0x49U, 0x30U}, // '6'
        {0x01U, 0x71U, 0x09U, 0x05U, 0x03U}, // '7'
        {0x36U, 0x49U, 0x49U, 0x49U, 0x36U}, // '8'
        {0x06U, 0x49U, 0x49U, 0x29U, 0x1EU}, // '9'
        {0x00U, 0x36U, 0x36U, 0x00U, 0x00U}, // ':'
        {0x00U, 0x56U, 0x36U, 0x00U, 0x00U}, // ';'
        {0x08U, 0x14U, 0x22U, 0x41U, 0x00U}, // '<'
        {0x14U, 0x14U, 0x14U, 0x14U, 0x14U}, // '='
        {0x00U, 0x41U, 0x22U, 0x14U, 0x08U}, // '>'
        {0x02U, 0x01U, 0x51U, 0x09U, 0x06U}, // '?'
        {0x32U, 0x49U, 0x79U, 0x41U, 0x3EU}, // '@'
        {0x7EU, 0x11U, 0x11U, 0x11U, 0x7EU}, // 'A'
        {0x7FU, 0x49U, 0x49U, 0x49U, 0x36U}, // 'B'
        {0x3EU, 0x41U, 0x41U, 0x41U, 0x22U}, // 'C'
        {0x7FU, 0x41U, 0x41U, 0x22U, 0x1CU}, // 'D'
        {0x7FU, 0x49U, 0x49U, 0x49U, 0x41U}, // 'E'
        {0x7FU, 0x09U, 0x09U, 0x09U, 0x01U}, // 'F'
        {0x3EU, 0x41U, 0x49U, 0x49U, 0x7AU}, // 'G'
        {0x7FU, 0x08U, 0x08U, 0x08U, 0x7FU}, // 'H'
        {0x00U, 0x41U, 0x7FU, 0x41U, 0x00U}, // 'I'
        {0x20U, 0x40U, 0x41U, 0x3FU, 0x01U}, // 'J'
        {0x7FU, 0x08U, 0x14U, 0x22U, 0x41U}, // 'K'
        {0x7FU, 0x40U, 0x40U, 0x40U, 0x40U}, // 'L'
        {0x7FU, 0x02U, 0x0CU, 0x02U, 0x7FU}, // 'M'
        {0x7FU, 0x04U, 0x08U, 0x10U, 0x7FU}, // 'N'
        {0x3EU, 0x41U, 0x41U, 0x41U, 0x3EU}, // 'O'
        {0x7FU, 0x09U, 0x09U, 0x09U, 0x06U}, // 'P'
        {0x3EU, 0x41U, 0x51U, 0x21U, 0x5EU}, // 'Q'
        {0x7FU, 0x09U, 0x19U, 0x29U, 0x46U}, // 'R'
        {0x46U, 0x49U, 0x49U, 0x49U, 0x31U}, // 'S'
        {0x01U, 0x01U, 0x7FU, 0x01U, 0x01U}, // 'T'
        {0x3FU, 0x40U, 0x40U, 0x40U, 0x3FU}, // 'U'
        {0x1FU, 0x20U, 0x40U, 0x20U, 0x1FU}, // 'V'
        {0x3FU, 0x40U, 0x38U, 0x40U, 0x3FU}, // 'W'
        {0x63U, 0x14U, 0x08U, 0x14U, 0x63U}, // 'X'
        {0x07U, 0x08U, 0x70U, 0x08U, 0x07U}, // 'Y'
        {0x61U, 0x51U, 0x49U, 0x45U, 0x43U}, // 'Z'
        {0x00U, 0x7FU, 0x41U, 0x41U, 0x00U}, // '['
        {0x02U, 0x04U, 0x08U, 0x10U, 0x20U}, // '\\'
        {0x00U, 0x41U, 0x41U, 0x7FU, 0x00U}, // ']'
        {0x04U, 0x02U, 0x01U, 0x02U, 0x04U}, // '^'
        {0x40U, 0x40U, 0x40U, 0x40U, 0x40U}, // '_'
        {0x00U, 0x01U, 0x02U, 0x04U, 0x00U}, // '`'
        {0x20U, 0x54U, 0x54U, 0x54U, 0x78U}, // 'a'
        {0x7FU, 0x48U, 0x44U, 0x44U, 0x38U}, // 'b'
        {0x38U, 0x44U, 0x44U, 0x44U, 0x20U}, // 'c'
        {0x38U, 0x44U, 0x44U, 0x48U, 0x7FU}, // 'd'
        {0x38U, 0x54U, 0x54U, 0x54U, 0x18U}, // 'e'
        {0x08U, 0x7EU, 0x09U, 0x01U, 0x02U}, // 'f'
        {0x0CU, 0x52U, 0x52U, 0x52U, 0x3EU}, // 'g'
        {0x7FU, 0x08U, 0x04U, 0x04U, 0x78U}, // 'h'
        {0x00U, 0x44U, 0x7DU, 0x40U, 0x00U}, // 'i'
        {0x20U, 0x40U, 0x44U, 0x3DU, 0x00U}, // 'j'
        {0x7FU, 0x10U, 0x28U, 0x44U, 0x00U}, // 'k'
        {0x00U, 0x41U, 0x7FU, 0x40U, 0x00U}, // 'l'
        {0x7CU, 0x04U, 0x18U, 0x04U, 0x78U}, // 'm'
        {0x7CU, 0x08U, 0x04U, 0x04U, 0x78U}, // 'n'
        {0x38U, 0x44U, 0x44U, 0x44U, 0x38U}, // 'o'
        {0x7CU, 0x14U, 0x14U, 0x14U, 0x08U}, // 'p'
        {0x08U, 0x14U, 0x14U, 0x18U, 0x7CU}, // 'q'
        {0x7CU, 0x08U, 0x04U, 0x04U, 0x08U}, // 'r'
        {0x48U, 0x54U, 0x54U, 0x54U, 0x20U}, // 's'
        {0x04U, 0x3FU, 0x44U, 0x40U, 0x20U}, // 't'
        {0x3CU, 0x40U, 0x40U, 0x20U, 0x7CU}, // 'u'
        {0x1CU, 0x20U, 0x40U, 0x20U, 0x1CU}, // 'v'
        {0x3CU, 0x40U, 0x30U, 0x40U, 0x3CU}, // 'w'
        {0x44U, 0x28U, 0x10U, 0x28U, 0x44U}, // 'x'
        {0x0CU, 0x50U, 0x50U, 0x50U, 0x3CU}, // 'y'
        {0x44U, 0x64U, 0x54U, 0x4CU, 0x44U}, // 'z'
        {0x00U, 0x08U, 0x36U, 0x41U, 0x00U}, // '{'
        {0x00U, 0x00U, 0x7FU, 0x00U, 0x00U}, // '|'
        {0x00U, 0x41U, 0x36U, 0x08U, 0x00U}, // '}'
        {0x10U, 0x08U, 0x08U, 0x10U, 0x08U}, // '~'
    };
    const auto code = static_cast<uint8_t>(ch);
    if (code < 0x20U || code > 0x7EU)
    {
        return kFont5x7['?' - 0x20U];
    }
    return kFont5x7[code - 0x20U];
}

} // namespace

void
drawText
(
    SDL_Renderer *pRenderer,
    int           x,
    int           y,
    const char   *pText,
    int           scale,
    SDL_Color     col
)
{
    SDL_SetRenderDrawColor(pRenderer, col.r, col.g, col.b, col.a);
    int cx = x;
    for (const char *pCh = pText; *pCh != '\0'; ++pCh)
    {
        const uint8_t *pCols = font5x7Glyph(*pCh);
        for (int colIdx = 0; colIdx < 5; ++colIdx)
        {
            const uint8_t bits = pCols[colIdx];
            for (int rowIdx = 0; rowIdx < 7; ++rowIdx)
            {
                if ((bits & (1U << static_cast<unsigned>(rowIdx))) != 0U)
                {
                    const SDL_Rect px{
                        .x = cx + (colIdx * scale),
                        .y = y + (rowIdx * scale),
                        .w = scale,
                        .h = scale,
                    };
                    SDL_RenderFillRect(pRenderer, &px);
                }
            }
        }
        cx += 6 * scale;
    }
}

void
fillRect
(
    SDL_Renderer   *pRenderer,
    const SDL_Rect &rect,
    SDL_Color       col
)
{
    SDL_SetRenderDrawColor(pRenderer, col.r, col.g, col.b, col.a);
    SDL_RenderFillRect(pRenderer, &rect);
}

void
outlineRect
(
    SDL_Renderer   *pRenderer,
    const SDL_Rect &rect,
    SDL_Color       col
)
{
    SDL_SetRenderDrawColor(pRenderer, col.r, col.g, col.b, col.a);
    SDL_RenderDrawRect(pRenderer, &rect);
}

void
drawFilledCircle
(
    SDL_Renderer *pRenderer,
    int           cx,
    int           cy,
    int           r,
    SDL_Color     col
)
{
    SDL_SetRenderDrawColor(pRenderer, col.r, col.g, col.b, col.a);
    for (int dy = -r; dy <= r; ++dy)
    {
        const int dx = static_cast<int>(
            std::sqrt(static_cast<double>((r * r) - (dy * dy)))
        );
        SDL_RenderDrawLine(pRenderer, cx - dx, cy + dy, cx + dx, cy + dy);
    }
}

void
drawCircleOutline
(
    SDL_Renderer *pRenderer,
    int           cx,
    int           cy,
    int           r,
    SDL_Color     col
)
{
    SDL_SetRenderDrawColor(pRenderer, col.r, col.g, col.b, col.a);
    for (int deg = 0; deg < 360; ++deg)
    {
        const double rad = static_cast<double>(deg) * std::numbers::pi / 180.0;
        const int    px  = cx + static_cast<int>(std::round(std::cos(rad) * r));
        const int    py  = cy + static_cast<int>(std::round(std::sin(rad) * r));
        SDL_RenderDrawPoint(pRenderer, px, py);
    }
}

void
saveFramebufferBmp
(
    std::span<const uint16_t> fb,
    int                       width,
    int                       height,
    const char               *pPath
)
{
    SDL_Surface *pSurface = SDL_CreateRGBSurfaceWithFormatFrom(
        const_cast<uint16_t *>(fb.data()), width, height, 16, width * 2,
        SDL_PIXELFORMAT_RGB565
    );
    if (pSurface != nullptr)
    {
        if (SDL_SaveBMP(pSurface, pPath) == 0)
        {
            std::printf("Saved %dx%d screenshot to %s\n", width, height, pPath);
        }
        SDL_FreeSurface(pSurface);
    }
}

void
saveWindowBmp
(
    SDL_Renderer    *pRenderer,
    std::string_view path
)
{
    int w = 0;
    int h = 0;
    if (SDL_GetRendererOutputSize(pRenderer, &w, &h) != 0)
    {
        std::fprintf(stderr, "Window snapshot failed: %s\n", SDL_GetError());
        return;
    }
    SDL_Surface *pSurface =
        SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (pSurface == nullptr)
    {
        return;
    }
    const std::string pathStr(path);
    if (SDL_RenderReadPixels(
            pRenderer, nullptr, SDL_PIXELFORMAT_ARGB8888, pSurface->pixels,
            pSurface->pitch
        ) == 0 &&
        SDL_SaveBMP(pSurface, pathStr.c_str()) == 0)
    {
        std::printf(
            "Saved %dx%d window snapshot to %s\n", w, h, pathStr.c_str()
        );
    }
    else
    {
        std::fprintf(stderr, "Window snapshot failed: %s\n", SDL_GetError());
    }
    SDL_FreeSurface(pSurface);
}

} // namespace vmxdeck::client_front_panel_sim::detail
