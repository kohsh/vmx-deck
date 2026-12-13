/**
 * @file bl_display.c
 * @ingroup vmxdeck_bl_platform
 * @brief Text and a progress bar on the ST7789, drawn in 16-row bands.
 *
 * Each band is rendered into one buffer and sent by DMA; the next waits for
 * it. A 5x7 font, scaled up, covers what the bootloader says. Only the bands
 * whose content changed are sent again, so progress updates cost a band or
 * two, not the whole screen.
 */

/* ==== Application Includes ================================================ */
#include <vmxdeck/bl_platform/bl_display.h>
#include <vmxdeck/bl_platform/bl_os.h>

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_hal/gpio.h>
#include <vmxdeck/client_hal/spi.h>
#include <vmxdeck/drivers/st7789.h>

/* ==== Standard Library Includes =========================================== */
#include <stddef.h>
#include <string.h>

/* ==== Private Macros ====================================================== */

#define SCREEN_W 320U
#define SCREEN_H 240U
/** @brief Rows per band (divides SCREEN_H). */
#define BAND_H 16U

#define GLYPH_W 5U
#define GLYPH_H 7U

#define COLOR_BG     0x0000U /* black */
#define COLOR_TITLE  0x07FFU /* cyan */
#define COLOR_TEXT   0xFFFFU /* white */
#define COLOR_DIM    0x8410U /* grey */
#define COLOR_NOTICE 0xFD20U /* amber */
#define COLOR_ALERT  0xF800U /* red */
#define COLOR_BAR    0x07E0U /* green */

/* Layout: the top of each item and its scale. */
#define TITLE_Y      20U
#define TITLE_SCALE  3U
#define LINE1_Y      70U
#define LINE2_Y      98U
#define TEXT_SCALE   2U
#define BAR_X        20U
#define BAR_Y        136U
#define BAR_W        280U
#define BAR_H        24U
#define PERCENT_Y    168U
#define NOTICE_Y     196U
#define FOOTER_Y     226U
#define FOOTER_SCALE 1U

/* ==== Private Types ======================================================= */

/** @brief One line of text on the screen. */
typedef struct textItem
{
    const char *pText;
    uint16_t    y;
    uint16_t    scale;
    uint16_t    color;
} textItem_t;

/* ==== Private Variables =================================================== */

/* 5x7 glyphs, one byte per column, bit 0 at the top. */
static const char kGlyphChars[] =
    " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ.:-%/()";
