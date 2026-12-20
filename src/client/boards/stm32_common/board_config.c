/**
 * @file board_config.c
 * @ingroup vmxdeck_client_firmware
 * @brief Immutable STM32 board configuration descriptor: the deck's wiring,
 *        the same on every STM32 board, with the board's own clocks, timers,
 *        DMA, USB core and LED from its board_params.h.
 *
 * | Function                 | Pin(s)                  | Peripheral          |
 * | :----------------------- | :---------------------- | :------------------ |
 * | LCD MOSI / SCK           | PA7 / PA5 (AF5)         | SPI1, TX on DMA     |
 * | LCD RST / DC / CS        | PA4 / PA3 / PA2         | GPIO                |
 * | LCD backlight            | PA1 (AF1)               | TIM2_CH2 PWM        |
 * | Encoder 1 (nav/mode) A/B | PB6 / PB7 (AF2)         | TIM4 quadrature     |
 * | Encoder 1 switch         | PB8 (active-low)        | GPIO                |
 * | Encoder 2 (vol/mute) A/B | PB4 / PB5 (AF2)         | TIM3 quadrature     |
 * | Encoder 2 switch         | PB3 (active-low)        | GPIO                |
 * | USB-C CDC DM / DP        | PA11 / PA12             | the chip's USB FS   |
 * | Debug UART TX / RX       | PA9 / PA10 (AF7)        | USART1 115200 8N1   |
 * | Status LED               | the board's (port C)    | GPIO                |
 *
 * See `docs/wiring_diagram.svg` for the full visual schematic.
 */

/* ==== Application Includes ================================================ */
#include "board.h"
#include "board_params.h"

/* ==== Library Includes ==================================================== */
#include <embr/drv/st7789/display_types.h>
#include VMXDECK_BOARD_HAL_CLOCK_HEADER

/* ==== Standard Library Includes =========================================== */
#include <stddef.h>

/* ==== Static Constants ==================================================== */

/* The board's PLL (board_params.h). */
static const embrHalStm32ClockConfig_t kStm32Clock = VMXDECK_BOARD_CLOCK_CONFIG;

