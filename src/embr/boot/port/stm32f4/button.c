/**
 * @file button.c
 * @ingroup embr_boot_port_stm32f4
 * @brief The update button on a GPIO input.
 */

/* ==== Application Includes ================================================ */
#include "pin.h"
#include <embr/boot/port/stm32f4/button.h>

/* ==== Public Function Implementations ===================================== */

void
embrBootPortButtonInit
(
    const embrBootButton_t *pButton
)
{
    embrBootPinInput(pButton->pin, pButton->bActiveLow);
}

bool
embrBootPortButtonDown
(
    const embrBootButton_t *pButton
)
{
    return embrBootPinRead(pButton->pin) != pButton->bActiveLow;
}

void
embrBootPortButtonRelease
(
    const embrBootButton_t *pButton
)
{
    embrBootPinRelease(pButton->pin);
}
