/**
 * @file board_config.c
 * @ingroup vmxdeck_client_firmware
 * @brief Immutable Waveshare ESP32-P4-Pico (ESP32-P4, ESP-IDF) board
 *        configuration descriptor.
 *
 * Pins keep clear of the strapping pins (GPIO34-GPIO38, but for UART0's
 * default GPIO37/38), the in-package flash and PSRAM, the full-speed USB
 * PHY pads (GPIO24-GPIO27) and JTAG (GPIO2-GPIO5). Peripherals reach their
 * pins through the GPIO matrix (`alternate` 0). Bench-check the board
 * revision's headers before wiring.
 *
 * | Function                 | Pin(s)                  | Peripheral           |
 * | :----------------------- | :---------------------- | :------------------- |
 * | LCD SCK / MOSI           | GPIO28 / GPIO29         | SPI2 + GDMA          |
 * | LCD RST / DC / CS        | GPIO30 / GPIO31 / GPIO32| GPIO                 |
 * | LCD backlight            | GPIO33                  | LEDC channel 0       |
 * | Encoder 1 (nav/mode) A/B | GPIO45 / GPIO46         | PCNT quadrature      |
 * | Encoder 1 switch         | GPIO47 (active-low)     | GPIO                 |
 * | Encoder 2 (vol/mute) A/B | GPIO48 / GPIO49         | PCNT quadrature      |
 * | Encoder 2 switch         | GPIO50 (active-low)     | GPIO                 |
 * | Status LED               | GPIO51 (active-high)    | GPIO                 |
 * | Debug / host UART        | GPIO37 TX / GPIO38 RX   | UART0 115200         |
 * | USB-C                    | dedicated UTMI pins     | USB OTG HS (at FS)   |
 */

/* ==== Application Includes ================================================ */
#include "board.h"

/* ==== Library Includes ==================================================== */
#include <embr/drv/st7789/display_types.h>

/* ==== Standard Library Includes =========================================== */
#include <stddef.h>

/* ==== Static Constants ==================================================== */

