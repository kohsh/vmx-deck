/**
 * @file lcd.c
 * @ingroup embr_boot_port_stm32f4
 * @brief The ST7789 on SPI (RM0383 §20) with a DMA stream for pixels
 *        (RM0383 §9), configured from #embrBootLcd_t.
 */

/* ==== Application Includes ================================================ */
#include "lcd.h"
#include "pin.h"
#include <embr/boot/port/stm32f4/clock.h>

/* ==== Standard Library Includes =========================================== */
#include <stddef.h>

/* ==== Private Macros ====================================================== */

#define LCD_CMD_SWRESET 0x01U
#define LCD_CMD_SLPOUT  0x11U
#define LCD_CMD_NORON   0x13U
#define LCD_CMD_INVON   0x21U
#define LCD_CMD_DISPON  0x29U
#define LCD_CMD_CASET   0x2AU
#define LCD_CMD_RASET   0x2BU
#define LCD_CMD_RAMWR   0x2CU
#define LCD_CMD_MADCTL  0x36U
#define LCD_CMD_COLMOD  0x3AU

/** @brief COLMOD: 16 bits per pixel. */
#define LCD_COLMOD_RGB565 0x55U

/** @brief The DMA stream registers' offset in their controller, and size. */
#define LCD_DMA_STREAM_FIRST 0x10UL
#define LCD_DMA_STREAM_SIZE  0x18UL
/** @brief All of a stream's flags (TCIF, HTIF, TEIF, DMEIF, FEIF). */
#define LCD_DMA_ALL_FLAGS 0x3DUL
/** @brief Its TCIF. */
#define LCD_DMA_TCIF 0x20UL

/** @brief Polls before giving up on a transfer (well over a band's time). */
#define LCD_POLLS 2000000UL

/* ==== Private Variables =================================================== */

static const embrBootLcd_t *s_pLcd  = NULL;
static bool                 s_bBusy = false;

/* ==== Private Function Implementations ==================================== */

/** @brief Turns on the clock of the board's SPI. */
static void
lcdSpiClockOn
(
    const SPI_TypeDef *pSpi
)
{
    if (pSpi == SPI1)
    {
        RCC->APB2ENR |= RCC_APB2ENR_SPI1EN;
    }
    else if (pSpi == SPI2)
    {
        RCC->APB1ENR |= RCC_APB1ENR_SPI2EN;
    }
    else if (pSpi == SPI3)
    {
        RCC->APB1ENR |= RCC_APB1ENR_SPI3EN;
    }
#if defined(SPI4)
    else if (pSpi == SPI4)
    {
        RCC->APB2ENR |= RCC_APB2ENR_SPI4EN;
    }
#endif
#if defined(SPI5)
    else if (pSpi == SPI5)
    {
        RCC->APB2ENR |= RCC_APB2ENR_SPI5EN;
    }
#endif
    else
    {
        /* Not an SPI of this chip: the BSP is wrong; nothing will draw. */
    }
}

/** @brief The stream's number in its controller, 0-7. */
static uint32_t
lcdStreamIndex
(
    void
)
{
    return (((uint32_t)s_pLcd->pDmaStream & 0x3FFUL) - LCD_DMA_STREAM_FIRST) /
           LCD_DMA_STREAM_SIZE;
}

/** @brief The stream's controller. */
static DMA_TypeDef *
lcdDma
(
    void
)
{
    return (DMA_TypeDef *)((uint32_t)s_pLcd->pDmaStream & ~0x3FFUL);
}

/** @brief The stream's flags' shift in LISR/HISR. */
static uint32_t
lcdFlagShift
(
    void
)
{
    static const uint8_t kShift[4] = {0U, 6U, 16U, 22U};
    return kShift[lcdStreamIndex() & 3U];
}

/** @brief Sends bytes the slow way, then waits for the SPI to finish. */
static void
lcdSendPolled
(
    const uint8_t *pData,
    uint32_t       len
)
{
    SPI_TypeDef *pSpi = s_pLcd->pSpi;
    for (uint32_t i = 0U; i < len; ++i)
    {
        while ((pSpi->SR & SPI_SR_TXE) == 0U)
        {
        }
        *(volatile uint8_t *)&pSpi->DR = pData[i];
    }
    while ((pSpi->SR & SPI_SR_TXE) == 0U)
    {
    }
    while ((pSpi->SR & SPI_SR_BSY) != 0U)
    {
    }
}

/** @brief A command byte, then @p len parameter bytes; leaves CS low. */
static void
lcdCommand
(
    uint8_t        cmd,
    const uint8_t *pParams,
    uint32_t       len
)
{
    embrBootPinWrite(s_pLcd->cs, false);
    embrBootPinWrite(s_pLcd->dc, false);
    lcdSendPolled(&cmd, 1U);
    embrBootPinWrite(s_pLcd->dc, true);
    lcdSendPolled(pParams, len);
}

/** @brief A command with its parameters, CS released after. */
static void
lcdCommandDone
(
    uint8_t        cmd,
    const uint8_t *pParams,
    uint32_t       len
)
{
    lcdCommand(cmd, pParams, len);
    embrBootPinWrite(s_pLcd->cs, true);
}

/** @brief CASET or RASET for [@p from, @p to]. */
static void
lcdRange
(
    uint8_t  cmd,
    uint16_t from,
    uint16_t to
)
{
    const uint8_t range[4] = {
        (uint8_t)(from >> 8U),
        (uint8_t)from,
        (uint8_t)(to >> 8U),
        (uint8_t)to,
    };
    lcdCommandDone(cmd, range, sizeof(range));
}

