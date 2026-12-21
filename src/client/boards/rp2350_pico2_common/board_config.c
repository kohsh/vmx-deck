/**
 * @file board_config.c
 * @ingroup vmxdeck_client_firmware
 * @brief Immutable Raspberry Pi Pico 2 (RP2350 ARM & RISC-V) board
 *        configuration descriptor.
 *
 * Pin assignments match the physical 40-pin DIP headers for clean two-sided
 * breadboard wiring (LCD on the right header facing the display; encoders and
 * debug UART on the left header): SWD (dedicated header), USB (dedicated PHY),
 * onboard LED (GP25), and GP22 are cleanly separated from LCD and PIO encoder
 * banks.
 *
 * | Function                 | Pin(s)                  | Peripheral           |
 * | :----------------------- | :---------------------- | :------------------- |
 * | LCD MOSI / SCK           | GP27 / GP26 (AF1)       | SPI1 + DMA           |
 * | LCD RST / DC / CS        | GP21 / GP20 / GP19      | GPIO                 |
 * | LCD backlight            | GP18 (AF4)              | PWM1_A               |
 * | Encoder 1 (nav/mode) A/B | GP13 / GP14 (AF6)       | PIO0 SM0 quadrature  |
 * | Encoder 1 switch         | GP15 (active-low)       | GPIO                 |
 * | Encoder 2 (vol/mute) A/B | GP11 / GP12 (AF6)       | PIO0 SM1 quadrature  |
 * | Encoder 2 switch         | GP10 (active-low)       | GPIO                 |
 * | Debug UART TX / RX       | GP0 / GP1 (AF2)         | UART0 115200 8N1     |
 * | USB CDC                  | Dedicated USB PHY       | RP2350 USB DPRAM     |
 * | Status LED               | GP25 (active-high)      | GPIO                 |
 */

/* ==== Application Includes ================================================ */
#include "board.h"

/* ==== Library Includes ==================================================== */
#include <embr/board/rp2350_pico2/board.h>
#include <embr/drv/st7789/display_types.h>

/* ==== Standard Library Includes =========================================== */
#include <stddef.h>

/* ==== Static Constants ==================================================== */

