/**
 * @file board_params.h
 * @ingroup vmxdeck_client_firmware
 * @brief The WeAct STM32F411CEU6 Black Pill's own values for the STM32 board
 *        package (../stm32_common): its chip, clocks, timers, DMA stream, USB
 *        core and onboard LED. The deck's wiring is the same on every STM32
 *        board (stm32_common/board_config.c).
 *
 * SWD (PA13/PA14), USB-C OTG FS (PA11/PA12), the onboard LED (PC13), the
 * onboard KEY button (PA0), BOOT1 (PB2) and the HSE/LSE crystals are all left
 * untouched by the deck's wiring.
 */
#pragma once

/* ==== Defines ============================================================= */

/** @brief The chip's Embr headers: HAL clocks, bare board, Embr Boot app port. */
#define VMXDECK_BOARD_HAL_CLOCK_HEADER <embr/hal/stm32f4/clock.h>
#define VMXDECK_BOARD_EMBR_BOARD_HEADER                                        \
<embr/board/stm32f411ce_blackpill/board.h>
#define VMXDECK_BOARD_BOOT_APP_PORT_HEADER <embr/boot/app/stm32f4/app_port.h>

/** @brief The board's name and boot banner. */
#define VMXDECK_BOARD_NAME        "STM32F411CE"
#define VMXDECK_BOARD_BOOT_BANNER "STM32F411CE boot (96 MHz, RTOS)"

/** @brief 25 MHz HSE -> PLL -> 96 MHz SYSCLK; 48 MHz APB1 and USB (PLLQ). */
#define VMXDECK_BOARD_SYSCLK_HZ (96000000U)
#define VMXDECK_BOARD_CLOCK_CONFIG                                             \
    {                                                                          \
        .pllM            = 25U,                                                \
        .pllN            = 192U,                                               \
        .pllP            = 2U,                                                 \
        .pllQ            = 4U,                                                 \
        .pllR            = 0U,                                                 \
        .ahbDiv          = 1U,                                                 \
        .apb1Div         = 2U,                                                 \
        .apb2Div         = 1U,                                                 \
        .flashWaitStates = 3U,                                                 \
        .voltageScale    = 1U,                                                 \
        .bUseHsi48Usb    = false,                                              \
    }

/** @brief The HAL tick: TIM11, and its vector. */
#define VMXDECK_BOARD_TICK_TIMER       (11U)
#define VMXDECK_BOARD_TICK_IRQ_HANDLER TIM1_TRG_COM_TIM11_IRQHandler

/** @brief The onboard LED: PC13, active low. */
#define VMXDECK_BOARD_LED_PIN        (13U)
#define VMXDECK_BOARD_LED_ACTIVE_LOW true

/** @brief Encoder 1 (nav/mode) switch on PB8 (active low). */
#define VMXDECK_BOARD_ENC_NAV_SW_PIN (8U)

/** @brief USB-C: OTG FS on PA11/PA12 (AF10), and its vector. */
#define VMXDECK_BOARD_USB             EMBR_HAL_USB_OTG_FS
#define VMXDECK_BOARD_USB_ALTERNATE   (10U)
#define VMXDECK_BOARD_USB_IRQ_HANDLER OTG_FS_IRQHandler

/** @brief TIM2's prescaler for the backlight: 96 MHz / (47 + 1) = 2 MHz. */
#define VMXDECK_BOARD_BACKLIGHT_PRESCALER (47U)

/** @brief SPI1 at PCLK2 / 4, its TX on DMA2 Stream 3 Channel 3, and its
 *         vector. */
#define VMXDECK_BOARD_LCD_SPI_PRESCALER   EMBR_HAL_SPI_PRESCALER_4
#define VMXDECK_BOARD_LCD_DMA_CONTROLLER  (2U)
#define VMXDECK_BOARD_LCD_DMA_STREAM      (3U)
#define VMXDECK_BOARD_LCD_DMA_CHANNEL     (3U)
#define VMXDECK_BOARD_LCD_DMA_IRQ_HANDLER DMA2_Stream3_IRQHandler

/** @brief Embr Boot's state words: 4-byte flash programming. */
#define VMXDECK_BOARD_BOOT_PROGRAM_GRANULE (4U)

/** @brief The chip's Embr Boot app port, and the bare board's fault hook. */
#define VMXDECK_BOARD_BOOT_APP_PORT  embrBootAppStm32f4Port
#define VMXDECK_BOARD_SET_FAULT_HOOK embrBoardBlackPillSetFaultHook