static const uint8_t kGlyphs[][GLYPH_W] = {
    {0x00U, 0x00U, 0x00U, 0x00U, 0x00U}, /* space */
    {0x3EU, 0x51U, 0x49U, 0x45U, 0x3EU}, /* 0 */
    {0x00U, 0x42U, 0x7FU, 0x40U, 0x00U}, /* 1 */
    {0x42U, 0x61U, 0x51U, 0x49U, 0x46U}, /* 2 */
    {0x21U, 0x41U, 0x45U, 0x4BU, 0x31U}, /* 3 */
    {0x18U, 0x14U, 0x12U, 0x7FU, 0x10U}, /* 4 */
    {0x27U, 0x45U, 0x45U, 0x45U, 0x39U}, /* 5 */
    {0x3CU, 0x4AU, 0x49U, 0x49U, 0x30U}, /* 6 */
    {0x01U, 0x71U, 0x09U, 0x05U, 0x03U}, /* 7 */
    {0x36U, 0x49U, 0x49U, 0x49U, 0x36U}, /* 8 */
    {0x06U, 0x49U, 0x49U, 0x29U, 0x1EU}, /* 9 */
    {0x7EU, 0x09U, 0x09U, 0x09U, 0x7EU}, /* A */
    {0x7FU, 0x49U, 0x49U, 0x49U, 0x36U}, /* B */
    {0x3EU, 0x41U, 0x41U, 0x41U, 0x22U}, /* C */
    {0x7FU, 0x41U, 0x41U, 0x22U, 0x1CU}, /* D */
    {0x7FU, 0x49U, 0x49U, 0x49U, 0x41U}, /* E */
    {0x7FU, 0x09U, 0x09U, 0x09U, 0x01U}, /* F */
    {0x3EU, 0x41U, 0x49U, 0x49U, 0x7AU}, /* G */
    {0x7FU, 0x08U, 0x08U, 0x08U, 0x7FU}, /* H */
    {0x00U, 0x41U, 0x7FU, 0x41U, 0x00U}, /* I */
    {0x20U, 0x40U, 0x41U, 0x3FU, 0x01U}, /* J */
    {0x7FU, 0x08U, 0x14U, 0x22U, 0x41U}, /* K */
    {0x7FU, 0x40U, 0x40U, 0x40U, 0x40U}, /* L */
    {0x7FU, 0x02U, 0x0CU, 0x02U, 0x7FU}, /* M */
    {0x7FU, 0x04U, 0x08U, 0x10U, 0x7FU}, /* N */
    {0x3EU, 0x41U, 0x41U, 0x41U, 0x3EU}, /* O */
    {0x7FU, 0x09U, 0x09U, 0x09U, 0x06U}, /* P */
    {0x3EU, 0x41U, 0x51U, 0x21U, 0x5EU}, /* Q */
    {0x7FU, 0x09U, 0x19U, 0x29U, 0x46U}, /* R */
    {0x46U, 0x49U, 0x49U, 0x49U, 0x31U}, /* S */
    {0x01U, 0x01U, 0x7FU, 0x01U, 0x01U}, /* T */
    {0x3FU, 0x40U, 0x40U, 0x40U, 0x3FU}, /* U */
    {0x1FU, 0x20U, 0x40U, 0x20U, 0x1FU}, /* V */
    {0x3FU, 0x40U, 0x38U, 0x40U, 0x3FU}, /* W */
    {0x63U, 0x14U, 0x08U, 0x14U, 0x63U}, /* X */
    {0x03U, 0x04U, 0x78U, 0x04U, 0x03U}, /* Y */
    {0x61U, 0x51U, 0x49U, 0x45U, 0x43U}, /* Z */
    {0x00U, 0x60U, 0x60U, 0x00U, 0x00U}, /* dot */
    {0x00U, 0x36U, 0x36U, 0x00U, 0x00U}, /* colon */
    {0x08U, 0x08U, 0x08U, 0x08U, 0x08U}, /* minus */
    {0x23U, 0x13U, 0x08U, 0x64U, 0x62U}, /* percent */
    {0x20U, 0x10U, 0x08U, 0x04U, 0x02U}, /* slash */
    {0x00U, 0x1CU, 0x22U, 0x41U, 0x00U}, /* lparen */
    {0x00U, 0x41U, 0x22U, 0x1CU, 0x00U}, /* rparen */
};

/* The deck's wiring (client board_config.c): backlight PA1, LCD
 * CS PA2, DC PA3, RST PA4, SPI1 SCK PA5 / MOSI PA7, TX DMA2 stream 3. */
/* Full brightness without PWM: the bootloader doesn't dim, and the timer
 * and PWM drivers would cost it about 2 KB. */
static const vmxDeckHalGpioConfig_t kBacklight = {
    .port         = VMXDECK_GPIO_PORT_A,
    .pin          = 1U,
    .mode         = VMXDECK_GPIO_MODE_OUTPUT_PP,
    .pull         = VMXDECK_GPIO_PULL_NONE,
    .speed        = VMXDECK_GPIO_SPEED_LOW,
    .bInitialHigh = false,
};

static const vmxDeckHalGpioConfig_t kLcdCs = {
    .port         = VMXDECK_GPIO_PORT_A,
    .pin          = 2U,
    .mode         = VMXDECK_GPIO_MODE_OUTPUT_PP,
    .pull         = VMXDECK_GPIO_PULL_NONE,
    .speed        = VMXDECK_GPIO_SPEED_HIGH,
    .bInitialHigh = true,
};