static const vmxDeckBoardConfig_t kRp2350Pico2Config = {
    .pName           = "RP2350 Pico 2",
    .pBootBanner     = "RP2350 Pico 2 boot (150 MHz, RTOS)",
    .pDebugUartLabel = "UART0 115200",

    .clock =
        {
            .sysClkHz       = EMBR_BOARD_PICO2_SYSCLK_HZ,
            .pBackendConfig = NULL,
        },
    .timebase =
        {
            .timerId = 0U, /* TIMER0 alarm 0 dedicated 1 kHz HAL tick */
            .tickHz  = 1000U,
        },

    .ledGpio =
        {
            .port         = EMBR_HAL_GPIO_PORT_FLAT,
            .pin          = 25U, /* GP25 onboard LED (active-high) */
            .mode         = EMBR_HAL_GPIO_MODE_OUTPUT_PP,
            .pull         = EMBR_HAL_GPIO_PULL_NONE,
            .speed        = EMBR_HAL_GPIO_SPEED_LOW,
            .bInitialHigh = false,
        },
    .bLedActiveLow = false,

    .uart =
        {
            .uart     = EMBR_HAL_UART_0,
            .baudrate = 115200U,
            .pinTx =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 0U, /* GP0: UART0_TX */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 2U, /* GPIO_FUNC_UART */
                },
            .pinRx =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 1U, /* GP1: UART0_RX */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 2U, /* GPIO_FUNC_UART */
                },
            .irqPrio   = 6U,
            .rxByteCb  = NULL,
            .txEmptyCb = NULL,
            .pCbCtx    = NULL,
        },

    .encNavTimer =
        {
            .timerId  = 0U, /* PIO0 SM0: Encoder 1 (nav / mode) */
            .icFilter = 0U,
            .pinA =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 13U, /* GP13: PIO0 A */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_LOW,
                    .alternate = 6U, /* GPIO_FUNC_PIO0 */
                },
            .pinB =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 14U, /* GP14: PIO0 B */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_LOW,
                    .alternate = 6U, /* GPIO_FUNC_PIO0 */
                },
        },
    .encNavButton =
        {
            .port         = EMBR_HAL_GPIO_PORT_FLAT,
            .pin          = 15U, /* GP15: Encoder 1 switch, internal pull-up */
            .mode         = EMBR_HAL_GPIO_MODE_INPUT,
            .pull         = EMBR_HAL_GPIO_PULL_UP,
            .speed        = EMBR_HAL_GPIO_SPEED_LOW,
            .bInitialHigh = true,
        },
    .bEncNavActiveLow = true,

    .encVolTimer =
        {
            .timerId  = 1U, /* PIO0 SM1: Encoder 2 (volume / mute) */
            .icFilter = 0U,
            .pinA =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 11U, /* GP11: PIO0 A */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_LOW,
                    .alternate = 6U, /* GPIO_FUNC_PIO0 */
                },
            .pinB =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 12U, /* GP12: PIO0 B */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_LOW,
                    .alternate = 6U, /* GPIO_FUNC_PIO0 */
                },
        },
    .encVolButton =
        {
            .port         = EMBR_HAL_GPIO_PORT_FLAT,
            .pin          = 10U, /* GP10: Encoder 2 switch, internal pull-up */
            .mode         = EMBR_HAL_GPIO_MODE_INPUT,
            .pull         = EMBR_HAL_GPIO_PULL_UP,
            .speed        = EMBR_HAL_GPIO_SPEED_LOW,
            .bInitialHigh = true,
        },
    .bEncVolActiveLow = true,

    .usbPcd =
        {
            .usb = EMBR_HAL_USB_RP2350,
            .pinDm =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 0U,
                    .pull      = EMBR_HAL_GPIO_PULL_NONE,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 0U,
                },
            .pinDp =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 0U,
                    .pull      = EMBR_HAL_GPIO_PULL_NONE,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 0U,
                },
            .irqPrio    = 6U,
            .pCallbacks = NULL,
            .pCbCtx     = NULL,
        },
    .usbVid = 0x2E8AU, /* Raspberry Pi */
    .usbPid = 0x000FU, /* Pico 2 CDC */

    .backlightPwm =
        {
            .timerId   = 1U, /* PWM slice 1 (GP18 = PWM1_A) */
            .channel   = EMBR_HAL_PWM_CH_1,
            .prescaler = 74U, /* 150 MHz / (74 + 1) = 2 MHz */
            .period    = 99U, /* 2 MHz / (99 + 1) = 20 kHz PWM */
            .pin =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 18U, /* GP18: PWM1_A */
                    .pull      = EMBR_HAL_GPIO_PULL_NONE,
                    .speed     = EMBR_HAL_GPIO_SPEED_LOW,
                    .alternate = 4U, /* GPIO_FUNC_PWM */
                },
        },
    .backlightMaxCmp     = 100U,
    .bBacklightActiveLow = false,

    .lcdCs =
        {
            .port         = EMBR_HAL_GPIO_PORT_FLAT,
            .pin          = 19U, /* GP19: LCD CS */
            .mode         = EMBR_HAL_GPIO_MODE_OUTPUT_PP,
            .pull         = EMBR_HAL_GPIO_PULL_NONE,
            .speed        = EMBR_HAL_GPIO_SPEED_HIGH,
            .bInitialHigh = true,
        },
    .lcdDc =
        {
            .port         = EMBR_HAL_GPIO_PORT_FLAT,
            .pin          = 20U, /* GP20: LCD DC */
            .mode         = EMBR_HAL_GPIO_MODE_OUTPUT_PP,
            .pull         = EMBR_HAL_GPIO_PULL_NONE,
            .speed        = EMBR_HAL_GPIO_SPEED_HIGH,
            .bInitialHigh = true,
        },
    .lcdRst =
        {
            .port         = EMBR_HAL_GPIO_PORT_FLAT,
            .pin          = 21U, /* GP21: LCD RST */
            .mode         = EMBR_HAL_GPIO_MODE_OUTPUT_PP,
            .pull         = EMBR_HAL_GPIO_PULL_NONE,
            .speed        = EMBR_HAL_GPIO_SPEED_HIGH,
            .bInitialHigh = true,
        },
    .lcdSpi =
        {
            .spi       = EMBR_HAL_SPI_1,
            .prescaler = EMBR_HAL_SPI_PRESCALER_8, /* 150 MHz / 8 = 18.75 MHz */
            .pinSck =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 26U, /* GP26: SPI1_SCK */
                    .pull      = EMBR_HAL_GPIO_PULL_NONE,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 1U, /* GPIO_FUNC_SPI */
                },
            .pinMosi =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 27U, /* GP27: SPI1_TX */
                    .pull      = EMBR_HAL_GPIO_PULL_NONE,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 1U, /* GPIO_FUNC_SPI */
                },
            .dmaTx =
                {
                    .bEnabled   = true,
                    .controller = 0U,
                    .stream     = 0U,
                    .channel    = 0U,
                    .irqPrio    = 7U,
                },
            .txCpltCb   = NULL,
            .pTxCpltCtx = NULL,
        },
    /* GMT020-02 is mounted rotated 180 degrees from its natural landscape. */
    .lcdOrientation = EMBR_DRV_DISPLAY_ORIENTATION_LANDSCAPE_INVERTED,
    .lcdPixelFormat = EMBR_DRV_DISPLAY_PIXEL_FORMAT_RGB565,
};

/* ==== Public Function Implementations ===================================== */

const vmxDeckBoardConfig_t *
vmxDeckBoardGetConfig
(
    void
)
{
    return &kRp2350Pico2Config;
}
