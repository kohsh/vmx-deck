/**
 * @file bl_bsp.c
 * @ingroup vmxdeck_bootloader_board
 * @brief An ESP32 board's Embr Boot BSP and boot configuration,
 *        shared by ESP-IDF's 2nd-stage bootloader (the boot decision) and
 *        update mode (the `factory` app).
 */

/* ==== Library Includes ==================================================== */

#include <embr/boot/port/espidf/bootloader.h>

/* ==== Application Includes ================================================ */

#include <vmxdeck/bootloader/bl_keys.h>
#include <vmxdeck/bootloader_board/bl_board.h>
#include <vmxdeck/bootloader_board/bl_bsp.h>

/* ==== Standard Library Includes =========================================== */

#include <stddef.h>

/* ==== Public Function Implementations ===================================== */

const embrBootBsp_t *
vmxDeckBlBsp
(
    void
)
{
    static embrBootBsp_t bsp;
    if (bsp.pLayout == NULL)
    {
        bsp = (embrBootBsp_t){
            .pLayout = vmxDeckBlBoardLayout(),
            /* ESP-IDF has set the clocks up (0: the running frequency). */
            .clock = {.cpuHz = 0U},
            /* The VOL knob's switch (encoder 2), active low. */
            .button = {.pin = {VMXDECK_BL_BUTTON_PIN}, .bActiveLow = true},
            /* The board's USB OTG core (run at full speed). */
            .usb = {.irqLevel = 1U},
        };
    }
    return &bsp;
}

const embrBootBsp_t *
embrBootEspidfConfigure
(
    embrBootConfig_t *pConfig
)
{
    const embrBootBsp_t *pBsp = vmxDeckBlBsp();
    embrBootConfigDefaults(pConfig, pBsp->pLayout);
    pConfig->boardId = VMXDECK_BL_BOARD_ID;
    /* No brown-out option bytes to check on an ESP32. */
    pConfig->bRequireBor = false;
    vmxDeckBlConfigureKeys(pConfig);
    return pBsp;
}
