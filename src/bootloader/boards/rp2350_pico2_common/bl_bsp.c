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

/** @brief The GMT020-02 ST7789VW, landscape and turned over: backlight GP7
 *         (PWM3_B), CS GP6, DC GP5, RST GP4, SPI0 SCK GP2 / MOSI GP3. */
static const embrLiteLcd_t kLcd = {
    .spiInstance = 0U,
    .baudHz      = 18750000UL,
    .sck         = {2U},
    .mosi        = {3U},
    .cs          = {6U},
    .dc          = {5U},
    .rst         = {4U},
    .backlight   = {7U},
    .madctl      = 0xA0U,
    .width       = 320U,
    .height      = 240U,
};

static const embrBootBsp_t kBsp = {
    .pLayout = NULL, /* set by vmxDeckBlBsp() */
    .clock   = {.sysclkHz = 150000000UL},
    /* The VOL knob's switch (encoder 2, GP15), active low. */
    .button = {.pin = {15U}, .bActiveLow = true},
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
