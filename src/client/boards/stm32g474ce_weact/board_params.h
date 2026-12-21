/**
 * @file board_params.h
 * @ingroup vmxdeck_client_firmware
 * @brief The WeAct STM32G474CEU6 Core's own values for the STM32 board
 *        package (../stm32_common): its chip, clocks, timers, DMA channel,
 *        USB core and onboard LED. The deck's wiring is the same on every
 *        STM32 board (stm32_common/board_config.c).
 *
 * SWD (PA13/PA14), USB-C FS (PA11/PA12), the onboard LED (PC6), the onboard
 * KEY button (PC13), BOOT0 (PB8 or dedicated) and the 8 MHz HSE crystal are
 * all left untouched by the deck's wiring.
 */
#pragma once

/* ==== Defines ============================================================= */

/** @brief The chip's Embr headers: HAL clocks, bare board, Embr Boot app port. */
#define VMXDECK_BOARD_HAL_CLOCK_HEADER     <embr/hal/stm32g4/clock.h>
#define VMXDECK_BOARD_EMBR_BOARD_HEADER    <embr/board/stm32g474ce_weact/board.h>
#define VMXDECK_BOARD_BOOT_APP_PORT_HEADER <embr/boot/app/stm32g4/app_port.h>

/** @brief The board's name and boot banner. */
#define VMXDECK_BOARD_NAME        "STM32G474CE"
#define VMXDECK_BOARD_BOOT_BANNER "STM32G474CE boot (170 MHz, RTOS)"

/** @brief 8 MHz HSE -> PLL -> 170 MHz SYSCLK (Range 1 Boost); HSI48 + CRS
 *         for USB. */
#define VMXDECK_BOARD_SYSCLK_HZ (170000000U)
#define VMXDECK_BOARD_CLOCK_CONFIG                                             \
    {                                                                          \
        .pllM            = 2U,                                                 \
        .pllN            = 85U,                                                \
        .pllP            = 2U,                                                 \
        .pllQ            = 2U,                                                 \
        .pllR            = 2U,                                                 \
        .ahbDiv          = 1U,                                                 \
        .apb1Div         = 1U,                                                 \
        .apb2Div         = 1U,                                                 \
        .flashWaitStates = 4U,                                                 \
        .voltageScale    = 1U,                                                 \
        .bUseHsi48Usb    = true,                                               \
    }

/** @brief The HAL tick: TIM6, and its vector. */
#define VMXDECK_BOARD_TICK_TIMER       (6U)
#define VMXDECK_BOARD_TICK_IRQ_HANDLER TIM6_DAC_IRQHandler

/** @brief The onboard LED: PC6, active high. */
#define VMXDECK_BOARD_LED_PIN        (6U)
#define VMXDECK_BOARD_LED_ACTIVE_LOW false

/** @brief Encoder 1 (nav/mode) switch on PB9 (active low). PB8 is BOOT0 with
 *         a 10k pull-down and is not exposed on the WeAct Long header. */
#define VMXDECK_BOARD_ENC_NAV_SW_PIN (9U)

/** @brief USB-C: the USB FS device (PMA) on PA11/PA12 (no alternate
 *         function), and its two vectors. */
#define VMXDECK_BOARD_USB                EMBR_HAL_USB_FS_PMA
#define VMXDECK_BOARD_USB_ALTERNATE      (0U)
#define VMXDECK_BOARD_USB_IRQ_HANDLER    USB_LP_IRQHandler
#define VMXDECK_BOARD_USB_HP_IRQ_HANDLER USB_HP_IRQHandler

/** @brief TIM2's prescaler for the backlight: 170 MHz / (84 + 1) = 2 MHz. */
#define VMXDECK_BOARD_BACKLIGHT_PRESCALER (84U)

/** @brief SPI1 at 170 MHz / 8 = 21.25 MHz, its TX on DMA1 Channel 1 (DMAMUX1
 *         SPI1_TX), and its vector. */
#define VMXDECK_BOARD_LCD_SPI_PRESCALER   EMBR_HAL_SPI_PRESCALER_8
#define VMXDECK_BOARD_LCD_DMA_CONTROLLER  (1U)
#define VMXDECK_BOARD_LCD_DMA_STREAM      (0U)
#define VMXDECK_BOARD_LCD_DMA_CHANNEL     (0U)
#define VMXDECK_BOARD_LCD_DMA_IRQ_HANDLER DMA1_Channel1_IRQHandler

/** @brief Embr Boot's state words: 8-byte (ECC double-word) flash
 *         programming. */
#define VMXDECK_BOARD_BOOT_PROGRAM_GRANULE (8U)

/** @brief The chip's Embr Boot app port, and the bare board's fault hook. */
#define VMXDECK_BOARD_BOOT_APP_PORT  embrBootAppStm32g4Port
#define VMXDECK_BOARD_SET_FAULT_HOOK embrBoardWeActG474SetFaultHook
