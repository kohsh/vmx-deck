/**
 * @file stm32g4xx_hal_conf.h
 * @brief STM32CubeG4 HAL configuration for the deck's STM32G4 boards: the HAL
 *        modules it uses, and the clocks it assumes.
 *
 * The HAL reads its configuration from a header of this name. To use another
 * HAL module, define its `HAL_<NAME>_MODULE_ENABLED` and include its header.
 */

#ifndef STM32G4XX_HAL_CONF_H
#define STM32G4XX_HAL_CONF_H

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Modules ============================================================= */

#define HAL_MODULE_ENABLED
#define HAL_CORTEX_MODULE_ENABLED
#define HAL_DMA_MODULE_ENABLED
#define HAL_EXTI_MODULE_ENABLED
#define HAL_FLASH_MODULE_ENABLED
#define HAL_GPIO_MODULE_ENABLED
#define HAL_PCD_MODULE_ENABLED
#define HAL_PWR_MODULE_ENABLED
#define HAL_RCC_MODULE_ENABLED
#define HAL_SPI_MODULE_ENABLED
#define HAL_TIM_MODULE_ENABLED
#define HAL_UART_MODULE_ENABLED

/* ==== Callbacks =========================================================== */

/* Handlers are registered at run time, so the HAL's weak ones stay unused. */
#define USE_HAL_PCD_REGISTER_CALLBACKS  1U
#define USE_HAL_SPI_REGISTER_CALLBACKS  1U
#define USE_HAL_TIM_REGISTER_CALLBACKS  1U
#define USE_HAL_UART_REGISTER_CALLBACKS 1U

/* ==== Clocks (Hz) and Start-Up Timeouts (ms) ============================== */

/* A board with another crystal defines HSE_VALUE on the command line. */
#ifndef HSE_VALUE
#define HSE_VALUE 8000000U
#endif
#ifndef HSE_STARTUP_TIMEOUT
#define HSE_STARTUP_TIMEOUT 100U
#endif
#ifndef HSI_VALUE
#define HSI_VALUE 16000000U
#endif
#ifndef HSI48_VALUE
#define HSI48_VALUE 48000000U
#endif
#ifndef LSE_VALUE
#define LSE_VALUE 32768U
#endif
#ifndef LSE_STARTUP_TIMEOUT
#define LSE_STARTUP_TIMEOUT 5000U
#endif
#ifndef LSI_VALUE
#define LSI_VALUE 32000U
#endif
#ifndef EXTERNAL_CLOCK_VALUE
#define EXTERNAL_CLOCK_VALUE 12288000U
#endif

/* ==== System ============================================================== */

#define VDD_VALUE                3300U /* mV */
#define TICK_INT_PRIORITY        0x0FU /* The lowest. */
#define USE_RTOS                 0U    /* The HAL supports no other value. */
#define PREFETCH_ENABLE          0U
#define INSTRUCTION_CACHE_ENABLE 1U
#define DATA_CACHE_ENABLE        1U
#define USE_SPI_CRC              0U

/* ==== HAL Includes ======================================================== */

/* RCC, GPIO and DMA first: the others use their types. */
#include "stm32g4xx_hal_rcc.h"
#include "stm32g4xx_hal_gpio.h"
#include "stm32g4xx_hal_dma.h"
#include "stm32g4xx_hal_cortex.h"
#include "stm32g4xx_hal_exti.h"
#include "stm32g4xx_hal_flash.h"
#include "stm32g4xx_hal_pcd.h"
#include "stm32g4xx_hal_pwr.h"
#include "stm32g4xx_hal_spi.h"
#include "stm32g4xx_hal_tim.h"
#include "stm32g4xx_hal_uart.h"

/* ==== Parameter Checks ==================================================== */

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *pFile, uint32_t line);
#define assert_param(expr)                                                     \
    ((expr) ? (void)0U : assert_failed((uint8_t *)__FILE__, __LINE__))
#else
#define assert_param(expr) ((void)0U)
#endif

#ifdef __cplusplus
}
#endif

#endif /* STM32G4XX_HAL_CONF_H */
