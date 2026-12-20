/**
 * @file main_espidf.c
 * @ingroup vmxdeck_bl_firmware
 * @brief The deck's update mode on ESP-IDF: the `factory` app ESP-IDF's
 *        2nd-stage bootloader starts when Embr Boot's boot decision (run
 *        there, with the board's embrBootEspidfConfigure()) picks update
 *        mode. It serves Embr Boot's update protocol over USB CDC with the
 *        bootloader's identity, the boot result handed over in RTC memory.
 */

/* ==== Library Includes ==================================================== */
#include <embr/boot/contract/info_block.h>
#include <embr/boot/core/bl_session.h>
#include <embr/boot/protocol/bl_protocol.h>
#include <vmxdeck/bootloader_board/bl_board.h>
#include <vmxdeck/bootloader_board/bl_bsp.h>
#include <vmxdeck/bootloader_board/bl_platform.h>
#include <vmxdeck/bootloader_board/bl_usb_identity.h>

/* ==== Application Includes ================================================ */
#include "bl_screen.h"

/* ==== System Includes ===================================================== */
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

/* ==== Build Configuration ================================================= */

#ifndef VMXDECK_BL_VERSION
#error "VMXDECK_BL_VERSION must be defined by the build"
#endif

/* ==== Private Variables =================================================== */

static embrBootConfig_t  s_config;
static embrBootSession_t s_session;

/* ==== Entry Point ========================================================= */

void app_main(void);

void
app_main
(
    void
)
{
    static const embrLiteUsbIdentity_t kIdentity = {
        .vid           = VMXDECK_BL_USB_VID,
        .pid           = VMXDECK_BL_USB_PID,
        .bcdDevice     = VMXDECK_BL_USB_BCD_DEVICE,
        .pManufacturer = VMXDECK_BL_USB_MANUFACTURER_STR,
        .pProduct      = VMXDECK_BL_USB_PRODUCT_STR,
        .pSerialPrefix = VMXDECK_BL_USB_SERIAL_PREFIX_STR,
    };
    embrLiteChipWatchdogKick();
    const embrBootBsp_t *pBsp  = embrBootEspidfConfigure(&s_config);
    s_config.bootloaderVersion = VMXDECK_BL_VERSION;
    s_config.capabilities = EMBR_BOOT_CAP_ED25519 | EMBR_BOOT_CAP_RESUME |
                            EMBR_BOOT_CAP_CONSENT | EMBR_BOOT_CAP_CRASH_REPORT;
    embrLiteChipUid(s_config.uid);
    const embrBootHal_t     *pHal     = embrBootPortHal(pBsp, NULL);
    embrBootEspidfHandoff_t *pHandoff = embrBootEspidfHandoff();

    if (!embrLiteClockInit(&pBsp->clock) ||
        !embrLiteUsbStart(&pBsp->usb, &kIdentity))
    {
        /* Nothing to serve: let the watchdog bring us round again (the
         * mailbox counts the resets). */
        for (;;)
        {
            vTaskDelay(1);
        }
    }
    vmxDeckBlScreenStart(pBsp, (uint8_t)pHandoff->boot.reason);
    embrBootSessionInit(
        &s_session, pHal, &s_config, &pHandoff->mailbox, &pHandoff->boot
    );
    uint8_t rx[64];
    for (;;)
    {
        embrLiteChipWatchdogKick();
        const size_t n = embrLiteUsbRead(rx, sizeof(rx));
        if (n > 0U)
        {
            embrBootSessionFeed(&s_session, rx, n);
        }
        if (embrBootSessionPoll(&s_session) == EMBR_BOOT_SESSION_RESET)
        {
            /* Let the last reply leave before the bus goes away. */
            embrLiteClockDelayMs(20U);
            vmxDeckBlScreenStop();
            embrLiteUsbStop();
            embrLiteChipReset();
        }
        if (n == 0U)
        {
            /* Idle: let lower-priority tasks (and ESP-IDF's idle) run. */
            vTaskDelay(1);
        }
    }
}
