/**
 * @file board_irqs.c
 * @ingroup vmxdeck_client_firmware
 * @brief Raspberry Pi Pico 2 (RP2350) IRQ target binding stub.
 *
 * `embr::hal_rp2350` registers its own Pico SDK IRQ handlers via
 * `irq_set_exclusive_handler()` on both ARM Cortex-M33 and Hazard3 RISC-V, so
 * no CMSIS/vector-table overrides are needed here.
 */

/* ==== Application Includes ================================================ */
#include "board.h"

/* ==== Public Function Implementations ===================================== */

void
vmxDeckBoardBindIrqTargets
(
    const vmxDeckBoardIrqTargets_t *pTargets
)
{
    (void)pTargets;
}