static const vmxDeckBoardConfig_t kEsp32p4PicoConfig = {
    .pName           = "Waveshare ESP32-P4-Pico",
    .pBootBanner     = "ESP32-P4-Pico boot (ESP-IDF, RTOS)",
    .pDebugUartLabel = "UART0 115200",

    .clock =
        {
            .sysClkHz       = 0U, /* ESP-IDF set the clocks up: keep them */
            .pBackendConfig = NULL,
        },
    .timebase =
        {
            .timerId = 0U, /* a periodic esp_timer: the 1 kHz HAL tick */
            .tickHz  = 1000U,
        },

    .ledGpio =
        {
            .port         = EMBR_HAL_GPIO_PORT_FLAT,
            .pin          = 51U, /* GPIO51: status LED (active-high) */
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
                    .pin       = 37U, /* GPIO37: U0TXD */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 0U, /* GPIO matrix */
                },
            .pinRx =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 38U, /* GPIO38: U0RXD */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 0U, /* GPIO matrix */
                },
            .irqPrio   = 6U,
            .rxByteCb  = NULL,
            .txEmptyCb = NULL,
            .pCbCtx    = NULL,
        },

    .encNavTimer =
        {
            .timerId  = 0U, /* a PCNT unit: Encoder 1 (nav / mode) */
            .icFilter = 0U,
            .pinA =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 45U, /* GPIO45: PCNT A */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_LOW,
                    .alternate = 0U, /* GPIO matrix */
                },
            .pinB =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 46U, /* GPIO46: PCNT B */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_LOW,
                    .alternate = 0U, /* GPIO matrix */
                },
        },
    .encNavButton =
        {
            .port  = EMBR_HAL_GPIO_PORT_FLAT,
            .pin   = 47U, /* GPIO47: Encoder 1 switch, internal pull-up */
            .mode  = EMBR_HAL_GPIO_MODE_INPUT,
            .pull  = EMBR_HAL_GPIO_PULL_UP,
            .speed = EMBR_HAL_GPIO_SPEED_LOW,
            .bInitialHigh = true,
        },
    .bEncNavActiveLow = true,

    .encVolTimer =
        {
            .timerId  = 1U, /* a PCNT unit: Encoder 2 (volume / mute) */
            .icFilter = 0U,
            .pinA =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 48U, /* GPIO48: PCNT A */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_LOW,
                    .alternate = 0U, /* GPIO matrix */
                },
            .pinB =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 49U, /* GPIO49: PCNT B */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_LOW,
                    .alternate = 0U, /* GPIO matrix */
                },
        },
    .encVolButton =
        {
            .port  = EMBR_HAL_GPIO_PORT_FLAT,
            .pin   = 50U, /* GPIO50: Encoder 2 switch, internal pull-up */
            .mode  = EMBR_HAL_GPIO_MODE_INPUT,
            .pull  = EMBR_HAL_GPIO_PULL_UP,
            .speed = EMBR_HAL_GPIO_SPEED_LOW,
            .bInitialHigh = true,
        },
    .bEncVolActiveLow = true,

    .usbPcd =
        {
            .usb = EMBR_HAL_USB_OTG_HS_FS, /* dedicated UTMI pins */
            .pinDm =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 0U, /* unused: dedicated pins */
                    .pull      = EMBR_HAL_GPIO_PULL_NONE,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 0U,
                },
            .pinDp =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 0U, /* unused: dedicated pins */
                    .pull      = EMBR_HAL_GPIO_PULL_NONE,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 0U,
                },
            .irqPrio    = 6U,
            .pCallbacks = NULL,
            .pCbCtx     = NULL,
        },
    .usbVid = 0x303AU, /* Espressif */
    .usbPid = 0x4001U, /* Espressif generic CDC */

    .backlightPwm =
        {
            .timerId = 0U, /* LEDC timer 0, channel 0 */
            .channel = EMBR_HAL_PWM_CH_1,
            /* 80 MHz / 4000 = 20 kHz: hal_espidf runs LEDC at the largest
             * power-of-two resolution that fits (11 bits), so a fine period
             * keeps each backlight percent distinct. */
            .prescaler = 0U,
            .period    = 3999U,
            .pin =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 33U, /* GPIO33: LEDC channel 0 */
                    .pull      = EMBR_HAL_GPIO_PULL_NONE,
                    .speed     = EMBR_HAL_GPIO_SPEED_LOW,
                    .alternate = 0U, /* GPIO matrix */
                },
        },
    .backlightMaxCmp     = 4000U, /* period + 1: 100 % */
    .bBacklightActiveLow = false,

    .lcdCs =
        {
            .port         = EMBR_HAL_GPIO_PORT_FLAT,
            .pin          = 32U, /* GPIO32: LCD CS */
            .mode         = EMBR_HAL_GPIO_MODE_OUTPUT_PP,
            .pull         = EMBR_HAL_GPIO_PULL_NONE,
            .speed        = EMBR_HAL_GPIO_SPEED_HIGH,
            .bInitialHigh = true,
        },
    .lcdDc =
        {
            .port         = EMBR_HAL_GPIO_PORT_FLAT,
            .pin          = 31U, /* GPIO31: LCD DC */
            .mode         = EMBR_HAL_GPIO_MODE_OUTPUT_PP,
            .pull         = EMBR_HAL_GPIO_PULL_NONE,
            .speed        = EMBR_HAL_GPIO_SPEED_HIGH,
            .bInitialHigh = true,
        },
    .lcdRst =
        {
            .port         = EMBR_HAL_GPIO_PORT_FLAT,
            .pin          = 30U, /* GPIO30: LCD RST */
            .mode         = EMBR_HAL_GPIO_MODE_OUTPUT_PP,
            .pull         = EMBR_HAL_GPIO_PULL_NONE,
            .speed        = EMBR_HAL_GPIO_SPEED_HIGH,
            .bInitialHigh = true,
        },
    .lcdSpi =
        {
            .spi       = EMBR_HAL_SPI_2,           /* SPI2_HOST (GPSPI2) */
            .prescaler = EMBR_HAL_SPI_PRESCALER_8, /* 160 MHz / 8 = 20 MHz */
            .pinSck =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 28U, /* GPIO28: SPI2 SCK */
                    .pull      = EMBR_HAL_GPIO_PULL_NONE,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 0U, /* GPIO matrix */
                },
            .pinMosi =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 29U, /* GPIO29: SPI2 MOSI */
                    .pull      = EMBR_HAL_GPIO_PULL_NONE,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 0U, /* GPIO matrix */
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
    return &kEsp32p4PicoConfig;
}
