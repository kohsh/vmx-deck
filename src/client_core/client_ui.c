/**
 * @file client_ui.c
 * @brief Lean C11 UI renderer for all 5 VMX Deck modes, laid out
 *        from a @ref vmxDeckUiDisplaySpec_t.
 *
 * Every coordinate is derived from @ref vmxDeckUiLayout_t, computed once per
 * render by `s_computeLayout()`. Elements keep fixed pixel sizes and are
 * anchored to the panel or body edges, so the 320x240 reference layout comes
 * out pixel-identical (pinned by `ClientUiGoldenTest`) while taller panels
 * gain Mixer List rows and wider ones Fader Bank columns.
 */

/* ==== Application Includes ================================================ */

#include <vmxdeck/client_core/client_ui.h>

/* ==== Standard Library Includes =========================================== */

#include <stdio.h>
#include <string.h>

/* ==== Defines ============================================================= */

/** Header band height (23 px fill + 1 px border). */
#define UI_HEADER_H (24)
/** Footer band height (1 px border + 23 px fill). */
#define UI_FOOTER_H (24)
/** Horizontal advance of one 1x glyph. */
#define UI_GLYPH_ADV (6)
/** @brief Glyph height at scale 1. */
#define UI_GLYPH_H (7)

#define UI_LIST_TOP_PAD (4)
#define UI_LIST_PITCH   (37)
#define UI_LIST_CARD_H  (34)

#define UI_FADER_X0     (8)
#define UI_FADER_PITCH  (78)
#define UI_FADER_CARD_W (72)

#define UI_FOCUS_CARD_H (180)

#define UI_OVERLAY_W      (272)
#define UI_OVERLAY_H      (112)
#define UI_OVERLAY_TEXT_W (210)

/* ==== Internal Types ====================================================== */

/** @brief Pixel layout derived from a @ref vmxDeckUiDisplaySpec_t. */
typedef struct vmxDeckUiLayout
{
    /** @brief Panel width. */
    int32_t width;
    /** @brief Top of the footer band (its border row). */
    int32_t footerY;
    /** @brief Top of the body between header and footer. */
    int32_t bodyY;
    /** @brief Body height. */
    int32_t bodyH;
    /** @brief Mixer List rows that fit in the body. */
    uint8_t listRows;
    /** @brief Fader Bank columns that fit across the panel. */
    uint8_t faderCols;
} vmxDeckUiLayout_t;

/* ==== Forward Declarations ================================================ */

static void
s_computeLayout(const vmxDeckUiDisplaySpec_t *pSpec, vmxDeckUiLayout_t *pL);
static size_t   s_charsFit(int32_t widthPx, int32_t advPx, size_t cap);
static int32_t  s_minI32(int32_t a, int32_t b);
static uint32_t s_stripsOverlapping(
    const vmxDeckUiDisplaySpec_t *pSpec,
    int32_t                       y0,
    int32_t                       y1
);

static void s_formatPercent(char *pBuf, size_t cap, uint8_t pct);
static void s_drawPercent(
    vmxDeckGfx_t  *pGfx,
    int32_t        x,
    int32_t        y,
    vmxDeckUq115_t volume,
    uint16_t       colour,
    uint8_t        scale
);
static const char *s_linkStateShort(vmxDeckClientLinkState_t st);
static uint16_t    s_linkStateBg(vmxDeckClientLinkState_t st);
static uint16_t    s_linkStateFg(vmxDeckClientLinkState_t st);
static void        s_drawHeader(
    vmxDeckGfx_t              *pGfx,
    const vmxDeckUiLayout_t   *pL,
    const vmxDeckClientApp_t  *pApp,
    const vmxDeckClientDiag_t *pDiag
);
static void s_drawFooter(
    vmxDeckGfx_t            *pGfx,
    const vmxDeckUiLayout_t *pL,
    vmxDeckAppMode_t         mode
);
static void s_drawWaitingOverlay(
    vmxDeckGfx_t              *pGfx,
    const vmxDeckUiLayout_t   *pL,
    const vmxDeckClientDiag_t *pDiag
);
static void s_drawEmptyHint(
    vmxDeckGfx_t            *pGfx,
    const vmxDeckUiLayout_t *pL,
    int32_t                  blockW,
    const char              *pText
);
static void s_drawModeMixerList(
    vmxDeckGfx_t               *pGfx,
    const vmxDeckUiLayout_t    *pL,
    const vmxDeckClientApp_t   *pApp,
    const vmxDeckClientState_t *pState
);
static void s_drawModeFocusVu(
    vmxDeckGfx_t               *pGfx,
    const vmxDeckUiLayout_t    *pL,
    const vmxDeckClientState_t *pState
);
static void s_drawModeFaderBank(
    vmxDeckGfx_t               *pGfx,
    const vmxDeckUiLayout_t    *pL,
    const vmxDeckClientApp_t   *pApp,
    const vmxDeckClientState_t *pState
);
static void s_drawModeSettings(
    vmxDeckGfx_t             *pGfx,
    const vmxDeckUiLayout_t  *pL,
    const vmxDeckClientApp_t *pApp
);
static void s_drawDiagRow(
    vmxDeckGfx_t            *pGfx,
    const vmxDeckUiLayout_t *pL,
    int32_t                  row,
    const char              *pKey,
    const char              *pVal,
    uint16_t                 valCol
);
static void s_drawDiagPageLink(
    vmxDeckGfx_t              *pGfx,
    const vmxDeckUiLayout_t   *pL,
    const vmxDeckClientDiag_t *pDiag
);
static void s_drawDiagPageSystem(
    vmxDeckGfx_t               *pGfx,
    const vmxDeckUiLayout_t    *pL,
    const vmxDeckClientState_t *pState,
    const vmxDeckClientDiag_t  *pDiag
);
static void s_drawDiagPageBoot(
    vmxDeckGfx_t              *pGfx,
    const vmxDeckUiLayout_t   *pL,
    const vmxDeckClientDiag_t *pDiag
);
static void s_formatShare(char *pBuf, size_t size, uint16_t permille);
static void s_drawDiagPageCpu(
    vmxDeckGfx_t              *pGfx,
    const vmxDeckUiLayout_t   *pL,
    const vmxDeckClientDiag_t *pDiag
);
static void s_drawDiagPagePerf(
    vmxDeckGfx_t              *pGfx,
    const vmxDeckUiLayout_t   *pL,
    const vmxDeckClientDiag_t *pDiag
);
static void s_drawModeDiagnostics(
    vmxDeckGfx_t               *pGfx,
    const vmxDeckUiLayout_t    *pL,
    const vmxDeckClientApp_t   *pApp,
    const vmxDeckClientState_t *pState,
    const vmxDeckClientDiag_t  *pDiag
);
static void s_renderStripContents(
    vmxDeckGfx_t               *pGfx,
    const vmxDeckUiLayout_t    *pL,
    const vmxDeckClientApp_t   *pApp,
    const vmxDeckClientState_t *pState,
    const vmxDeckClientDiag_t  *pDiag
);

static uint32_t s_blockChecksum(
    const uint16_t *pBlock,
    uint32_t        blockW,
    uint32_t        width,
    uint32_t        height
);
static bool s_keepChanges(
    vmxDeckUiShown_t             *pShown,
    const vmxDeckUiDisplaySpec_t *pSpec,
    uint8_t                       strip,
    uint16_t                     *pPixels,
    uint16_t                     *pX0,
    uint16_t                     *pX1
);

/* ==== Public Function Implementations ===================================== */

uint8_t
vmxDeckUiRender
(
    const vmxDeckUiTarget_t    *pTarget,
    const vmxDeckClientApp_t   *pApp,
    const vmxDeckClientState_t *pState,
    const vmxDeckClientDiag_t  *pDiag,
    uint32_t                    dirtyStripsMask
)
{
    if ((pTarget == NULL) || (pTarget->pStripBufA == NULL) ||
        (pTarget->pFlushFn == NULL) || (pApp == NULL) || (pState == NULL) ||
        !vmxDeckUiDisplaySpecIsValid(&pTarget->display))
    {
        return 0U;
    }

    vmxDeckClientDiag_t zeroDiag;
    if (pDiag == NULL)
    {
        memset(&zeroDiag, 0, sizeof(zeroDiag));
        pDiag = &zeroDiag;
    }

    const vmxDeckUiDisplaySpec_t *pSpec = &pTarget->display;
    vmxDeckUiLayout_t             layout;
    s_computeLayout(pSpec, &layout);

    vmxDeckUiShown_t *pShown = pTarget->pShown;
    if (pShown != NULL && pShown->mode != (uint8_t)pApp->mode)
    {
        pShown->knownStrips = 0U;
        pShown->mode        = (uint8_t)pApp->mode;
    }

    const uint8_t stripCount = vmxDeckUiStripCount(pSpec);
    uint8_t       rendered   = 0U;
    uint8_t       sent       = 0U;
    for (uint8_t s = 0U; s < stripCount; ++s)
    {
        if ((dirtyStripsMask & ((uint32_t)1U << s)) == 0U)
        {
            continue;
        }

        uint16_t *pBuf = (((sent & 1U) != 0U) && (pTarget->pStripBufB != NULL))
                             ? pTarget->pStripBufB
                             : pTarget->pStripBufA;

        uint16_t y0 = (uint16_t)((uint16_t)s * pSpec->stripHeight);
        uint16_t y1 = (uint16_t)(y0 + pSpec->stripHeight - 1U);

        vmxDeckGfx_t gfx;
        vmxDeckGfxBeginStrip(&gfx, pBuf, pSpec->width, y0, pSpec->stripHeight);
        s_renderStripContents(&gfx, &layout, pApp, pState, pDiag);

        uint16_t x0 = 0U;
        uint16_t x1 = (uint16_t)(pSpec->width - 1U);
        if (pShown == NULL || s_keepChanges(pShown, pSpec, s, pBuf, &x0, &x1))
        {
            pTarget->pFlushFn(x0, y0, x1, y1, pBuf, pTarget->pUserData);
            sent++;
        }
        rendered++;
    }
    return rendered;
}