static const vmxDeckHalGpioConfig_t kLcdDc = {
    .port         = VMXDECK_GPIO_PORT_A,
    .pin          = 3U,
    .mode         = VMXDECK_GPIO_MODE_OUTPUT_PP,
    .pull         = VMXDECK_GPIO_PULL_NONE,
    .speed        = VMXDECK_GPIO_SPEED_HIGH,
    .bInitialHigh = true,
};

static const vmxDeckHalGpioConfig_t kLcdRst = {
    .port         = VMXDECK_GPIO_PORT_A,
    .pin          = 4U,
    .mode         = VMXDECK_GPIO_MODE_OUTPUT_PP,
    .pull         = VMXDECK_GPIO_PULL_NONE,
    .speed        = VMXDECK_GPIO_SPEED_HIGH,
    .bInitialHigh = true,
};

static const vmxDeckHalSpiConfig_t kLcdSpi = {
    .spi       = VMXDECK_SPI_1,
    .prescaler = VMXDECK_SPI_PRESCALER_4,
    .pinSck =
        {
            .port      = VMXDECK_GPIO_PORT_A,
            .pin       = 5U,
            .pull      = VMXDECK_GPIO_PULL_NONE,
            .speed     = VMXDECK_GPIO_SPEED_VERY_HIGH,
            .alternate = 5U,
        },
    .pinMosi =
        {
            .port      = VMXDECK_GPIO_PORT_A,
            .pin       = 7U,
            .pull      = VMXDECK_GPIO_PULL_NONE,
            .speed     = VMXDECK_GPIO_SPEED_VERY_HIGH,
            .alternate = 5U,
        },
    .dmaTx =
        {
            .bEnabled   = true,
            .controller = 2U,
            .stream     = 3U,
            .channel    = 3U,
            .irqPrio    = 7U,
        },
    .txCpltCb   = NULL,
    .pTxCpltCtx = NULL,
};

static vmxDeckHalGpioObj_t s_backlight;
static vmxDeckSt7789Dev_t  s_lcd;
static bool                s_bReady = false;
static bool                s_bDrawn = false;
static vmxDeckBlScreen_t   s_shown;
static uint16_t            s_band[SCREEN_W * BAND_H];

/* ==== Interrupt Handlers ================================================== */

void DMA2_Stream3_IRQHandler(void);
void SPI1_IRQHandler(void);

void
DMA2_Stream3_IRQHandler
(
    void
)
{
    if (s_bReady)
    {
        vmxDeckSt7789DmaTxIrqHandler(&s_lcd);
    }
}

void
SPI1_IRQHandler
(
    void
)
{
    if (s_bReady)
    {
        vmxDeckSt7789SpiIrqHandler(&s_lcd);
    }
}

/* ==== Private Functions =================================================== */

static const uint8_t *
glyphFor
(
    char ch
)
{
    for (size_t i = 0U; kGlyphChars[i] != '\0'; i++)
    {
        if (kGlyphChars[i] == ch)
        {
            return kGlyphs[i];
        }
    }
    return kGlyphs[0]; /* a space */
}

static uint16_t
textHeight
(
    const textItem_t *pItem
)
{
    return (uint16_t)(GLYPH_H * pItem->scale);
}

/** @brief Fills the part of a rectangle that falls in the band at @p bandY. */
static void
fillRect
(
    uint16_t bandY,
    uint16_t x,
    uint16_t y,
    uint16_t w,
    uint16_t h,
    uint16_t color
)
{
    const uint16_t top    = (y > bandY) ? y : bandY;
    const uint16_t bottom = ((y + h) < (bandY + BAND_H))
                                ? (uint16_t)(y + h)
                                : (uint16_t)(bandY + BAND_H);
    const uint16_t right =
        ((x + w) < SCREEN_W) ? (uint16_t)(x + w) : (uint16_t)SCREEN_W;
    for (uint16_t row = top; row < bottom; row++)
    {
        uint16_t *pRow = &s_band[(size_t)(row - bandY) * SCREEN_W];
        for (uint16_t col = x; col < right; col++)
        {
            pRow[col] = color;
        }
    }
}

