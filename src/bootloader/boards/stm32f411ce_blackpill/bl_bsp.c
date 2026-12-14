/**
 * @file bl_bsp.c
 * @ingroup vmxdeck_bootloader_board
 * @brief The VMX Deck's wiring on the STM32F411CE Black Pill, the same as
 *        the app's (src/client/boards/stm32f411ce_blackpill/board_config.c).
 */

/* ==== Application Includes ================================================ */
#include <vmxdeck/bootloader_board/bl_board.h>
#include <vmxdeck/bootloader_board/bl_bsp.h>

/* ==== Standard Library Includes =========================================== */
#include <stddef.h>

/* ==== Private Variables =================================================== */

/** @brief The GMT020-02 ST7789VW, landscape and turned over: backlight
 *         PA1, CS PA2, DC PA3, RST PA4, SPI1 SCK PA5 / MOSI PA7 (AF5) at
 *         PCLK2 / 4, TX on DMA2 stream 3 channel 3. */
static const embrLiteLcd_t kLcd = {
    .pSpi        = SPI1,
    .spiBaudRate = 1U,
    .sck         = {EMBR_LITE_PORT_A, 5U},
    .mosi        = {EMBR_LITE_PORT_A, 7U},
    .af          = 5U,
    .cs          = {EMBR_LITE_PORT_A, 2U},
    .dc          = {EMBR_LITE_PORT_A, 3U},
    .rst         = {EMBR_LITE_PORT_A, 4U},
    .backlight   = {EMBR_LITE_PORT_A, 1U},
    .pDmaStream  = DMA2_Stream3,
    .dmaChannel  = 3U,
    .madctl      = 0xA0U,
    .width       = 320U,
    .height      = 240U,
};

static const embrBootBsp_t kBsp = {
    .pLayout = NULL, /* set by vmxDeckBlBsp() */
    /* 25 MHz crystal: 96 MHz SYSCLK, 48 MHz USB and APB1. */
    .clock =
        {
            .pllM         = 25U,
            .pllN         = 192U,
            .pllP         = 2U,
            .pllQ         = 4U,
            .apb1Div      = 2U,
            .flashLatency = 3U,
            .sysclkHz     = 96000000UL,
        },
    /* The VOL knob's switch (encoder 2), active low. */
    .button = {.pin = {EMBR_LITE_PORT_B, 3U}, .bActiveLow = true},
    .usb =
        {
            .dm          = {EMBR_LITE_PORT_A, 11U},
            .dp          = {EMBR_LITE_PORT_A, 12U},
            .af          = 10U,
            .irqPriority = 6U,
        },
    .pLcd = &kLcd,
};

/* ==== Public Function Implementations ===================================== */

const embrBootBsp_t *
vmxDeckBlBsp
(
    void
)
{
    static embrBootBsp_t bsp;
    if (bsp.pLayout == NULL)
    {
        bsp         = kBsp;
        bsp.pLayout = vmxDeckBlBoardLayout();
    }
    return &bsp;
}