uint32_t
vmxDeckUiPeakDirtyMask
(
    vmxDeckAppMode_t              mode,
    const vmxDeckUiDisplaySpec_t *pSpec
)
{
    if (!vmxDeckUiDisplaySpecIsValid(pSpec))
    {
        return 0U;
    }

    vmxDeckUiLayout_t layout;
    s_computeLayout(pSpec, &layout);

    switch (mode)
    {
        case VMXDECK_APP_MODE_MIXER_LIST:
        {
            /* Every visible row carries a live peak meter. */
            const int32_t top = layout.bodyY + UI_LIST_TOP_PAD;
            return s_stripsOverlapping(
                pSpec, top,
                top + ((int32_t)layout.listRows * UI_LIST_PITCH) -
                    (UI_LIST_PITCH - UI_LIST_CARD_H)
            );
        }
        case VMXDECK_APP_MODE_FOCUS_VU:
        {
            /* The wide peak meter only. */
            const int32_t cardY =
                layout.bodyY + ((layout.bodyH - UI_FOCUS_CARD_H) / 2);
            return s_stripsOverlapping(pSpec, cardY + 130, cardY + 156);
        }
        case VMXDECK_APP_MODE_FADER_BANK:
        {
            /* The vertical fader tracks and meters. */
            const int32_t trackY = layout.bodyY + 4 + 24;
            const int32_t trackH = layout.bodyH - 8 - 60;
            return s_stripsOverlapping(pSpec, trackY, trackY + trackH);
        }
        case VMXDECK_APP_MODE_SETTINGS:
        case VMXDECK_APP_MODE_DIAGNOSTICS:
        default: return 0U;
    }
}

bool
vmxDeckUiDisplaySpecIsValid
(
    const vmxDeckUiDisplaySpec_t *pSpec
)
{
    if ((pSpec == NULL) || (pSpec->stripHeight == 0U) ||
        (pSpec->width < VMXDECK_UI_MIN_WIDTH) ||
        (pSpec->height < VMXDECK_UI_MIN_HEIGHT) ||
        (pSpec->width > VMXDECK_UI_MAX_DIMENSION) ||
        (pSpec->height > VMXDECK_UI_MAX_DIMENSION))
    {
        return false;
    }
    return ((pSpec->height % pSpec->stripHeight) == 0U) &&
           ((pSpec->height / pSpec->stripHeight) <= VMXDECK_UI_MAX_STRIPS);
}

uint8_t
vmxDeckUiStripCount
(
    const vmxDeckUiDisplaySpec_t *pSpec
)
{
    if (!vmxDeckUiDisplaySpecIsValid(pSpec))
    {
        return 0U;
    }
    return (uint8_t)(pSpec->height / pSpec->stripHeight);
}

uint32_t
vmxDeckUiAllStripsMask
(
    const vmxDeckUiDisplaySpec_t *pSpec
)
{
    const uint8_t count = vmxDeckUiStripCount(pSpec);
    if (count >= VMXDECK_UI_MAX_STRIPS)
    {
        return UINT32_MAX;
    }
    return ((uint32_t)1U << count) - 1U;
}

uint8_t
vmxDeckUiMixerListRows
(
    const vmxDeckUiDisplaySpec_t *pSpec
)
{
    if (!vmxDeckUiDisplaySpecIsValid(pSpec))
    {
        return 0U;
    }
    vmxDeckUiLayout_t layout;
    s_computeLayout(pSpec, &layout);
    return layout.listRows;
}

uint8_t
vmxDeckUiFaderBankColumns
(
    const vmxDeckUiDisplaySpec_t *pSpec
)
{
    if (!vmxDeckUiDisplaySpecIsValid(pSpec))
    {
        return 0U;
    }
    vmxDeckUiLayout_t layout;
    s_computeLayout(pSpec, &layout);
    return layout.faderCols;
}

/* ==== Static Function Implementations ===================================== */

/** @brief MurmurHash3's mixing, over a block's pixels, two at a time. */
static uint32_t
s_blockChecksum
(
    const uint16_t *pBlock,
    uint32_t        blockW,
    uint32_t        width,
    uint32_t        height
)
{
    uint32_t sum = 0U;
    for (uint32_t y = 0U; y < height; ++y)
    {
        const uint16_t *pRow = &pBlock[(size_t)y * width];
        for (uint32_t x = 0U; x < blockW; x += 2U)
        {
            const uint32_t second  = (x + 1U < blockW) ? pRow[x + 1U] : 0U;
            uint32_t       pair    = pRow[x] | (second << 16U);
            pair                  *= 0xCC9E2D51U;
            pair                   = (pair << 15U) | (pair >> 17U);
            sum                   ^= pair * 0x1B873593U;
            sum                    = (sum << 13U) | (sum >> 19U);
            sum                    = (sum * 5U) + 0xE6546B64U;
        }
    }
    return sum;
}

/**
 * @brief Notes what @p strip shows from now on, and moves the part of @p pPixels that differs
 *        from before to its start, as a picture of its own.
 * @param pShown  What the panel shows.
 * @param pSpec   Its geometry.
 * @param strip   Which strip.
 * @param pPixels The strip as it is drawn now.
 * @param pX0     The part's first column.
 * @param pX1     The part's last column.
 * @return False if nothing differs: there is nothing to send.
 */
static bool
s_keepChanges
(
    vmxDeckUiShown_t             *pShown,
    const vmxDeckUiDisplaySpec_t *pSpec,
    uint8_t                       strip,
    uint16_t                     *pPixels,
    uint16_t                     *pX0,
    uint16_t                     *pX1
)
{
    const uint32_t width  = pSpec->width;
    const uint32_t height = pSpec->stripHeight;
    const uint32_t blocks =
        (width + VMXDECK_UI_BLOCK_WIDTH - 1U) / VMXDECK_UI_BLOCK_WIDTH;
    const uint32_t bit    = (uint32_t)1U << strip;
    const bool     bKnown = (pShown->knownStrips & bit) != 0U;
    uint32_t      *pSums  = &pShown->pChecksums[(size_t)strip * blocks];
    uint32_t       first  = blocks;
    uint32_t       last   = 0U;
    for (uint32_t block = 0U; block < blocks; ++block)
    {
        const uint32_t x    = block * VMXDECK_UI_BLOCK_WIDTH;
        const uint32_t left = width - x;
        const uint32_t sum  = s_blockChecksum(
            &pPixels[x],
            left < VMXDECK_UI_BLOCK_WIDTH ? left : VMXDECK_UI_BLOCK_WIDTH,
            width, height
        );
        if (!bKnown || sum != pSums[block])
        {
            first = (first == blocks) ? block : first;
            last  = block;
        }
        pSums[block] = sum;
    }
    pShown->knownStrips |= bit;
    if (first == blocks)
    {
        return false;
    }
    const uint32_t x0  = first * VMXDECK_UI_BLOCK_WIDTH;
    const uint32_t end = (last + 1U) * VMXDECK_UI_BLOCK_WIDTH;
    const uint32_t x1  = (end < width ? end : width) - 1U;
    const uint32_t w   = x1 - x0 + 1U;
    if (w < width)
    {
        for (uint32_t y = 0U; y < height; ++y)
        {
            (void)memmove(
                &pPixels[(size_t)y * w], &pPixels[((size_t)y * width) + x0],
                (size_t)w * sizeof(uint16_t)
            );
        }
    }
    *pX0 = (uint16_t)x0;
    *pX1 = (uint16_t)x1;
    return true;
}

