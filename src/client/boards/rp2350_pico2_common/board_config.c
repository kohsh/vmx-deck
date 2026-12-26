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
            .unit   = 0U, /* TIMER0 alarm 0 dedicated 1 kHz HAL tick */
            .tickHz = 1000U,
        },

    .ledGpio =
        {
            .pin   = EMBR_HAL_PIN(25), /* GP25 onboard LED (active-high) */
            .mode  = EMBR_HAL_GPIO_MODE_OUTPUT_PP,
            .pull  = EMBR_HAL_GPIO_PULL_NONE,
            .speed = EMBR_HAL_GPIO_SPEED_LOW,
            .bInitialHigh = false,
        },
    .bLedActiveLow = false,

    .uart =
        {
            .uart      = EMBR_HAL_UART_0,
            .baudrate  = 115200U,
            .pinTx     = EMBR_HAL_PIN(0), /* GP0: UART0_TX */
            .pinRx     = EMBR_HAL_PIN(1), /* GP1: UART0_RX */
            .irqPrio   = 6U,
            .rxByteCb  = NULL,
            .txEmptyCb = NULL,
            .pCbCtx    = NULL,
        },

    .encNavTimer =
        {
            .unit = 0U,               /* PIO0 SM0: Encoder 1 (nav / mode) */
            .pinA = EMBR_HAL_PIN(13), /* GP13: PIO0 A */
            .pinB = EMBR_HAL_PIN(14), /* GP14: PIO0 B */
        },
    .encNavButton =
        {
            .pin =
                EMBR_HAL_PIN(15), /* GP15: Encoder 1 switch, internal pull-up */
            .mode         = EMBR_HAL_GPIO_MODE_INPUT,
            .pull         = EMBR_HAL_GPIO_PULL_UP,
            .speed        = EMBR_HAL_GPIO_SPEED_LOW,
            .bInitialHigh = true,
        },
    .bEncNavActiveLow = true,

    .encVolTimer =
        {
            .unit = 1U,               /* PIO0 SM1: Encoder 2 (volume / mute) */
            .pinA = EMBR_HAL_PIN(11), /* GP11: PIO0 A */
            .pinB = EMBR_HAL_PIN(12), /* GP12: PIO0 B */
        },
    .encVolButton =
        {
            .pin =
                EMBR_HAL_PIN(10), /* GP10: Encoder 2 switch, internal pull-up */
            .mode         = EMBR_HAL_GPIO_MODE_INPUT,
            .pull         = EMBR_HAL_GPIO_PULL_UP,
            .speed        = EMBR_HAL_GPIO_SPEED_LOW,
            .bInitialHigh = true,
        },
    .bEncVolActiveLow = true,

    .usbPcd =
        {
            .usb        = EMBR_HAL_USB_RP2350,
            .irqPrio    = 6U,
            .pCallbacks = NULL,
            .pCbCtx     = NULL,
        },
    .usbVid = 0x2E8AU, /* Raspberry Pi */
    .usbPid = 0x000FU, /* Pico 2 CDC */

    .backlightPwm =
        {
            .unit        = 1U, /* PWM slice 1 (GP18 = PWM1_A) */
            .channel     = EMBR_HAL_PWM_CH_1,
            .frequencyHz = 20000U,           /* above what one hears */
            .pin         = EMBR_HAL_PIN(18), /* GP18: PWM1_A */
        },
    .bBacklightActiveLow = false,

    .lcdCs =
        {
            .pin          = EMBR_HAL_PIN(19), /* GP19: LCD CS */
            .mode         = EMBR_HAL_GPIO_MODE_OUTPUT_PP,
            .pull         = EMBR_HAL_GPIO_PULL_NONE,
            .speed        = EMBR_HAL_GPIO_SPEED_HIGH,
            .bInitialHigh = true,
        },
    .lcdDc =
        {
            .pin          = EMBR_HAL_PIN(20), /* GP20: LCD DC */
            .mode         = EMBR_HAL_GPIO_MODE_OUTPUT_PP,
            .pull         = EMBR_HAL_GPIO_PULL_NONE,
            .speed        = EMBR_HAL_GPIO_SPEED_HIGH,
            .bInitialHigh = true,
        },
    .lcdRst =
        {
            .pin          = EMBR_HAL_PIN(21), /* GP21: LCD RST */
            .mode         = EMBR_HAL_GPIO_MODE_OUTPUT_PP,
            .pull         = EMBR_HAL_GPIO_PULL_NONE,
            .speed        = EMBR_HAL_GPIO_SPEED_HIGH,
            .bInitialHigh = true,
        },
    .lcdSpi =
        {
            .spi        = EMBR_HAL_SPI_1,
            .maxHz      = 24000000U, /* as fast as this panel runs cleanly */
            .pinSck     = EMBR_HAL_PIN(26), /* GP26: SPI1_SCK */
            .pinMosi    = EMBR_HAL_PIN(27), /* GP27: SPI1_TX */
            .bDma       = true,
            .irqPrio    = 7U,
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