/* ==== Public Function Implementations ===================================== */

void
embrBootLcdInit
(
    const embrBootLcd_t *pLcd
)
{
    s_pLcd = pLcd;
    embrBootPinOutput(pLcd->backlight, false);
    embrBootPinOutput(pLcd->cs, true);
    embrBootPinOutput(pLcd->dc, true);
    embrBootPinOutput(pLcd->rst, true);
    embrBootPinAlternate(pLcd->sck, pLcd->af);
    embrBootPinAlternate(pLcd->mosi, pLcd->af);
    lcdSpiClockOn(pLcd->pSpi);
    RCC->AHB1ENR |=
        (lcdDma() == DMA1) ? RCC_AHB1ENR_DMA1EN : RCC_AHB1ENR_DMA2EN;
    (void)RCC->AHB1ENR;
    /* Master, mode 0, 8 bits, MSB first, software NSS. */
    pLcd->pSpi->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI |
                      ((uint32_t)pLcd->spiBaudRate << SPI_CR1_BR_Pos) |
                      SPI_CR1_SPE;

    embrBootPinWrite(pLcd->rst, false);
    embrBootPortClockDelayMs(20U);
    embrBootPinWrite(pLcd->rst, true);
    embrBootPortClockDelayMs(120U);
    lcdCommandDone(LCD_CMD_SWRESET, NULL, 0U);
    embrBootPortClockDelayMs(120U);
    lcdCommandDone(LCD_CMD_SLPOUT, NULL, 0U);
    embrBootPortClockDelayMs(120U);
    const uint8_t colmod = LCD_COLMOD_RGB565;
    lcdCommandDone(LCD_CMD_COLMOD, &colmod, 1U);
    lcdCommandDone(LCD_CMD_MADCTL, &pLcd->madctl, 1U);
    lcdCommandDone(LCD_CMD_INVON, NULL, 0U);
    lcdCommandDone(LCD_CMD_NORON, NULL, 0U);
    lcdCommandDone(LCD_CMD_DISPON, NULL, 0U);
    embrBootPortClockDelayMs(20U);
    embrBootPinWrite(pLcd->backlight, true);
}

void
embrBootLcdWrite
(
    uint16_t  x0,
    uint16_t  y0,
    uint16_t  x1,
    uint16_t  y1,
    uint16_t *pPixels,
    uint32_t  count
)
{
    embrBootLcdWait();
    for (uint32_t i = 0U; i < count; ++i)
    {
        pPixels[i] = (uint16_t)((pPixels[i] >> 8U) | (pPixels[i] << 8U));
    }
    lcdRange(LCD_CMD_CASET, x0, x1);
    lcdRange(LCD_CMD_RASET, y0, y1);
    lcdCommand(LCD_CMD_RAMWR, NULL, 0U); /* CS stays low for the pixels */

    DMA_Stream_TypeDef *pStream  = s_pLcd->pDmaStream;
    DMA_TypeDef        *pDma     = lcdDma();
    const uint32_t      clear    = LCD_DMA_ALL_FLAGS << lcdFlagShift();
    pStream->CR                 &= ~DMA_SxCR_EN;
    while ((pStream->CR & DMA_SxCR_EN) != 0U)
    {
    }
    if (lcdStreamIndex() < 4U)
    {
        pDma->LIFCR = clear;
    }
    else
    {
        pDma->HIFCR = clear;
    }
    pStream->PAR       = (uint32_t)&s_pLcd->pSpi->DR;
    pStream->M0AR      = (uint32_t)pPixels;
    pStream->NDTR      = count * 2U;
    pStream->FCR       = 0U; /* direct mode */
    pStream->CR        = ((uint32_t)s_pLcd->dmaChannel << DMA_SxCR_CHSEL_Pos) |
                         DMA_SxCR_MINC | DMA_SxCR_DIR_0;
    s_bBusy            = true;
    pStream->CR       |= DMA_SxCR_EN;
    s_pLcd->pSpi->CR2 |= SPI_CR2_TXDMAEN;
}

void
embrBootLcdWait
(
    void
)
{
    if (!s_bBusy)
    {
        return;
    }
    DMA_TypeDef   *pDma = lcdDma();
    const uint32_t tcif = LCD_DMA_TCIF << lcdFlagShift();
    for (uint32_t i = 0U; i < LCD_POLLS; ++i)
    {
        const uint32_t isr = (lcdStreamIndex() < 4U) ? pDma->LISR : pDma->HISR;
        if (((isr & tcif) != 0U) ||
            ((s_pLcd->pDmaStream->CR & DMA_SxCR_EN) == 0U))
        {
            break;
        }
    }
    SPI_TypeDef *pSpi = s_pLcd->pSpi;
    while ((pSpi->SR & SPI_SR_TXE) == 0U)
    {
    }
    while ((pSpi->SR & SPI_SR_BSY) != 0U)
    {
    }
    pSpi->CR2 &= ~SPI_CR2_TXDMAEN;
    embrBootPinWrite(s_pLcd->cs, true);
    s_bBusy = false;
}

void
embrBootLcdOff
(
    void
)
{
    if (s_pLcd != NULL)
    {
        embrBootLcdWait();
        embrBootPinWrite(s_pLcd->backlight, false);
    }
}