static void
s_computeLayout
(
    const vmxDeckUiDisplaySpec_t *pSpec,
    vmxDeckUiLayout_t            *pL
)
{
    pL->width   = (int32_t)pSpec->width;
    pL->footerY = (int32_t)pSpec->height - UI_FOOTER_H;
    pL->bodyY   = UI_HEADER_H;
    pL->bodyH   = pL->footerY - pL->bodyY;

    pL->listRows  = (uint8_t)(((pL->bodyH - UI_LIST_TOP_PAD - UI_LIST_CARD_H) /
                               UI_LIST_PITCH) +
                              1);
    pL->faderCols = (uint8_t)(((pL->width - UI_FADER_X0 - UI_FADER_CARD_W) /
                               UI_FADER_PITCH) +
                              1);
}

static size_t
s_charsFit
(
    int32_t widthPx,
    int32_t advPx,
    size_t  cap
)
{
    /* vmxDeckGfxDrawText() treats 0 as "no limit", so never return it. */
    int32_t n = widthPx / advPx;
    if (n < 1)
    {
        n = 1;
    }
    return ((size_t)n < cap) ? (size_t)n : cap;
}

static int32_t
s_minI32
(
    int32_t a,
    int32_t b
)
{
    return (a < b) ? a : b;
}

static uint32_t
s_stripsOverlapping
(
    const vmxDeckUiDisplaySpec_t *pSpec,
    int32_t                       y0,
    int32_t                       y1
)
{
    const int32_t stripH = (int32_t)pSpec->stripHeight;
    const uint8_t count  = vmxDeckUiStripCount(pSpec);
    uint32_t      mask   = 0U;
    for (uint8_t s = 0U; s < count; ++s)
    {
        const int32_t top = (int32_t)s * stripH;
        if ((top < y1) && ((top + stripH) > y0))
        {
            mask |= (uint32_t)1U << s;
        }
    }
    return mask;
}

/** @brief Draws a volume in percent, highlighted in red above 100 %. */
static void
s_drawPercent
(
    vmxDeckGfx_t  *pGfx,
    int32_t        x,
    int32_t        y,
    vmxDeckUq115_t volume,
    uint16_t       colour,
    uint8_t        scale
)
{
    uint8_t pct = vmxDeckUq115ToPercent(volume);
    char    text[8];
    s_formatPercent(text, sizeof(text), pct);
    if (pct > 100U)
    {
        /* Four glyphs and an even border: "150%". */
        int32_t border = (int32_t)scale + 1;
        vmxDeckGfxFillRect(
            pGfx, x - border, y - border,
            (4 * UI_GLYPH_ADV * (int32_t)scale) - (int32_t)scale + (2 * border),
            (UI_GLYPH_H * (int32_t)scale) + (2 * border), VMXDECK_COL_RED_DARK
        );
        colour = VMXDECK_COL_RED;
    }
    vmxDeckGfxDrawText(pGfx, x, y, text, 4U, colour, scale);
}

static void
s_formatPercent
(
    char   *pBuf,
    size_t  cap,
    uint8_t pct
)
{
    (void)snprintf(pBuf, cap, "%3u%%", (unsigned)pct);
}

static const char *
s_linkStateShort
(
    vmxDeckClientLinkState_t st
)
{
    switch (st)
    {
        case VMXDECK_LINK_READY: return "SYNCED";
        case VMXDECK_LINK_SYNCING: return "SYNC..";
        case VMXDECK_LINK_HANDSHAKING: return "HELLO";
        case VMXDECK_LINK_DISCONNECTED:
        default: return "OFFLINE";
    }
}

static uint16_t
s_linkStateBg
(
    vmxDeckClientLinkState_t st
)
{
    switch (st)
    {
        case VMXDECK_LINK_READY: return VMXDECK_COL_GREEN_DARK;
        case VMXDECK_LINK_SYNCING:
        case VMXDECK_LINK_HANDSHAKING: return VMXDECK_RGB565(120U, 68U, 8U);
        default: return VMXDECK_COL_RED_DARK;
    }
}

static uint16_t
s_linkStateFg
(
    vmxDeckClientLinkState_t st
)
{
    switch (st)
    {
        case VMXDECK_LINK_READY: return VMXDECK_COL_GREEN;
        case VMXDECK_LINK_SYNCING:
        case VMXDECK_LINK_HANDSHAKING: return VMXDECK_COL_AMBER;
        default: return VMXDECK_COL_RED;
    }
}

static void
s_drawHeader
(
    vmxDeckGfx_t              *pGfx,
    const vmxDeckUiLayout_t   *pL,
    const vmxDeckClientApp_t  *pApp,
    const vmxDeckClientDiag_t *pDiag
)
{
    vmxDeckGfxFillRect(
        pGfx, 0, 0, pL->width, UI_HEADER_H - 1, VMXDECK_COL_HEADER
    );
    vmxDeckGfxFillRect(
        pGfx, 0, UI_HEADER_H - 1, pL->width, 1, VMXDECK_COL_BORDER
    );

    vmxDeckGfxDrawText(pGfx, 8, 5, "VMX", 3U, VMXDECK_COL_CYAN, 2U);

    /* Mode pill. */
    vmxDeckGfxFillRoundRect(pGfx, 54, 4, 86, 16, VMXDECK_COL_CARD);
    vmxDeckGfxDrawRect(pGfx, 54, 4, 86, 16, VMXDECK_COL_CYAN);
    vmxDeckGfxDrawText(
        pGfx, 60, 8, vmxDeckAppModeName(pApp->mode), 12U, VMXDECK_COL_TEXT, 1U
    );

    /* Mode index badge (e.g., 1/5). */
    char idxBuf[8];
    (void)snprintf(
        idxBuf, sizeof(idxBuf), "%u/%u", (unsigned)pApp->mode + 1U,
        (unsigned)VMXDECK_APP_MODE_COUNT
    );
    vmxDeckGfxDrawText(pGfx, 148, 8, idxBuf, 4U, VMXDECK_COL_TEXT_DIM, 1U);

    /* Right-aligned link status pill. */
    vmxDeckClientLinkState_t ls =
        (pDiag != NULL) ? pDiag->linkState : VMXDECK_LINK_DISCONNECTED;
    vmxDeckGfxFillRoundRect(pGfx, pL->width - 66, 4, 58, 16, s_linkStateBg(ls));
    vmxDeckGfxDrawText(
        pGfx, pL->width - 58, 8, s_linkStateShort(ls), 7U, s_linkStateFg(ls), 1U
    );
}

static void
s_drawFooter
(
    vmxDeckGfx_t            *pGfx,
    const vmxDeckUiLayout_t *pL,
    vmxDeckAppMode_t         mode
)
{
    vmxDeckGfxFillRect(pGfx, 0, pL->footerY, pL->width, 1, VMXDECK_COL_BORDER);
    vmxDeckGfxFillRect(
        pGfx, 0, pL->footerY + 1, pL->width, UI_FOOTER_H - 1, VMXDECK_COL_HEADER
    );

    const char *pHint = "K1:SEL/MODE   K2:VOL/MUTE   HOLD K1:SLEEP";
    if (mode == VMXDECK_APP_MODE_SETTINGS)
    {
        pHint = "K1:ROW/MODE   K2:ADJUST/APPLY";
    }
    else if (mode == VMXDECK_APP_MODE_DIAGNOSTICS)
    {
        pHint = "K1:PAGE/MODE  K2:PING";
    }
    vmxDeckGfxDrawText(
        pGfx, 8, pL->footerY + 8, pHint,
        s_charsFit(pL->width - 16, UI_GLYPH_ADV, 50U), VMXDECK_COL_TEXT_DIM, 1U
    );
}

static void
s_drawWaitingOverlay
(
    vmxDeckGfx_t              *pGfx,
    const vmxDeckUiLayout_t   *pL,
    const vmxDeckClientDiag_t *pDiag
)
{
    /* Fixed-size card centred in the body, narrowed on small panels. */
    const int32_t ow = s_minI32(UI_OVERLAY_W, pL->width - 16);
    const int32_t ox = (pL->width - ow) / 2;
    const int32_t oy = pL->bodyY + ((pL->bodyH - UI_OVERLAY_H) / 2);
    const int32_t tx = ox + s_minI32(18, (ow - UI_OVERLAY_TEXT_W) / 2);

    vmxDeckGfxFillRoundRect(pGfx, ox, oy, ow, UI_OVERLAY_H, VMXDECK_COL_CARD);
    vmxDeckGfxDrawRect(pGfx, ox, oy, ow, UI_OVERLAY_H, VMXDECK_COL_BORDER);

    vmxDeckGfxDrawText(
        pGfx, tx, oy + 18, "WAITING FOR HOST", 20U, VMXDECK_COL_CYAN, 2U
    );

    vmxDeckClientLinkState_t ls =
        (pDiag != NULL) ? pDiag->linkState : VMXDECK_LINK_DISCONNECTED;
    char statusLine[40];
    (void)snprintf(
        statusLine, sizeof(statusLine), "Link: %s  (USB-C / UART)",
        s_linkStateShort(ls)
    );
    vmxDeckGfxDrawText(
        pGfx, tx, oy + 52, statusLine, 38U, VMXDECK_COL_TEXT, 1U
    );
    vmxDeckGfxDrawText(
        pGfx, tx, oy + 70, "Sending CLIENT_HELLO every 1.0s...", 38U,
        VMXDECK_COL_TEXT_DIM, 1U
    );
    vmxDeckGfxDrawText(
        pGfx, tx, oy + 90, "Push K1 for Settings or Diagnostics", 38U,
        VMXDECK_COL_AMBER, 1U
    );
}

