/**
 * @file stm32g4xx_it.c
 * @ingroup vmxdeck_client_firmware
 * @brief WeAct STM32G474CEU6 Core ARM Cortex-M vector bridges forwarding
 *        IRQs to bound HAL/driver targets via `vmxDeckBoardBindIrqTargets()`.
 *
 * Contains zero STM32 headers, zero FreeRTOS headers, and zero dependencies on
 * `vmxdeck::client_core` or `embr::os`.
 */

/* ==== Application Includes ================================================ */
#include "board.h"

/* ==== Library Includes ==================================================== */
#include <embr/drv/serial_uart/serial_uart.h>
#include <embr/drv/serial_usb/serial_usb.h>
#include <embr/drv/st7789/st7789.h>

/* ==== Standard Library Includes =========================================== */
#include <stddef.h>

/* ==== Static Variables ==================================================== */

static vmxDeckBoardIrqTargets_t s_irqTargets = {0};

/* ==== Forward Declarations ================================================ */

/*
 * Forward declarations for ARM Cortex-M weak vector overrides linked by the
 * startup vector table.
 */
// NOLINTBEGIN(readability-identifier-naming,misc-use-internal-linkage)
void TIM6_DAC_IRQHandler(void);
void USART1_IRQHandler(void);
void DMA1_Channel1_IRQHandler(void);
void SPI1_IRQHandler(void);
void USB_LP_IRQHandler(void);
void USB_HP_IRQHandler(void);
// NOLINTEND(readability-identifier-naming,misc-use-internal-linkage)

/* ==== Public Function Implementations ===================================== */

void
vmxDeckBoardBindIrqTargets
(
    const vmxDeckBoardIrqTargets_t *pTargets
)
{
    if (pTargets == NULL)
    {
        s_irqTargets = (vmxDeckBoardIrqTargets_t){0};
        return;
    }
    s_irqTargets = *pTargets;
}

// NOLINTBEGIN(readability-identifier-naming)

void
TIM6_DAC_IRQHandler
(
    void
)
{
    if (s_irqTargets.pTimebase != NULL)
    {
        embrHalTimebaseIrqHandler(s_irqTargets.pTimebase);
    }
}

void
USART1_IRQHandler
(
    void
)
{
    if (s_irqTargets.pSerialUart != NULL)
    {
        embrDrvSerialUartIrqHandler(s_irqTargets.pSerialUart);
    }
}

void
DMA1_Channel1_IRQHandler
(
    void
)
{
    if (s_irqTargets.pDisplay != NULL)
    {
        embrDrvSt7789DmaTxIrqHandler(s_irqTargets.pDisplay);
    }
}

void
SPI1_IRQHandler
(
    void
)
{
    if (s_irqTargets.pDisplay != NULL)
    {
        embrDrvSt7789SpiIrqHandler(s_irqTargets.pDisplay);
    }
}

void
USB_LP_IRQHandler
(
    void
)
{
    if (s_irqTargets.pSerialUsb != NULL)
    {
        embrDrvSerialUsbIrqHandler(s_irqTargets.pSerialUsb);
    }
}

void
USB_HP_IRQHandler
(
    void
)
{
    if (s_irqTargets.pSerialUsb != NULL)
    {
        embrDrvSerialUsbIrqHandler(s_irqTargets.pSerialUsb);
    }
}

// NOLINTEND(readability-identifier-naming)