/** @brief Draws the part of a centred text line that falls in the band. */
static void
drawText
(
    uint16_t          bandY,
    const textItem_t *pItem
)
{
    if ((pItem->pText == NULL) || ((pItem->y + textHeight(pItem)) <= bandY) ||
        (pItem->y >= (bandY + BAND_H)))
    {
        return;
    }
    const uint16_t advance = (uint16_t)((GLYPH_W + 1U) * pItem->scale);
    const size_t   len     = strlen(pItem->pText);
    const uint32_t width   = (uint32_t)len * advance;
    uint16_t x = (width < SCREEN_W) ? (uint16_t)((SCREEN_W - width) / 2U) : 0U;
    for (size_t i = 0U; (i < len) && ((x + advance) <= SCREEN_W); i++)
    {
        const uint8_t *pGlyph = glyphFor(pItem->pText[i]);
        for (uint16_t col = 0U; col < GLYPH_W; col++)
        {
            for (uint16_t row = 0U; row < GLYPH_H; row++)
            {
                if ((pGlyph[col] & (1U << row)) != 0U)
                {
                    fillRect(
                        bandY, (uint16_t)(x + (col * pItem->scale)),
                        (uint16_t)(pItem->y + (row * pItem->scale)),
                        pItem->scale, pItem->scale, pItem->color
                    );
                }
            }
        }
        x = (uint16_t)(x + advance);
    }
}

/** @brief "NN%" for @p percent (0-100) in @p pOut (5 bytes). */
static void
formatPercent
(
    int8_t percent,
    char  *pOut
)
{
    size_t n = 0U;
    if (percent >= 100)
    {
        pOut[n++] = '1';
    }
    if (percent >= 10)
    {
        pOut[n++] = (char)('0' + ((percent / 10) % 10));
    }
    pOut[n++] = (char)('0' + (percent % 10));
    pOut[n++] = '%';
    pOut[n]   = '\0';
}

static void
renderBand
(
    uint16_t                 bandY,
    const vmxDeckBlScreen_t *pScreen
)
{
    for (size_t i = 0U; i < (SCREEN_W * BAND_H); i++)
    {
        s_band[i] = COLOR_BG;
    }
    char percentText[5] = "";
    if (pScreen->percent >= 0)
    {
        formatPercent(pScreen->percent, percentText);
        const uint16_t fill =
            (uint16_t)(((uint32_t)(BAR_W - 4U) * (uint32_t)pScreen->percent) /
                       100U);
        fillRect(bandY, BAR_X, BAR_Y, BAR_W, BAR_H, COLOR_DIM);
        fillRect(
            bandY, BAR_X + 2U, BAR_Y + 2U, BAR_W - 4U, BAR_H - 4U, COLOR_BG
        );
        fillRect(bandY, BAR_X + 2U, BAR_Y + 2U, fill, BAR_H - 4U, COLOR_BAR);
    }
    const textItem_t items[] = {
        {pScreen->pTitle, TITLE_Y, TITLE_SCALE, COLOR_TITLE},
        {pScreen->pLine1, LINE1_Y, TEXT_SCALE, COLOR_TEXT},
        {pScreen->pLine2, LINE2_Y, TEXT_SCALE, COLOR_TEXT},
        {(pScreen->percent >= 0) ? percentText : NULL, PERCENT_Y, TEXT_SCALE,
         COLOR_TEXT},
        {pScreen->pNotice, NOTICE_Y, TEXT_SCALE,
         pScreen->bAlert ? COLOR_ALERT : COLOR_NOTICE},
        {pScreen->pFooter, FOOTER_Y, FOOTER_SCALE, COLOR_DIM},
    };
    for (size_t i = 0U; i < (sizeof items / sizeof items[0]); i++)
    {
        drawText(bandY, &items[i]);
    }
}