static void
s_drawEmptyHint
(
    vmxDeckGfx_t            *pGfx,
    const vmxDeckUiLayout_t *pL,
    int32_t                  blockW,
    const char              *pText
)
{
    /* Centres a blockW-wide text block slightly above the body's middle. */
    vmxDeckGfxDrawText(
        pGfx, (pL->width - blockW) / 2, pL->bodyY + (pL->bodyH / 2) - 10, pText,
        32U, VMXDECK_COL_TEXT_DIM, 1U
    );
}

static void
s_drawModeMixerList
(
    vmxDeckGfx_t               *pGfx,
    const vmxDeckUiLayout_t    *pL,
    const vmxDeckClientApp_t   *pApp,
    const vmxDeckClientState_t *pState
)
{
    if (pState->itemCount == 0U)
    {
        s_drawEmptyHint(pGfx, pL, 192, "No audio endpoints yet");
        return;
    }

    const uint8_t visible   = pL->listRows;
    const int32_t listTop   = pL->bodyY + UI_LIST_TOP_PAD;
    const int32_t cardW     = pL->width - 18;
    const int32_t valueX    = pL->width - 48;
    const size_t  nameChars = s_charsFit(pL->width - 116, UI_GLYPH_ADV, 255U);
    for (uint8_t row = 0U; row < visible; ++row)
    {
        uint8_t idx = (uint8_t)(pApp->listScrollTop + row);
        if (idx >= pState->itemCount)
        {
            break;
        }

        const vmxDeckClientItemRef_t *pRef = &pState->items[idx];
        bool                          bSelected =
            pState->bHasSelection && (idx == pState->selectedIndex);

        const char    *pName;
        vmxDeckUq115_t volume;
        vmxDeckUq115_t peak;
        vmxDeckUq115_t peakH;
        bool           bMuted;
        bool           bReadonly = false;
        bool           bIsDef    = false;

        if (pRef->bIsDevice)
        {
            const vmxDeckClientDevice_t *pDev = &pState->devices[pRef->slot];
            pName                             = pDev->name;
            volume                            = pDev->volume;
            peak                              = pDev->peak;
            peakH                             = pDev->peakHold;
            bMuted                            = (pDev->bIsMuted != 0U);
            bIsDef                            = (pDev->bIsDefault != 0U);
        }
        else
        {
            const vmxDeckClientSession_t *pSess = &pState->sessions[pRef->slot];
            pName                               = pSess->name;
            volume                              = pSess->volume;
            peak                                = pSess->peak;
            peakH                               = pSess->peakHold;
            bMuted                              = (pSess->bIsMuted != 0U);
            bReadonly =
                (pSess->controlCapability ==
                 (uint8_t)VMXDECK_CONTROL_UNSUPPORTED);
        }

        int32_t ry = listTop + ((int32_t)row * UI_LIST_PITCH);
        vmxDeckGfxFillRoundRect(
            pGfx, 6, ry, cardW, UI_LIST_CARD_H,
            bSelected ? VMXDECK_COL_CARD_SEL : VMXDECK_COL_CARD
        );
        vmxDeckGfxDrawRect(
            pGfx, 6, ry, cardW, UI_LIST_CARD_H,
            bSelected ? VMXDECK_COL_CYAN : VMXDECK_COL_BORDER
        );

        /* Left tag pill: [D*] / [D] / [S]. */
        const char *pTag = "S ";
        if (pRef->bIsDevice)
        {
            pTag = bIsDef ? "D*" : "D ";
        }
        uint16_t tagCol =
            pRef->bIsDevice ? VMXDECK_COL_CYAN : VMXDECK_COL_INDIGO;
        vmxDeckGfxDrawText(pGfx, 12, ry + 5, pTag, 2U, tagCol, 1U);

        /* Name. */
        vmxDeckGfxDrawText(
            pGfx, 30, ry + 5, pName, nameChars,
            bSelected ? VMXDECK_COL_WHITE : VMXDECK_COL_TEXT, 1U
        );

        /* Right-aligned percentage or MUTE / RO indicator. */
        if (bReadonly)
        {
            vmxDeckGfxDrawText(
                pGfx, valueX, ry + 5, "READ", 4U, VMXDECK_COL_TEXT_DIM, 1U
            );
        }
        else if (bMuted)
        {
            vmxDeckGfxDrawText(
                pGfx, valueX, ry + 5, "MUTE", 4U, VMXDECK_COL_RED, 1U
            );
        }
        else
        {
            s_drawPercent(pGfx, valueX, ry + 5, volume, VMXDECK_COL_TEXT, 1U);
        }

        /* Volume bar across the card. */
        int32_t barX = 12;
        int32_t barW = pL->width - 32;
        int32_t volW =
            (int32_t)(((uint32_t)vmxDeckUq115Clamp(volume) * (uint32_t)barW) /
                      VMXDECK_UQ1_15_ONE);
        uint16_t barCol =
            pRef->bIsDevice ? VMXDECK_COL_CYAN : VMXDECK_COL_INDIGO;
        if (bMuted)
        {
            barCol = VMXDECK_COL_RED;
        }
        vmxDeckGfxFillRect(pGfx, barX, ry + 16, barW, 7, VMXDECK_COL_TRACK);
        if (volW > 0)
        {
            vmxDeckGfxFillRect(pGfx, barX, ry + 16, volW, 7, barCol);
        }

        /* Live peak meter directly beneath volume bar. */
        vmxDeckGfxDrawVuBarH(
            pGfx, barX, ry + 25, barW, 5, peak, peakH, VMXDECK_COL_TRACK
        );
    }

    /* Scrollbar when itemCount > visible. */
    if (pState->itemCount > visible)
    {
        int32_t trackX = pL->width - 8;
        int32_t trackY = listTop;
        int32_t trackH = ((int32_t)visible * UI_LIST_PITCH) -
                         (UI_LIST_PITCH - UI_LIST_CARD_H);
        vmxDeckGfxFillRect(pGfx, trackX, trackY, 4, trackH, VMXDECK_COL_TRACK);
        int32_t thumbH =
            (trackH * (int32_t)visible) / (int32_t)pState->itemCount;
        if (thumbH < 14)
        {
            thumbH = 14;
        }
        int32_t maxScroll = (int32_t)(pState->itemCount - visible);
        int32_t thumbY =
            trackY +
            (((trackH - thumbH) * (int32_t)pApp->listScrollTop) / maxScroll);
        vmxDeckGfxFillRect(pGfx, trackX, thumbY, 4, thumbH, VMXDECK_COL_CYAN);
    }
}

