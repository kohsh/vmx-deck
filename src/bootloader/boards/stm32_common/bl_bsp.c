/**
 * @file bl_bsp.c
 * @ingroup vmxdeck_bootloader_board
 * @brief The VMX Deck's wiring on an STM32 board, the same as the app's
 *        (src/client/boards/stm32_common/board_config.c), with the board's
 *        clocks, SPI rate, LCD DMA and USB pin function from its
 *        bl_board_params.h.
 */

/* ==== Application Includes ================================================ */
#include <vmxdeck/bootloader_board/bl_board.h>
#include <vmxdeck/bootloader_board/bl_bsp.h>

/* ==== Standard Library Includes =========================================== */
#include <stddef.h>

/* ==== Private Variables =================================================== */

/** @brief The GMT020-02 ST7789VW, landscape and turned over: backlight
 *         PA1, CS PA2, DC PA3, RST PA4, SPI1 SCK PA5 / MOSI PA7 (AF5), TX on
 *         the board's DMA. */
static const embrLiteLcd_t kLcd = {
    .pSpi        = SPI1,
    .spiBaudRate = VMXDECK_BL_LCD_SPI_BAUD_RATE,
    .sck         = {EMBR_LITE_PORT_A, 5U},
    .mosi        = {EMBR_LITE_PORT_A, 7U},
    .af          = 5U,
    .cs          = {EMBR_LITE_PORT_A, 2U},
    .dc          = {EMBR_LITE_PORT_A, 3U},
    .rst         = {EMBR_LITE_PORT_A, 4U},
    .backlight   = {EMBR_LITE_PORT_A, 1U},
    VMXDECK_BL_LCD_DMA,
    .madctl = 0xA0U,
    .width  = 320U,
    .height = 240U,
};

static const embrBootBsp_t kBsp = {
    .pLayout = NULL, /* set by vmxDeckBlBsp() */
    .clock   = VMXDECK_BL_CLOCK,
    /* The VOL knob's switch (encoder 2), active low. */
    .button = {.pin = {EMBR_LITE_PORT_B, 3U}, .bActiveLow = true},
    .usb =
        {
            .dm = {EMBR_LITE_PORT_A, 11U},
            .dp = {EMBR_LITE_PORT_A, 12U},
#ifdef VMXDECK_BL_USB_AF
            .af = VMXDECK_BL_USB_AF,
#endif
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