/** @brief True if the band at @p bandY spans [y, y + h). */
static bool
bandHits
(
    uint16_t bandY,
    uint16_t y,
    uint16_t h
)
{
    return (y < (bandY + BAND_H)) && ((y + h) > bandY);
}

/** @brief True if the band at @p bandY shows something that changed. */
static bool
bandChanged
(
    uint16_t                 bandY,
    const vmxDeckBlScreen_t *pScreen
)
{
    if (!s_bDrawn)
    {
        return true;
    }
    const vmxDeckBlScreen_t *pOld  = &s_shown;
    const uint16_t           textH = (uint16_t)(GLYPH_H * TEXT_SCALE);
    return ((pOld->pTitle != pScreen->pTitle) &&
            bandHits(bandY, TITLE_Y, (uint16_t)(GLYPH_H * TITLE_SCALE))) ||
           ((pOld->pLine1 != pScreen->pLine1) &&
            bandHits(bandY, LINE1_Y, textH)) ||
           ((pOld->pLine2 != pScreen->pLine2) &&
            bandHits(bandY, LINE2_Y, textH)) ||
           ((pOld->percent != pScreen->percent) &&
            bandHits(bandY, BAR_Y, (uint16_t)(PERCENT_Y + textH - BAR_Y))) ||
           (((pOld->pNotice != pScreen->pNotice) ||
             (pOld->bAlert != pScreen->bAlert)) &&
            bandHits(bandY, NOTICE_Y, textH)) ||
           ((pOld->pFooter != pScreen->pFooter) &&
            bandHits(bandY, FOOTER_Y, (uint16_t)(GLYPH_H * FOOTER_SCALE)));
}

/* ==== Public Function Implementations ===================================== */

bool
vmxDeckBlDisplayInit
(
    void
)
{
    const vmxDeckSt7789Config_t lcd = {
        .pSpiCfg     = &kLcdSpi,
        .pCsCfg      = &kLcdCs,
        .pDcCfg      = &kLcdDc,
        .pRstCfg     = &kLcdRst,
        .os          = vmxDeckBlOs(),
        .orientation = VMXDECK_DISPLAY_ORIENTATION_LANDSCAPE_INVERTED,
        .pixelFormat = VMXDECK_DISPLAY_PIXEL_FORMAT_RGB565,
    };
    s_bReady = vmxDeckHalGpioCreate(&s_backlight, &kBacklight) &&
               vmxDeckSt7789Init(&s_lcd, &lcd);
    if (s_bReady)
    {
        vmxDeckHalGpioWrite(&s_backlight.iface, true);
    }
    return s_bReady;
}

void
vmxDeckBlDisplayDraw
(
    const vmxDeckBlScreen_t *pScreen
)
{
    if (!s_bReady || (pScreen == NULL))
    {
        return;
    }
    for (uint16_t bandY = 0U; bandY < SCREEN_H;
         bandY          = (uint16_t)(bandY + BAND_H))
    {
        if (!bandChanged(bandY, pScreen))
        {
            continue;
        }
        vmxDeckSt7789WaitIdle(&s_lcd); /* the buffer is free again */
        renderBand(bandY, pScreen);
        vmxDeckSt7789FlushRect(
            &s_lcd, 0U, bandY, SCREEN_W - 1U, (uint16_t)(bandY + BAND_H - 1U),
            s_band
        );
    }
    s_shown  = *pScreen;
    s_bDrawn = true;
}

void
vmxDeckBlDisplayStop
(
    void
)
{
    if (s_bReady)
    {
        vmxDeckSt7789WaitIdle(&s_lcd);
        vmxDeckHalGpioWrite(&s_backlight.iface, false);
    }
}