static void
s_drawModeFocusVu
(
    vmxDeckGfx_t               *pGfx,
    const vmxDeckUiLayout_t    *pL,
    const vmxDeckClientState_t *pState
)
{
    vmxDeckClientItemRef_t ref;
    if (!vmxDeckClientStateGetSelected(pState, &ref))
    {
        s_drawEmptyHint(pGfx, pL, 160, "No item selected");
        return;
    }

    const char    *pName;
    const char    *pSubtitle;
    vmxDeckUq115_t volume;
    vmxDeckUq115_t peak;
    vmxDeckUq115_t peakH;
    bool           bMuted;
    bool           bReadonly = false;
    uint16_t       accent    = VMXDECK_COL_CYAN;

    if (ref.bIsDevice)
    {
        const vmxDeckClientDevice_t *pDev = &pState->devices[ref.slot];
        pName                             = pDev->name;
        pSubtitle = (pDev->bIsDefault != 0U) ? "DEFAULT OUTPUT DEVICE"
                                             : "AUDIO OUTPUT DEVICE";
        volume    = pDev->volume;
        peak      = pDev->peak;
        peakH     = pDev->peakHold;
        bMuted    = (pDev->bIsMuted != 0U);
    }
    else
    {
        const vmxDeckClientSession_t *pSess = &pState->sessions[ref.slot];
        pName                               = pSess->name;
        bReadonly =
            (pSess->controlCapability == (uint8_t)VMXDECK_CONTROL_UNSUPPORTED);
        pSubtitle = bReadonly ? "AUDIO SESSION (READ-ONLY)" : "AUDIO SESSION";
        volume    = pSess->volume;
        peak      = pSess->peak;
        peakH     = pSess->peakHold;
        bMuted    = (pSess->bIsMuted != 0U);
        accent    = VMXDECK_COL_INDIGO;
    }

    /* Fixed-height card centred in the body, full width. */
    const int32_t w  = pL->width;
    const int32_t cy = pL->bodyY + ((pL->bodyH - UI_FOCUS_CARD_H) / 2);

    vmxDeckGfxFillRoundRect(
        pGfx, 10, cy, w - 20, UI_FOCUS_CARD_H, VMXDECK_COL_CARD
    );
    vmxDeckGfxDrawRect(
        pGfx, 10, cy, w - 20, UI_FOCUS_CARD_H, bMuted ? VMXDECK_COL_RED : accent
    );

    vmxDeckGfxDrawText(
        pGfx, 20, cy + 8, pSubtitle, s_charsFit(w - 116, UI_GLYPH_ADV, 255U),
        accent, 1U
    );
    vmxDeckGfxDrawText(
        pGfx, 20, cy + 22, pName, s_charsFit(w - 56, 2 * UI_GLYPH_ADV, 255U),
        VMXDECK_COL_WHITE, 2U
    );

    /* Giant volume readout. */
    if (bMuted)
    {
        char pct[8];
        s_formatPercent(pct, sizeof(pct), vmxDeckUq115ToPercent(volume));
        vmxDeckGfxDrawText(
            pGfx, 20, cy + 48, pct, 4U, VMXDECK_COL_TEXT_DIM, 3U
        );
    }
    else
    {
        s_drawPercent(pGfx, 20, cy + 48, volume, VMXDECK_COL_WHITE, 3U);
    }

    if (bMuted)
    {
        vmxDeckGfxFillRoundRect(
            pGfx, w - 122, cy + 48, 100, 24, VMXDECK_COL_RED_DARK
        );
        vmxDeckGfxDrawRect(pGfx, w - 122, cy + 48, 100, 24, VMXDECK_COL_RED);
        vmxDeckGfxDrawText(
            pGfx, w - 102, cy + 53, "MUTED", 5U, VMXDECK_COL_RED, 2U
        );
    }
    else if (bReadonly)
    {
        vmxDeckGfxFillRoundRect(
            pGfx, w - 128, cy + 48, 106, 24, VMXDECK_COL_TRACK
        );
        vmxDeckGfxDrawRect(pGfx, w - 128, cy + 48, 106, 24, VMXDECK_COL_BORDER);
        vmxDeckGfxDrawText(
            pGfx, w - 116, cy + 56, "READ-ONLY", 9U, VMXDECK_COL_TEXT_DIM, 1U
        );
    }

    /* Thick volume bar. */
    vmxDeckGfxDrawText(
        pGfx, 20, cy + 82, "VOLUME", 6U, VMXDECK_COL_TEXT_DIM, 1U
    );
    int32_t barW = w - 40;
    int32_t volW =
        (int32_t)(((uint32_t)vmxDeckUq115Clamp(volume) * (uint32_t)barW) /
                  VMXDECK_UQ1_15_ONE);
    vmxDeckGfxFillRect(pGfx, 20, cy + 93, barW, 18, VMXDECK_COL_TRACK);
    if (volW > 0)
    {
        vmxDeckGfxFillRect(
            pGfx, 20, cy + 93, volW, 18, bMuted ? VMXDECK_COL_RED : accent
        );
    }
    vmxDeckGfxDrawRect(pGfx, 20, cy + 93, barW, 18, VMXDECK_COL_BORDER);

    /* Wide high-resolution live VU meter. */
    vmxDeckGfxDrawText(
        pGfx, 20, cy + 119, "PEAK METER", 10U, VMXDECK_COL_TEXT_DIM, 1U
    );
    vmxDeckGfxDrawVuBarH(
        pGfx, 20, cy + 130, barW, 26, peak, peakH, VMXDECK_COL_TRACK
    );
    vmxDeckGfxDrawRect(pGfx, 20, cy + 130, barW, 26, VMXDECK_COL_BORDER);

    /* Scale markings, placed at fixed fractions of the meter (x/280). */
    const int32_t scaleY = cy + 162;
    vmxDeckGfxDrawText(pGfx, 20, scaleY, "-inf", 4U, VMXDECK_COL_TEXT_DIM, 1U);
    vmxDeckGfxDrawText(
        pGfx, 20 + ((barW * 90) / 280), scaleY, "-12dB", 5U,
        VMXDECK_COL_TEXT_DIM, 1U
    );
    vmxDeckGfxDrawText(
        pGfx, 20 + ((barW * 184) / 280), scaleY, "-6dB", 4U, VMXDECK_COL_AMBER,
        1U
    );
    vmxDeckGfxDrawText(
        pGfx, 20 + barW - 24, scaleY, "0dB", 3U, VMXDECK_COL_RED, 1U
    );
}

static void
s_drawModeFaderBank
(
    vmxDeckGfx_t               *pGfx,
    const vmxDeckUiLayout_t    *pL,
    const vmxDeckClientApp_t   *pApp,
    const vmxDeckClientState_t *pState
)
{
    if (pState->itemCount == 0U)
    {
        s_drawEmptyHint(pGfx, pL, 192, "No audio channels yet");
        return;
    }

    /* Fixed-width columns; the card and track stretch with the body. */
    const uint8_t cols  = pL->faderCols;
    const int32_t cardY = pL->bodyY + 4;
    const int32_t cardH = pL->bodyH - 8;
    for (uint8_t c = 0U; c < cols; ++c)
    {
        uint8_t idx = (uint8_t)(pApp->faderScrollLeft + c);
        if (idx >= pState->itemCount)
        {
            break;
        }

        const vmxDeckClientItemRef_t *pRef = &pState->items[idx];
        bool                          bSelected =
            pState->bHasSelection && (idx == pState->selectedIndex);

        const char    *pName;
        vmxDeckUq115_t volume;
        vmxDeckUq115_t peak;
        vmxDeckUq115_t peakH;
        bool           bMuted;

        if (pRef->bIsDevice)
        {
            const vmxDeckClientDevice_t *pDev = &pState->devices[pRef->slot];
            pName                             = pDev->name;
            volume                            = pDev->volume;
            peak                              = pDev->peak;
            peakH                             = pDev->peakHold;
            bMuted                            = (pDev->bIsMuted != 0U);
        }
        else
        {
            const vmxDeckClientSession_t *pSess = &pState->sessions[pRef->slot];
            pName                               = pSess->name;
            volume                              = pSess->volume;
            peak                                = pSess->peak;
            peakH                               = pSess->peakHold;
            bMuted                              = (pSess->bIsMuted != 0U);
        }

        int32_t cx = UI_FADER_X0 + ((int32_t)c * UI_FADER_PITCH);
        vmxDeckGfxFillRoundRect(
            pGfx, cx, cardY, UI_FADER_CARD_W, cardH,
            bSelected ? VMXDECK_COL_CARD_SEL : VMXDECK_COL_CARD
        );
        vmxDeckGfxDrawRect(
            pGfx, cx, cardY, UI_FADER_CARD_W, cardH,
            bSelected ? VMXDECK_COL_CYAN : VMXDECK_COL_BORDER
        );

        /* Top value / mute lamp. */
        if (bMuted)
        {
            vmxDeckGfxFillRect(
                pGfx, cx + 10, cardY + 5, 52, 13, VMXDECK_COL_RED_DARK
            );
            vmxDeckGfxDrawText(
                pGfx, cx + 22, cardY + 8, "MUTE", 4U, VMXDECK_COL_RED, 1U
            );
        }
        else
        {
            s_drawPercent(
                pGfx, cx + 22, cardY + 8, volume, VMXDECK_COL_TEXT, 1U
            );
        }

        /* Vertical volume fader track (left) + VU meter (right). */
        int32_t trkY = cardY + 24;
        int32_t trkH = cardH - 60;
        int32_t fillH =
            (int32_t)(((uint32_t)vmxDeckUq115Clamp(volume) * (uint32_t)trkH) /
                      VMXDECK_UQ1_15_ONE);
        uint16_t fillCol =
            pRef->bIsDevice ? VMXDECK_COL_CYAN : VMXDECK_COL_INDIGO;
        if (bMuted)
        {
            fillCol = VMXDECK_COL_RED;
        }

        vmxDeckGfxFillRect(pGfx, cx + 14, trkY, 20, trkH, VMXDECK_COL_TRACK);
        if (fillH > 0)
        {
            vmxDeckGfxFillRect(
                pGfx, cx + 14, trkY + trkH - fillH, 20, fillH, fillCol
            );
        }
        /* Fader cap thumb. */
        int32_t thumbY = trkY + trkH - fillH - 3;
        if (thumbY < trkY)
        {
            thumbY = trkY;
        }
        if (thumbY > (trkY + trkH - 6))
        {
            thumbY = trkY + trkH - 6;
        }
        vmxDeckGfxFillRect(pGfx, cx + 11, thumbY, 26, 6, VMXDECK_COL_WHITE);

        /* Vertical peak meter. */
        vmxDeckGfxDrawVuBarV(
            pGfx, cx + 44, trkY, 14, trkH, peak, peakH, VMXDECK_COL_TRACK
        );

        /* Channel tag & short label at bottom. */
        const int32_t cardBottom = cardY + cardH;
        vmxDeckGfxDrawText(
            pGfx, cx + 6, cardBottom - 28, pRef->bIsDevice ? "DEV" : "APP", 3U,
            pRef->bIsDevice ? VMXDECK_COL_CYAN : VMXDECK_COL_INDIGO, 1U
        );
        vmxDeckGfxDrawText(
            pGfx, cx + 6, cardBottom - 16, pName, 10U, VMXDECK_COL_TEXT, 1U
        );
    }
}

