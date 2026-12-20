/**
 * @file board_config.c
 * @ingroup vmxdeck_client_firmware
 * @brief Immutable Adafruit ESP32-S3 Feather (ESP32-S3, ESP-IDF) board
 *        configuration descriptor.
 *
 * Pins are the Feather's header pins, clear of the strapping pins (GPIO0,
 * GPIO3, GPIO45, GPIO46), the flash and PSRAM (GPIO26-GPIO32), the USB pads
 * (GPIO19/GPIO20) and the NeoPixel (GPIO33). Peripherals reach their pins
 * through the GPIO matrix (`alternate` 0). Bench-check the wiring before
 * powering the panel.
 *
 * | Function                 | Pin(s)                       | Peripheral      |
 * | :----------------------- | :--------------------------- | :-------------- |
 * | LCD SCK / MOSI           | GPIO36 (SCK) / GPIO35 (MO)   | SPI2 + GDMA     |
 * | LCD RST / DC / CS        | GPIO5 / GPIO6 / GPIO9        | GPIO            |
 * | LCD backlight            | GPIO10                       | LEDC channel 0  |
 * | Encoder 1 (nav/mode) A/B | GPIO18 (A0) / GPIO17 (A1)    | PCNT quadrature |
 * | Encoder 1 switch         | GPIO16 (A2, active-low)      | GPIO            |
 * | Encoder 2 (vol/mute) A/B | GPIO15 (A3) / GPIO14 (A4)    | PCNT quadrature |
 * | Encoder 2 switch         | GPIO8 (A5, active-low)       | GPIO            |
 * | Status LED               | GPIO13 (red LED, active-high)| GPIO            |
 * | Debug / host UART        | GPIO39 TX / GPIO38 RX        | UART0 115200    |
 * | USB-C                    | GPIO19 D- / GPIO20 D+        | USB OTG FS      |
 */

/* ==== Application Includes ================================================ */
#include "board.h"

/* ==== Library Includes ==================================================== */
#include <embr/drv/st7789/display_types.h>

/* ==== Standard Library Includes =========================================== */
#include <stddef.h>

/* ==== Static Constants ==================================================== */

static const vmxDeckBoardConfig_t kEsp32s3PicoConfig = {
    .pName           = "Adafruit ESP32-S3 Feather",
    .pBootBanner     = "ESP32-S3 Feather boot (ESP-IDF, RTOS)",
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
            .pin          = 13U, /* GPIO13: status LED (active-high) */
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
                    .pin       = 39U, /* GPIO39: U0TXD (TX) */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 0U, /* GPIO matrix */
                },
            .pinRx =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 38U, /* GPIO38: U0RXD (RX) */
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
                    .pin       = 18U, /* GPIO18: PCNT A */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_LOW,
                    .alternate = 0U, /* GPIO matrix */
                },
            .pinB =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 17U, /* GPIO17: PCNT B */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_LOW,
                    .alternate = 0U, /* GPIO matrix */
                },
        },
    .encNavButton =
        {
            .port  = EMBR_HAL_GPIO_PORT_FLAT,
            .pin   = 16U, /* GPIO16: Encoder 1 switch, internal pull-up */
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
                    .pin       = 15U, /* GPIO15: PCNT A */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_LOW,
                    .alternate = 0U, /* GPIO matrix */
                },
            .pinB =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 14U, /* GPIO14: PCNT B */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_LOW,
                    .alternate = 0U, /* GPIO matrix */
                },
        },
    .encVolButton =
        {
            .port         = EMBR_HAL_GPIO_PORT_FLAT,
            .pin          = 8U, /* GPIO8: Encoder 2 switch, internal pull-up */
            .mode         = EMBR_HAL_GPIO_MODE_INPUT,
            .pull         = EMBR_HAL_GPIO_PULL_UP,
            .speed        = EMBR_HAL_GPIO_SPEED_LOW,
            .bInitialHigh = true,
        },
    .bEncVolActiveLow = true,

    .usbPcd =
        {
            .usb = EMBR_HAL_USB_OTG_FS, /* the internal FS PHY on GPIO19/20 */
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
    .usbPid = 0x4002U, /* Espressif generic CDC */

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
                    .pin       = 10U, /* GPIO10: LEDC channel 0 */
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
            .pin          = 9U, /* GPIO9: LCD CS */
            .mode         = EMBR_HAL_GPIO_MODE_OUTPUT_PP,
            .pull         = EMBR_HAL_GPIO_PULL_NONE,
            .speed        = EMBR_HAL_GPIO_SPEED_HIGH,
            .bInitialHigh = true,
        },
    .lcdDc =
        {
            .port         = EMBR_HAL_GPIO_PORT_FLAT,
            .pin          = 6U, /* GPIO6: LCD DC */
            .mode         = EMBR_HAL_GPIO_MODE_OUTPUT_PP,
            .pull         = EMBR_HAL_GPIO_PULL_NONE,
            .speed        = EMBR_HAL_GPIO_SPEED_HIGH,
            .bInitialHigh = true,
        },
    .lcdRst =
        {
            .port         = EMBR_HAL_GPIO_PORT_FLAT,
            .pin          = 5U, /* GPIO5: LCD RST */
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
                    .pin       = 36U, /* GPIO36: SPI2 SCK */
                    .pull      = EMBR_HAL_GPIO_PULL_NONE,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 0U, /* GPIO matrix */
                },
            .pinMosi =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 35U, /* GPIO35: SPI2 MOSI */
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
    return &kEsp32s3PicoConfig;
}
