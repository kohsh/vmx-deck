/**
 * @file board_irqs.c
 * @ingroup vmxdeck_client_firmware
 * @brief An STM32 board's ARM Cortex-M vector bridges forwarding IRQs to
 *        bound HAL/driver targets via `vmxDeckBoardBindIrqTargets()`: the
 *        HAL tick, USART1, the LCD's SPI1 and its TX DMA, and USB (the
 *        board's board_params.h names the chip's vectors).
 *
 * Contains zero STM32 headers, zero FreeRTOS headers, and zero dependencies on
 * `vmxdeck::client_core` or `embr::os`.
 */

/* ==== Application Includes ================================================ */
#include "board.h"
#include "board_params.h"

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
void VMXDECK_BOARD_TICK_IRQ_HANDLER(void);
void USART1_IRQHandler(void);
void VMXDECK_BOARD_LCD_DMA_IRQ_HANDLER(void);
void SPI1_IRQHandler(void);
void VMXDECK_BOARD_USB_IRQ_HANDLER(void);
#ifdef VMXDECK_BOARD_USB_HP_IRQ_HANDLER
void VMXDECK_BOARD_USB_HP_IRQ_HANDLER(void);
#endif
// NOLINTEND(readability-identifier-naming,misc-use-internal-linkage)

/* ==== Private Function Implementations ==================================== */

/** @brief Forwards a USB interrupt (every USB vector the chip has). */
static inline void
s_serialUsbIrq
(
    void
)
{
    if (s_irqTargets.pSerialUsb != NULL)
    {
        embrDrvSerialUsbIrqHandler(s_irqTargets.pSerialUsb);
    }
}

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
VMXDECK_BOARD_TICK_IRQ_HANDLER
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
VMXDECK_BOARD_LCD_DMA_IRQ_HANDLER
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
VMXDECK_BOARD_USB_IRQ_HANDLER
(
    void
)
{
    s_serialUsbIrq();
}

#ifdef VMXDECK_BOARD_USB_HP_IRQ_HANDLER
void
VMXDECK_BOARD_USB_HP_IRQ_HANDLER
(
    void
)
{
    s_serialUsbIrq();
}
#endif

// NOLINTEND(readability-identifier-naming)