static void
s_drawModeSettings
(
    vmxDeckGfx_t             *pGfx,
    const vmxDeckUiLayout_t  *pL,
    const vmxDeckClientApp_t *pApp
)
{
    static const char *const settingLabels[VMXDECK_SETTING_COUNT] = {
        "Peak Meter Rate",
        "Volume Step Size",
        "LCD Backlight PWM",
        "Resync Host State",
    };

    /* Values are right-anchored; labels shrink to stay clear of them. */
    const int32_t w                             = pL->width;
    const int32_t valueX[VMXDECK_SETTING_COUNT] = {
        w - 106, /* VMXDECK_SETTING_PEAK_RATE */
        w - 94,  /* VMXDECK_SETTING_VOL_STEP */
        w - 154, /* VMXDECK_SETTING_BACKLIGHT (bar start) */
        w - 124, /* VMXDECK_SETTING_RESYNC */
    };

    char valBuf[24];
    for (uint8_t i = 0U; i < (uint8_t)VMXDECK_SETTING_COUNT; ++i)
    {
        bool    bSelected = (pApp->settingsCursor == i);
        int32_t ry        = pL->bodyY + 8 + ((int32_t)i * 44);
        int32_t vx        = valueX[i];

        vmxDeckGfxFillRoundRect(
            pGfx, 12, ry, w - 24, 38,
            bSelected ? VMXDECK_COL_CARD_SEL : VMXDECK_COL_CARD
        );
        vmxDeckGfxDrawRect(
            pGfx, 12, ry, w - 24, 38,
            bSelected ? VMXDECK_COL_CYAN : VMXDECK_COL_BORDER
        );

        vmxDeckGfxDrawText(
            pGfx, 22, ry + 15, settingLabels[i],
            s_charsFit(vx - 26, UI_GLYPH_ADV, 22U),
            bSelected ? VMXDECK_COL_WHITE : VMXDECK_COL_TEXT, 1U
        );

        switch ((vmxDeckSettingItem_t)i)
        {
            case VMXDECK_SETTING_PEAK_RATE:
            {
                uint16_t p = vmxDeckClientAppPeakPeriodMs(pApp);
                if (p == 0U)
                {
                    (void)snprintf(valBuf, sizeof(valBuf), "<  OFF  >");
                }
                else
                {
                    (void)snprintf(
                        valBuf, sizeof(valBuf), "< %3u ms >", (unsigned)p
                    );
                }
                vmxDeckGfxDrawText(
                    pGfx, vx, ry + 15, valBuf, 14U, VMXDECK_COL_CYAN, 1U
                );
                break;
            }
            case VMXDECK_SETTING_VOL_STEP:
                (void)snprintf(
                    valBuf, sizeof(valBuf), "<  %u%%  >",
                    (unsigned)vmxDeckClientAppVolStepPct(pApp)
                );
                vmxDeckGfxDrawText(
                    pGfx, vx, ry + 15, valBuf, 12U, VMXDECK_COL_CYAN, 1U
                );
                break;

            case VMXDECK_SETTING_BACKLIGHT:
            {
                uint8_t bl = pApp->settings.backlightPct;
                int32_t bw = (int32_t)(((uint32_t)bl * 64U) / 100U);
                vmxDeckGfxFillRect(
                    pGfx, vx, ry + 14, 64, 10, VMXDECK_COL_TRACK
                );
                vmxDeckGfxFillRect(
                    pGfx, vx, ry + 14, bw, 10, VMXDECK_COL_AMBER
                );
                (void)snprintf(valBuf, sizeof(valBuf), "%3u%%", (unsigned)bl);
                vmxDeckGfxDrawText(
                    pGfx, vx + 74, ry + 15, valBuf, 6U, VMXDECK_COL_AMBER, 1U
                );
                break;
            }

            case VMXDECK_SETTING_RESYNC:
                vmxDeckGfxDrawText(
                    pGfx, vx, ry + 15, "[PUSH K2 SYNC]", 16U, VMXDECK_COL_GREEN,
                    1U
                );
                break;

            default: break;
        }
    }
}

static void
s_drawDiagRow
(
    vmxDeckGfx_t            *pGfx,
    const vmxDeckUiLayout_t *pL,
    int32_t                  row,
    const char              *pKey,
    const char              *pVal,
    uint16_t                 valCol
)
{
    int32_t y = pL->bodyY + 12 + (row * 21);
    vmxDeckGfxDrawText(pGfx, 20, y, pKey, 20U, VMXDECK_COL_TEXT_DIM, 1U);
    vmxDeckGfxDrawText(
        pGfx, 152, y, pVal, s_charsFit(pL->width - 176, UI_GLYPH_ADV, 24U),
        valCol, 1U
    );
}

/** @brief A row whose value is a number of bytes. */
static void
s_drawDiagBytes
(
    vmxDeckGfx_t            *pGfx,
    const vmxDeckUiLayout_t *pL,
    int32_t                  row,
    const char              *pKey,
    uint32_t                 bytes,
    uint16_t                 valCol
)
{
    char buf[16];
    (void)snprintf(buf, sizeof buf, "%lu B", (unsigned long)bytes);
    s_drawDiagRow(pGfx, pL, row, pKey, buf, valCol);
}

/**
 * @brief The pages' scroll bar, inside the card's right edge: one piece for each page, the
 *        shown one lit.
 */
static void
s_drawDiagScrollBar
(
    vmxDeckGfx_t            *pGfx,
    const vmxDeckUiLayout_t *pL,
    int32_t                  cardY,
    int32_t                  cardH,
    uint32_t                 page
)
{
    enum
    {
        BAR_W   = 4,
        BAR_X   = 18, /* From the panel's right edge: right of every value */
        BAR_PAD = 8,
        GAP     = 4,
        PAGES   = VMXDECK_UI_DIAG_PAGES,
    };
    const int32_t pieceH =
        (cardH - (2 * BAR_PAD) - ((PAGES - 1) * GAP)) / PAGES;
    for (int32_t i = 0; i < PAGES; ++i)
    {
        vmxDeckGfxFillRect(
            pGfx, pL->width - BAR_X, cardY + BAR_PAD + (i * (pieceH + GAP)),
            BAR_W, pieceH,
            ((uint32_t)i == page) ? VMXDECK_COL_CYAN : VMXDECK_COL_BORDER
        );
    }
}

static void
s_drawDiagPageLink
(
    vmxDeckGfx_t              *pGfx,
    const vmxDeckUiLayout_t   *pL,
    const vmxDeckClientDiag_t *pDiag
)
{
    char buf[32];

    s_drawDiagRow(
        pGfx, pL, 0, "LINK STATE", s_linkStateShort(pDiag->linkState),
        s_linkStateFg(pDiag->linkState)
    );
    (void)snprintf(
        buf, sizeof(buf), "#%lu", (unsigned long)pDiag->sessionEpoch
    );
    s_drawDiagRow(pGfx, pL, 1, "SESSION EPOCH", buf, VMXDECK_COL_TEXT);

    (void)snprintf(
        buf, sizeof(buf), "%u ms", (unsigned)pDiag->activePeakPeriodMs
    );
    s_drawDiagRow(pGfx, pL, 2, "PEAK PERIOD", buf, VMXDECK_COL_CYAN);

    (void)snprintf(buf, sizeof(buf), "%lu ms", (unsigned long)pDiag->lastRttMs);
    s_drawDiagRow(pGfx, pL, 3, "PING RTT", buf, VMXDECK_COL_GREEN);

    (void)snprintf(
        buf, sizeof(buf), "%lu / %lu", (unsigned long)pDiag->rxFrames,
        (unsigned long)pDiag->txFrames
    );
    s_drawDiagRow(pGfx, pL, 4, "RX / TX FRAMES", buf, VMXDECK_COL_TEXT);

    uint32_t wireErrs = pDiag->rxCrcErrors + pDiag->rxCobsErrors +
                        pDiag->rxLengthErrors + pDiag->rxOverflowErrors +
                        pDiag->rxDecodeErrors;
    (void)snprintf(
        buf, sizeof(buf), "%lu (CRC:%lu)", (unsigned long)wireErrs,
        (unsigned long)pDiag->rxCrcErrors
    );
    s_drawDiagRow(
        pGfx, pL, 5, "WIRE ERRORS", buf,
        (wireErrs == 0U) ? VMXDECK_COL_GREEN : VMXDECK_COL_RED
    );

    (void)snprintf(
        buf, sizeof(buf), "%lu / %lu", (unsigned long)pDiag->acksOk,
        (unsigned long)pDiag->nacks
    );
    s_drawDiagRow(
        pGfx, pL, 6, "ACKS / NACKS", buf,
        (pDiag->nacks == 0U) ? VMXDECK_COL_TEXT : VMXDECK_COL_AMBER
    );

    (void)snprintf(buf, sizeof(buf), "%lu", (unsigned long)pDiag->reconnects);
    s_drawDiagRow(pGfx, pL, 7, "RECONNECTS", buf, VMXDECK_COL_TEXT_DIM);
}

