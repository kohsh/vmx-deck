/**
 * @file board_config.c
 * @ingroup vmxdeck_client_firmware
 * @brief Immutable ESP32 (ESP-IDF) board configuration descriptor: the
 *        deck's peripherals, the same on every ESP32 board, on the board's
 *        pins from its board_params.h. Peripherals reach their pins through
 *        the GPIO matrix (`alternate` 0).
 *
 * | Function                 | Peripheral                 |
 * | :----------------------- | :------------------------- |
 * | LCD SCK / MOSI           | SPI2 + GDMA                |
 * | LCD RST / DC / CS        | GPIO                       |
 * | LCD backlight            | LEDC channel 0             |
 * | Encoder 1 (nav/mode) A/B | PCNT quadrature            |
 * | Encoder 1 switch         | GPIO (active-low)          |
 * | Encoder 2 (vol/mute) A/B | PCNT quadrature            |
 * | Encoder 2 switch         | GPIO (active-low)          |
 * | Status LED               | GPIO (active-high)         |
 * | Debug / host UART        | UART0 115200               |
 * | USB-C                    | the chip's USB OTG core    |
 */

/* ==== Application Includes ================================================ */
#include "board.h"
#include "board_params.h"

/* ==== Library Includes ==================================================== */
#include <embr/drv/st7789/display_types.h>

/* ==== Standard Library Includes =========================================== */
#include <stddef.h>

/* ==== Static Constants ==================================================== */

static const vmxDeckBoardConfig_t kEsp32BoardConfig = {
    .pName           = VMXDECK_BOARD_NAME,
    .pBootBanner     = VMXDECK_BOARD_BOOT_BANNER,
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
            .port  = EMBR_HAL_GPIO_PORT_FLAT,
            .pin   = VMXDECK_BOARD_PIN_LED, /* status LED (active-high) */
            .mode  = EMBR_HAL_GPIO_MODE_OUTPUT_PP,
            .pull  = EMBR_HAL_GPIO_PULL_NONE,
            .speed = EMBR_HAL_GPIO_SPEED_LOW,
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
                    .pin       = VMXDECK_BOARD_PIN_UART_TX, /* U0TXD */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 0U, /* GPIO matrix */
                },
            .pinRx =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = VMXDECK_BOARD_PIN_UART_RX, /* U0RXD */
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
                    .pin       = VMXDECK_BOARD_PIN_ENC_NAV_A, /* PCNT A */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_LOW,
                    .alternate = 0U, /* GPIO matrix */
                },
            .pinB =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = VMXDECK_BOARD_PIN_ENC_NAV_B, /* PCNT B */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_LOW,
                    .alternate = 0U, /* GPIO matrix */
                },
        },
    .encNavButton =
        {
            .port         = EMBR_HAL_GPIO_PORT_FLAT,
            .pin          = VMXDECK_BOARD_PIN_ENC_NAV_SW, /* internal pull-up */
            .mode         = EMBR_HAL_GPIO_MODE_INPUT,
            .pull         = EMBR_HAL_GPIO_PULL_UP,
            .speed        = EMBR_HAL_GPIO_SPEED_LOW,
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
                    .pin       = VMXDECK_BOARD_PIN_ENC_VOL_A, /* PCNT A */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_LOW,
                    .alternate = 0U, /* GPIO matrix */
                },
            .pinB =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = VMXDECK_BOARD_PIN_ENC_VOL_B, /* PCNT B */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_LOW,
                    .alternate = 0U, /* GPIO matrix */
                },
        },
    .encVolButton =
        {
            .port         = EMBR_HAL_GPIO_PORT_FLAT,
            .pin          = VMXDECK_BOARD_PIN_ENC_VOL_SW, /* internal pull-up */
            .mode         = EMBR_HAL_GPIO_MODE_INPUT,
            .pull         = EMBR_HAL_GPIO_PULL_UP,
            .speed        = EMBR_HAL_GPIO_SPEED_LOW,
            .bInitialHigh = true,
        },
    .bEncVolActiveLow = true,

    .usbPcd =
        {
            .usb = VMXDECK_BOARD_USB,
            .pinDm =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 0U, /* unused: the PHY's own pads */
                    .pull      = EMBR_HAL_GPIO_PULL_NONE,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 0U,
                },
            .pinDp =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = 0U, /* unused: the PHY's own pads */
                    .pull      = EMBR_HAL_GPIO_PULL_NONE,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 0U,
                },
            .irqPrio    = 6U,
            .pCallbacks = NULL,
            .pCbCtx     = NULL,
        },
    .usbVid = 0x303AU,               /* Espressif */
    .usbPid = VMXDECK_BOARD_USB_PID, /* Espressif generic CDC */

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
                    .pin       = VMXDECK_BOARD_PIN_LCD_BL, /* LEDC channel 0 */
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
            .pin          = VMXDECK_BOARD_PIN_LCD_CS,
            .mode         = EMBR_HAL_GPIO_MODE_OUTPUT_PP,
            .pull         = EMBR_HAL_GPIO_PULL_NONE,
            .speed        = EMBR_HAL_GPIO_SPEED_HIGH,
            .bInitialHigh = true,
        },
    .lcdDc =
        {
            .port         = EMBR_HAL_GPIO_PORT_FLAT,
            .pin          = VMXDECK_BOARD_PIN_LCD_DC,
            .mode         = EMBR_HAL_GPIO_MODE_OUTPUT_PP,
            .pull         = EMBR_HAL_GPIO_PULL_NONE,
            .speed        = EMBR_HAL_GPIO_SPEED_HIGH,
            .bInitialHigh = true,
        },
    .lcdRst =
        {
            .port         = EMBR_HAL_GPIO_PORT_FLAT,
            .pin          = VMXDECK_BOARD_PIN_LCD_RST,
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
                    .pin       = VMXDECK_BOARD_PIN_LCD_SCK, /* SPI2 SCK */
                    .pull      = EMBR_HAL_GPIO_PULL_NONE,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 0U, /* GPIO matrix */
                },
            .pinMosi =
                {
                    .port      = EMBR_HAL_GPIO_PORT_FLAT,
                    .pin       = VMXDECK_BOARD_PIN_LCD_MOSI, /* SPI2 MOSI */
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
    return &kEsp32BoardConfig;
}
