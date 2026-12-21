/**
 * @file bl_bsp.c
 * @ingroup vmxdeck_bootloader_board
 * @brief The VMX Deck's wiring on the Raspberry Pi Pico 2 (RP2350), matching
 *        the app's (src/client/boards/rp2350_pico2_common/board_config.c).
 */

/* ==== Application Includes ================================================ */
#include <vmxdeck/bootloader_board/bl_board.h>
#include <vmxdeck/bootloader_board/bl_bsp.h>

/* ==== Standard Library Includes =========================================== */
#include <stddef.h>

/* ==== Private Variables =================================================== */

/** @brief The GMT020-02 ST7789VW, landscape and turned over: backlight GP18
 *         (PWM1_A), CS GP19, DC GP20, RST GP21, SPI1 SCK GP26 / MOSI GP27. */
static const embrLiteLcd_t kLcd = {
    .spiInstance = 1U,
    .baudHz      = 18750000UL,
    .sck         = {26U},
    .mosi        = {27U},
    .cs          = {19U},
    .dc          = {20U},
    .rst         = {21U},
    .backlight   = {18U},
    .madctl      = 0xA0U,
    .width       = 320U,
    .height      = 240U,
};

static const embrBootBsp_t kBsp = {
    .pLayout = NULL, /* set by vmxDeckBlBsp() */
    .clock   = {.sysclkHz = 150000000UL},
    /* The VOL knob's switch (encoder 2, GP10), active low. */
    .button = {.pin = {10U}, .bActiveLow = true},
    .usb    = {.irqPriority = 6U},
    .pLcd   = &kLcd,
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