static void
s_drawDiagPageSystem
(
    vmxDeckGfx_t               *pGfx,
    const vmxDeckUiLayout_t    *pL,
    const vmxDeckClientState_t *pState,
    const vmxDeckClientDiag_t  *pDiag
)
{
    char buf[32];

    if ((pDiag->rtosFreeHeapBytes == 0U) && (pDiag->rtosMinHeapBytes == 0U))
    {
        /* FreeRTOS counts its heap from the first allocation on. The STM32 and Pico 2 decks
         * make none: "0 B" would look like a deck that has run out of memory. */
        s_drawDiagRow(
            pGfx, pL, 0, "RTOS FREE HEAP", "not used", VMXDECK_COL_TEXT_DIM
        );
        s_drawDiagRow(
            pGfx, pL, 1, "MIN FREE HEAP", "not used", VMXDECK_COL_TEXT_DIM
        );
    }
    else
    {
        s_drawDiagBytes(
            pGfx, pL, 0, "RTOS FREE HEAP", pDiag->rtosFreeHeapBytes,
            VMXDECK_COL_GREEN
        );
        s_drawDiagBytes(
            pGfx, pL, 1, "MIN FREE HEAP", pDiag->rtosMinHeapBytes,
            VMXDECK_COL_CYAN
        );
    }

    s_drawDiagBytes(
        pGfx, pL, 2, "PROTO STACK HWM", pDiag->rtosProtoStackLeftBytes,
        VMXDECK_COL_TEXT
    );

    s_drawDiagBytes(
        pGfx, pL, 3, "INPUT STACK HWM", pDiag->rtosInputStackLeftBytes,
        VMXDECK_COL_TEXT
    );

    s_drawDiagBytes(
        pGfx, pL, 4, "DISP STACK HWM", pDiag->rtosDisplayStackLeftBytes,
        VMXDECK_COL_TEXT
    );

    (void)snprintf(
        buf, sizeof(buf), "%u dev / %u sess", (unsigned)pState->deviceCount,
        (unsigned)pState->sessionCount
    );
    s_drawDiagRow(pGfx, pL, 5, "AUDIO ITEMS", buf, VMXDECK_COL_TEXT);

    (void)snprintf(
        buf, sizeof(buf), "%lu", (unsigned long)pState->completedSnapshots
    );
    s_drawDiagRow(pGfx, pL, 6, "SNAPSHOTS", buf, VMXDECK_COL_TEXT);

    const char *pBoard =
        ((pDiag->pBoardName != NULL) && (pDiag->pBoardName[0] != '\0'))
            ? pDiag->pBoardName
            : "Embedded";
    s_drawDiagRow(pGfx, pL, 7, "BOARD", pBoard, VMXDECK_COL_TEXT_DIM);
}

/** @brief Page 3: the bootloader, the image's state and the last reset. */
static void
s_drawDiagPageBoot
(
    vmxDeckGfx_t              *pGfx,
    const vmxDeckUiLayout_t   *pL,
    const vmxDeckClientDiag_t *pDiag
)
{
    char       buf[32];
    const bool bManaged = (pDiag->bootloaderVersion != 0U);

    if (bManaged)
    {
        (void)snprintf(
            buf, sizeof(buf), "v%lu.%lu.%lu",
            (unsigned long)(pDiag->bootloaderVersion >> 24U),
            (unsigned long)((pDiag->bootloaderVersion >> 16U) & 0xFFU),
            (unsigned long)(pDiag->bootloaderVersion & 0xFFFFU)
        );
    }
    else
    {
        (void)snprintf(buf, sizeof(buf), "none");
    }
    s_drawDiagRow(
        pGfx, pL, 0, "BOOTLOADER", buf,
        bManaged ? VMXDECK_COL_GREEN : VMXDECK_COL_TEXT_DIM
    );

    const char *pImage = "standalone";
    if (bManaged)
    {
        pImage = pDiag->bImageConfirmed ? "confirmed" : "on trial";
    }
    s_drawDiagRow(
        pGfx, pL, 1, "IMAGE", pImage,
        (!bManaged || pDiag->bImageConfirmed) ? VMXDECK_COL_TEXT
                                              : VMXDECK_COL_AMBER
    );

    s_drawDiagRow(
        pGfx, pL, 2, "LAST RESET",
        (pDiag->pResetCause != NULL) ? pDiag->pResetCause : "unknown",
        VMXDECK_COL_TEXT
    );

    s_drawDiagBytes(
        pGfx, pL, 3, "HEALTH STACK HWM", pDiag->rtosHealthStackLeftBytes,
        VMXDECK_COL_TEXT
    );
}

/** @brief A share in percent, with one decimal, 5 characters wide. */
static void
s_formatShare
(
    char    *pBuf,
    size_t   size,
    uint16_t permille
)
{
    (void)snprintf(pBuf, size, "%3u.%u", permille / 10U, permille % 10U);
}

/**
 * @brief Page 4: who has the processor, on average over 4 seconds and over a minute, and the
 *        stack that each task has left. The bar is the short average, its tick the long one.
 */
static void
s_drawDiagPageCpu
(
    vmxDeckGfx_t              *pGfx,
    const vmxDeckUiLayout_t   *pL,
    const vmxDeckClientDiag_t *pDiag
)
{
    enum
    {
        ROWS     = 6,
        X_NAME   = 20,
        X_SHORT  = 92,
        X_LONG   = 134,
        X_BAR    = 176,
        STACK_W  = 7 * UI_GLYPH_ADV,
        ROW_H    = 21,
        BAR_H    = 7,
        HEAD_LEN = 8,
    };
    char            buf[32];
    vmxDeckCpuRow_t rows[ROWS];
    vmxDeckCpuRow_t load  = {0};
    const size_t    count = vmxDeckCpuStatsRows(pDiag->pCpu, rows, ROWS, &load);
    const int32_t   top   = pL->bodyY + 12;
    const int32_t   xStack = pL->width - 24 - STACK_W;
    const int32_t   barW   = xStack - X_BAR - 8;

    if (count == 0U)
    {
        s_drawDiagRow(
            pGfx, pL, 0, "CPU LOAD", "not measured", VMXDECK_COL_TEXT_DIM
        );
        return;
    }
    vmxDeckGfxDrawText(
        pGfx, X_NAME, top, "CPU %", HEAD_LEN, VMXDECK_COL_TEXT_DIM, 1U
    );
    vmxDeckGfxDrawText(
        pGfx, X_SHORT, top, "  4 s", HEAD_LEN, VMXDECK_COL_TEXT_DIM, 1U
    );
    vmxDeckGfxDrawText(
        pGfx, X_LONG, top, "1 min", HEAD_LEN, VMXDECK_COL_TEXT_DIM, 1U
    );
    vmxDeckGfxDrawText(
        pGfx, xStack, top, "STACK B", HEAD_LEN, VMXDECK_COL_TEXT_DIM, 1U
    );
    for (size_t i = 0U; i <= count; ++i)
    {
        /* The sum comes last, at the bottom of the page. */
        const bool             bSum = (i == count);
        const vmxDeckCpuRow_t *pRow = bSum ? &load : &rows[i];
        const int32_t  y = top + (ROW_H * (bSum ? ROWS + 1 : (int32_t)i + 1));
        const uint16_t color = bSum ? VMXDECK_COL_GREEN : VMXDECK_COL_CYAN;
        vmxDeckGfxDrawText(
            pGfx, X_NAME, y, bSum ? "CPU LOAD" : pRow->pName, 11U,
            VMXDECK_COL_TEXT, 1U
        );
        s_formatShare(buf, sizeof buf, pRow->shortPermille);
        vmxDeckGfxDrawText(pGfx, X_SHORT, y, buf, 5U, color, 1U);
        s_formatShare(buf, sizeof buf, pRow->longPermille);
        vmxDeckGfxDrawText(pGfx, X_LONG, y, buf, 5U, VMXDECK_COL_TEXT, 1U);
        if (barW > 0)
        {
            vmxDeckGfxFillRect(pGfx, X_BAR, y, barW, BAR_H, VMXDECK_COL_BORDER);
            vmxDeckGfxFillRect(
                pGfx, X_BAR, y, (barW * (int32_t)pRow->shortPermille) / 1000,
                BAR_H, color
            );
            vmxDeckGfxFillRect(
                pGfx,
                X_BAR + (((barW - 1) * (int32_t)pRow->longPermille) / 1000), y,
                1, BAR_H, VMXDECK_COL_TEXT
            );
        }
        if (!bSum && (pRow->stackLeftBytes > 0U))
        {
            (void)snprintf(
                buf, sizeof buf, "%7lu", (unsigned long)pRow->stackLeftBytes
            );
        }
        else
        {
            buf[0] = '\0'; /* "other", and the sum */
        }
        vmxDeckGfxDrawText(pGfx, xStack, y, buf, 7U, VMXDECK_COL_TEXT_DIM, 1U);
    }
}

