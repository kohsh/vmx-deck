/**
 * @file board_config.c
 * @ingroup vmxdeck_client_firmware
 * @brief Immutable WeAct STM32G474CEU6 Core board configuration descriptor.
 *
 * Pin assignments are conflict-free: SWD (PA13/PA14), USB-C FS
 * (PA11/PA12), onboard LED (PC6), onboard KEY button (PC13), BOOT0 (PB8 or
 * dedicated), and the 8 MHz HSE crystal are configured cleanly.
 *
 * | Function                 | Pin(s)                  | Peripheral           |
 * | :----------------------- | :---------------------- | :------------------- |
 * | LCD MOSI / SCK           | PA7 / PA5 (AF5)         | SPI1, TX on DMA1 Ch1 |
 * | LCD RST / DC / CS        | PA4 / PA3 / PA2         | GPIO                 |
 * | LCD backlight            | PA1 (AF1)               | TIM2_CH2 PWM         |
 * | Encoder 1 (nav/mode) A/B | PB6 / PB7 (AF2)         | TIM4 quadrature      |
 * | Encoder 1 switch         | PB8 (active-low)        | GPIO                 |
 * | Encoder 2 (vol/mute) A/B | PB4 / PB5 (AF2)         | TIM3 quadrature      |
 * | Encoder 2 switch         | PB3 (active-low)        | GPIO                 |
 * | USB-C CDC DM / DP        | PA11 / PA12             | USB_FS (PMA)         |
 * | Debug UART TX / RX       | PA9 / PA10 (AF7)        | USART1 115200 8N1    |
 * | Status LED               | PC6 (active-high)       | GPIO                 |
 */

/* ==== Application Includes ================================================ */
#include "board.h"

/* ==== Library Includes ==================================================== */
#include <embr/drv/st7789/display_types.h>
#include <embr/hal/stm32g4/clock.h>

/* ==== Standard Library Includes =========================================== */
#include <stddef.h>

/* ==== Static Constants ==================================================== */

/* 8 MHz HSE -> PLL -> 170 MHz SYSCLK (Range 1 Boost); HSI48 + CRS for USB. */
static const embrHalStm32ClockConfig_t kStm32Clock = {
    .pllM            = 2U,
    .pllN            = 85U,
    .pllP            = 2U,
    .pllQ            = 2U,
    .pllR            = 2U,
    .ahbDiv          = 1U,
    .apb1Div         = 1U,
    .apb2Div         = 1U,
    .flashWaitStates = 4U,
    .voltageScale    = 1U,
    .bUseHsi48Usb    = true,
};

static const vmxDeckBoardConfig_t kStm32G474WeActConfig = {
    .pName           = "STM32G474CE",
    .pBootBanner     = "STM32G474CE boot (170 MHz, RTOS)",
    .pDebugUartLabel = "USART1 115200",

    .clock =
        {
            .sysClkHz       = 170000000U,
            .pBackendConfig = &kStm32Clock,
        },
    .timebase =
        {
            .timerId = 6U, /* TIM6 dedicated HAL tick */
            .tickHz  = 1000U,
        },

    .ledGpio =
        {
            .port         = EMBR_HAL_GPIO_PORT_C,
            .pin          = 6U, /* PC6 onboard LED (active-high) */
            .mode         = EMBR_HAL_GPIO_MODE_OUTPUT_PP,
            .pull         = EMBR_HAL_GPIO_PULL_NONE,
            .speed        = EMBR_HAL_GPIO_SPEED_LOW,
            .bInitialHigh = false,
        },
    .bLedActiveLow = false,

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
            .usb = EMBR_HAL_USB_FS_PMA,
            .pinDm =
                {
                    .port      = EMBR_HAL_GPIO_PORT_A,
                    .pin       = 11U, /* PA11: USB_DM */
                    .pull      = EMBR_HAL_GPIO_PULL_NONE,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 0U,
                },
            .pinDp =
                {
                    .port      = EMBR_HAL_GPIO_PORT_A,
                    .pin       = 12U, /* PA12: USB_DP */
                    .pull      = EMBR_HAL_GPIO_PULL_NONE,
                    .speed     = EMBR_HAL_GPIO_SPEED_VERY_HIGH,
                    .alternate = 0U,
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
            .prescaler = 84U, /* 170 MHz / (84 + 1) = 2 MHz */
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
            .prescaler = EMBR_HAL_SPI_PRESCALER_8, /* 170 MHz / 8 = 21.25 MHz */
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
                    .bEnabled   = true,
                    .controller = 1U, /* DMA1 Channel 1 via DMAMUX1 SPI1_TX */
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
    return &kStm32G474WeActConfig;
}