static const vmxDeckBoardConfig_t kStm32BoardConfig = {
    .pName           = VMXDECK_BOARD_NAME,
    .pBootBanner     = VMXDECK_BOARD_BOOT_BANNER,
    .pDebugUartLabel = "USART1 115200",

    .clock =
        {
            .sysClkHz       = VMXDECK_BOARD_SYSCLK_HZ,
            .pBackendConfig = &kStm32Clock,
        },
    .timebase =
        {
            .timerId = VMXDECK_BOARD_TICK_TIMER, /* dedicated HAL tick */
            .tickHz  = 1000U,
        },

    .ledGpio =
        {
            .port         = EMBR_HAL_GPIO_PORT_C,
            .pin          = VMXDECK_BOARD_LED_PIN, /* onboard LED */
            .mode         = EMBR_HAL_GPIO_MODE_OUTPUT_PP,
            .pull         = EMBR_HAL_GPIO_PULL_NONE,
            .speed        = EMBR_HAL_GPIO_SPEED_LOW,
            .bInitialHigh = VMXDECK_BOARD_LED_ACTIVE_LOW, /* off */
        },
    .bLedActiveLow = VMXDECK_BOARD_LED_ACTIVE_LOW,

    .uart =
        {
            .uart     = EMBR_HAL_UART_1,
            .baudrate = 115200U,
            .pinTx =
                {
                    .port      = EMBR_HAL_GPIO_PORT_A,
                    .pin       = 9U, /* PA9: USART1_TX */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 7U,
                },
            .pinRx =
                {
                    .port      = EMBR_HAL_GPIO_PORT_A,
                    .pin       = 10U, /* PA10: USART1_RX */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 7U,
                },
            .irqPrio   = 6U, /* >= OS max syscall priority (5) */
            .rxByteCb  = NULL,
            .txEmptyCb = NULL,
            .pCbCtx    = NULL,
        },

    .encNavTimer =
        {
            .timerId  = 4U, /* TIM4: Encoder 1 (nav / mode) */
            .icFilter = 6U,
            .pinA =
                {
                    .port      = EMBR_HAL_GPIO_PORT_B,
                    .pin       = 6U, /* PB6: TIM4_CH1 */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_LOW,
                    .alternate = 2U,
                },
            .pinB =
                {
                    .port      = EMBR_HAL_GPIO_PORT_B,
                    .pin       = 7U, /* PB7: TIM4_CH2 */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_LOW,
                    .alternate = 2U,
                },
        },
    .encNavButton =
        {
            .port         = EMBR_HAL_GPIO_PORT_B,
            .pin          = 8U, /* PB8: Encoder 1 switch, internal pull-up */
            .mode         = EMBR_HAL_GPIO_MODE_INPUT,
            .pull         = EMBR_HAL_GPIO_PULL_UP,
            .speed        = EMBR_HAL_GPIO_SPEED_LOW,
            .bInitialHigh = true,
        },
    .bEncNavActiveLow = true,

    .encVolTimer =
        {
            .timerId  = 3U, /* TIM3: Encoder 2 (volume / mute) */
            .icFilter = 6U,
            .pinA =
                {
                    .port      = EMBR_HAL_GPIO_PORT_B,
                    .pin       = 4U, /* PB4: TIM3_CH1 */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_LOW,
                    .alternate = 2U,
                },
            .pinB =
                {
                    .port      = EMBR_HAL_GPIO_PORT_B,
                    .pin       = 5U, /* PB5: TIM3_CH2 */
                    .pull      = EMBR_HAL_GPIO_PULL_UP,
                    .speed     = EMBR_HAL_GPIO_SPEED_LOW,
                    .alternate = 2U,
                },
        },
    .encVolButton =
        {
            .port         = EMBR_HAL_GPIO_PORT_B,
            .pin          = 3U, /* PB3: Encoder 2 switch, internal pull-up */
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
                    .port      = EMBR_HAL_GPIO_PORT_A,
                    .pin       = 11U, /* PA11: USB DM */
                    .pull      = EMBR_HAL_GPIO_PULL_NONE,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = VMXDECK_BOARD_USB_ALTERNATE,
                },
            .pinDp =
                {
                    .port      = EMBR_HAL_GPIO_PORT_A,
                    .pin       = 12U, /* PA12: USB DP */
                    .pull      = EMBR_HAL_GPIO_PULL_NONE,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = VMXDECK_BOARD_USB_ALTERNATE,
                },
            .irqPrio    = 6U,
            .pCallbacks = NULL,
            .pCbCtx     = NULL,
        },
    .usbVid = 0x0483U, /* STMicroelectronics */
    .usbPid = 0x5740U, /* ST Virtual COM Port */

    .backlightPwm =
        {
            .timerId   = 2U, /* TIM2_CH2: LCD backlight */
            .channel   = EMBR_HAL_PWM_CH_2,
            .prescaler = VMXDECK_BOARD_BACKLIGHT_PRESCALER, /* to 2 MHz */
            .period    = 99U, /* 2 MHz / (99 + 1) = 20 kHz PWM */
            .pin =
                {
                    .port      = EMBR_HAL_GPIO_PORT_A,
                    .pin       = 1U, /* PA1: TIM2_CH2 */
                    .pull      = EMBR_HAL_GPIO_PULL_NONE,
                    .speed     = EMBR_HAL_GPIO_SPEED_LOW,
                    .alternate = 1U,
                },
        },
    .backlightMaxCmp     = 100U,
    .bBacklightActiveLow = false,

    .lcdCs =
        {
            .port         = EMBR_HAL_GPIO_PORT_A,
            .pin          = 2U, /* PA2: LCD CS */
            .mode         = EMBR_HAL_GPIO_MODE_OUTPUT_PP,
            .pull         = EMBR_HAL_GPIO_PULL_NONE,
            .speed        = EMBR_HAL_GPIO_SPEED_HIGH,
            .bInitialHigh = true,
        },
    .lcdDc =
        {
            .port         = EMBR_HAL_GPIO_PORT_A,
            .pin          = 3U, /* PA3: LCD DC */
            .mode         = EMBR_HAL_GPIO_MODE_OUTPUT_PP,
            .pull         = EMBR_HAL_GPIO_PULL_NONE,
            .speed        = EMBR_HAL_GPIO_SPEED_HIGH,
            .bInitialHigh = true,
        },
    .lcdRst =
        {
            .port         = EMBR_HAL_GPIO_PORT_A,
            .pin          = 4U, /* PA4: LCD RST */
            .mode         = EMBR_HAL_GPIO_MODE_OUTPUT_PP,
            .pull         = EMBR_HAL_GPIO_PULL_NONE,
            .speed        = EMBR_HAL_GPIO_SPEED_HIGH,
            .bInitialHigh = true,
        },
    .lcdSpi =
        {
            .spi       = EMBR_HAL_SPI_1,
            .prescaler = VMXDECK_BOARD_LCD_SPI_PRESCALER,
            .pinSck =
                {
                    .port      = EMBR_HAL_GPIO_PORT_A,
                    .pin       = 5U, /* PA5: SPI1_SCK */
                    .pull      = EMBR_HAL_GPIO_PULL_NONE,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 5U,
                },
            .pinMosi =
                {
                    .port      = EMBR_HAL_GPIO_PORT_A,
                    .pin       = 7U, /* PA7: SPI1_MOSI */
                    .pull      = EMBR_HAL_GPIO_PULL_NONE,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 5U,
                },
            .dmaTx =
                {
                    .bEnabled = true,
                    .controller =
                        VMXDECK_BOARD_LCD_DMA_CONTROLLER, /* SPI1_TX */
                    .stream  = VMXDECK_BOARD_LCD_DMA_STREAM,
                    .channel = VMXDECK_BOARD_LCD_DMA_CHANNEL,
                    .irqPrio = 7U,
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
    return &kStm32BoardConfig;
}