/** @brief Page 5: how quick the deck feels, and what the chip does while nobody needs it. */
static void
s_drawDiagPagePerf
(
    vmxDeckGfx_t              *pGfx,
    const vmxDeckUiLayout_t   *pL,
    const vmxDeckClientDiag_t *pDiag
)
{
    static const char *const   kUnknown = "-";
    char                       buf[40];
    const vmxDeckPerfSummary_t perf = vmxDeckPerfGet(pDiag->pPerf);
    vmxDeckCpuRow_t            busy = {0};
    const bool bCpu = pDiag->pCpu != NULL && pDiag->pCpu->samples > 0U;
    (void)vmxDeckCpuStatsRows(pDiag->pCpu, NULL, 0U, &busy);

    (void)snprintf(
        buf, sizeof buf, "%u ms (max %u)", (unsigned)perf.knobMs,
        (unsigned)perf.slowestKnobMs
    );
    s_drawDiagRow(
        pGfx, pL, 0, "KNOB TO SCREEN", perf.bKnob ? buf : kUnknown,
        VMXDECK_COL_GREEN
    );
    (void)snprintf(
        buf, sizeof buf, "%u ms since start", (unsigned)perf.worstKnobMs
    );
    s_drawDiagRow(
        pGfx, pL, 1, "SLOWEST KNOB", perf.bKnob ? buf : kUnknown,
        VMXDECK_COL_TEXT
    );
    (void)snprintf(
        buf, sizeof buf, "%u ms (max %u)", (unsigned)perf.frameMs,
        (unsigned)perf.slowestFrameMs
    );
    s_drawDiagRow(
        pGfx, pL, 2, "MIXER FRAME", perf.bFrames ? buf : kUnknown,
        VMXDECK_COL_CYAN
    );
    (void)snprintf(
        buf, sizeof buf, "%u.%u, last %u s", perf.framesPer10s / 10U,
        perf.framesPer10s % 10U, VMXDECK_PERF_SECONDS
    );
    s_drawDiagRow(
        pGfx, pL, 3, "MIXER FRAMES / s", perf.bFrames ? buf : kUnknown,
        VMXDECK_COL_CYAN
    );

    /* The tasks' shares are taken one after the other: together they may pass 100 %. */
    const uint16_t idleNow = busy.shortPermille < 1000U
                                 ? (uint16_t)(1000U - busy.shortPermille)
                                 : 0U;
    const uint16_t idleMinute =
        busy.longPermille < 1000U ? (uint16_t)(1000U - busy.longPermille) : 0U;
    (void)snprintf(
        buf, sizeof buf, "%u.%u%%, 1 min %u.%u%%", idleNow / 10U, idleNow % 10U,
        idleMinute / 10U, idleMinute % 10U
    );
    s_drawDiagRow(
        pGfx, pL, 4, "CPU IDLE", bCpu ? buf : kUnknown, VMXDECK_COL_TEXT
    );
    (void)snprintf(
        buf, sizeof buf, "%u.%u%%", perf.asleepPermille / 10U,
        perf.asleepPermille % 10U
    );
    s_drawDiagRow(
        pGfx, pL, 5, "CORE ASLEEP", perf.bAsleep ? buf : kUnknown,
        VMXDECK_COL_TEXT
    );
    (void)snprintf(
        buf, sizeof buf, "%lu", (unsigned long)perf.wakeUpsPerSecond
    );
    s_drawDiagRow(
        pGfx, pL, 6, "WAKE-UPS / s", perf.bIdle ? buf : kUnknown,
        VMXDECK_COL_TEXT
    );
    (void)snprintf(buf, sizeof buf, "%lu us", (unsigned long)perf.sleepUs);
    s_drawDiagRow(
        pGfx, pL, 7, "TIME PER SLEEP", perf.bAsleep ? buf : kUnknown,
        VMXDECK_COL_TEXT_DIM
    );
}

static void
s_drawModeDiagnostics
(
    vmxDeckGfx_t               *pGfx,
    const vmxDeckUiLayout_t    *pL,
    const vmxDeckClientApp_t   *pApp,
    const vmxDeckClientState_t *pState,
    const vmxDeckClientDiag_t  *pDiag
)
{
    const int32_t cardY = pL->bodyY + 4;
    const int32_t cardH = pL->bodyH - 10;
    vmxDeckGfxFillRoundRect(
        pGfx, 10, cardY, pL->width - 20, cardH, VMXDECK_COL_CARD
    );
    vmxDeckGfxDrawRect(
        pGfx, 10, cardY, pL->width - 20, cardH, VMXDECK_COL_BORDER
    );
    s_drawDiagScrollBar(pGfx, pL, cardY, cardH, pApp->diagScroll);

    if (pApp->diagScroll == 0U)
    {
        s_drawDiagPageLink(pGfx, pL, pDiag);
    }
    else if (pApp->diagScroll == 1U)
    {
        s_drawDiagPageSystem(pGfx, pL, pState, pDiag);
    }
    else if (pApp->diagScroll == 2U)
    {
        s_drawDiagPageBoot(pGfx, pL, pDiag);
    }
    else if (pApp->diagScroll == 3U)
    {
        s_drawDiagPageCpu(pGfx, pL, pDiag);
    }
    else
    {
        s_drawDiagPagePerf(pGfx, pL, pDiag);
    }
}

static void
s_renderStripContents
(
    vmxDeckGfx_t               *pGfx,
    const vmxDeckUiLayout_t    *pL,
    const vmxDeckClientApp_t   *pApp,
    const vmxDeckClientState_t *pState,
    const vmxDeckClientDiag_t  *pDiag
)
{
    if (pApp->bDisplaySleeping)
    {
        vmxDeckGfxClear(pGfx, VMXDECK_COL_BLACK);
        return;
    }

    vmxDeckGfxClear(pGfx, VMXDECK_COL_BG);

    /* Draw only the bands this strip overlaps; drawing is strip-clipped. */
    const int32_t stripTop    = (int32_t)pGfx->stripY;
    const int32_t stripBottom = stripTop + (int32_t)pGfx->stripH;
    if (stripTop < UI_HEADER_H)
    {
        s_drawHeader(pGfx, pL, pApp, pDiag);
    }
    if (stripBottom > pL->footerY)
    {
        s_drawFooter(pGfx, pL, pApp->mode);
    }
    if ((stripTop >= pL->footerY) || (stripBottom <= pL->bodyY))
    {
        return;
    }

    bool bReady = (pDiag != NULL) && (pDiag->linkState == VMXDECK_LINK_READY);
    if (!bReady && (pApp->mode != VMXDECK_APP_MODE_SETTINGS) &&
        (pApp->mode != VMXDECK_APP_MODE_DIAGNOSTICS))
    {
        s_drawWaitingOverlay(pGfx, pL, pDiag);
        return;
    }

    switch (pApp->mode)
    {
        case VMXDECK_APP_MODE_MIXER_LIST:
            s_drawModeMixerList(pGfx, pL, pApp, pState);
            break;
        case VMXDECK_APP_MODE_FOCUS_VU:
            s_drawModeFocusVu(pGfx, pL, pState);
            break;
        case VMXDECK_APP_MODE_FADER_BANK:
            s_drawModeFaderBank(pGfx, pL, pApp, pState);
            break;
        case VMXDECK_APP_MODE_SETTINGS:
            s_drawModeSettings(pGfx, pL, pApp);
            break;
        case VMXDECK_APP_MODE_DIAGNOSTICS:
            s_drawModeDiagnostics(pGfx, pL, pApp, pState, pDiag);
            break;
        default: break;
    }
}
