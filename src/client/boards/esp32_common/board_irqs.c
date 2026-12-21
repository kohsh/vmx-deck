/**
 * @file board_irqs.c
 * @brief An ESP32 board's IRQ wiring: ESP-IDF's interrupt allocator
 *        dispatches every peripheral interrupt to the handlers hal_espidf
 *        registers, so there are no vector entries to bind.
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
