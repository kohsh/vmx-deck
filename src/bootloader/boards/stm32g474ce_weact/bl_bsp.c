/**
 * @file bl_bsp.c
 * @ingroup vmxdeck_bootloader_board
 * @brief The VMX Deck's wiring on the WeAct STM32G474CE Core, the same as
 *        the app's (src/client/boards/stm32g474ce_weact/board_config.c).
 */

/* ==== Application Includes ================================================ */
#include <vmxdeck/bootloader_board/bl_board.h>
#include <vmxdeck/bootloader_board/bl_bsp.h>

/* ==== Standard Library Includes =========================================== */
#include <stddef.h>

/* ==== Private Variables =================================================== */

/** @brief The GMT020-02 ST7789VW, landscape and turned over: backlight
 *         PA1, CS PA2, DC PA3, RST PA4, SPI1 SCK PA5 / MOSI PA7 (AF5) at
 *         PCLK2 / 8, TX on DMA1 channel 1 (DMAMUX1 SPI1_TX). */
static const embrLiteLcd_t kLcd = {
    .pSpi        = SPI1,
    .spiBaudRate = 2U,
    .sck         = {EMBR_LITE_PORT_A, 5U},
    .mosi        = {EMBR_LITE_PORT_A, 7U},
    .af          = 5U,
    .cs          = {EMBR_LITE_PORT_A, 2U},
    .dc          = {EMBR_LITE_PORT_A, 3U},
    .rst         = {EMBR_LITE_PORT_A, 4U},
    .backlight   = {EMBR_LITE_PORT_A, 1U},
    .pDmaChannel = DMA1_Channel1,
    .dmamuxReqId = 11U, /* DMAMUX1 SPI1_TX request ID = 11 */
    .madctl      = 0xA0U,
    .width       = 320U,
    .height      = 240U,
};

static const embrBootBsp_t kBsp = {
    .pLayout = NULL, /* set by vmxDeckBlBsp() */
    /* 8 MHz crystal: 170 MHz SYSCLK, HSI48 + CRS for 48 MHz USB. */
    .clock =
        {
            .pllM         = 2U,
            .pllN         = 85U,
            .pllR         = 2U,
            .apb1Div      = 1U,
            .apb2Div      = 1U,
            .flashLatency = 4U,
            .bRange1Boost = true,
            .bUseHsi48Usb = true,
            .sysclkHz     = 170000000UL,
        },
    /* The VOL knob's switch (encoder 2), active low. */
    .button = {.pin = {EMBR_LITE_PORT_B, 3U}, .bActiveLow = true},
    .usb =
        {
            .dm          = {EMBR_LITE_PORT_A, 11U},
            .dp          = {EMBR_LITE_PORT_A, 12U},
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
