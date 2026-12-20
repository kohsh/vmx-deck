/**
 * @file board_boot.c
 * @brief Adafruit ESP32-S3 Feather bootloader contract: the slot, the info
 *        block and the state sector are flash offsets read through Embr
 *        Boot's ESP-IDF app port; the mailbox is RTC memory; panics are
 *        recorded by embr::boot_app_espidf (it wraps esp_panic_handler()).
 */

/* ==== Application Includes ================================================ */
#include "board.h"

/* ==== Library Includes ==================================================== */
#include <embr/boot/app/espidf/app_port.h>

/* ==== Standard Library Includes =========================================== */
#include <stddef.h>
#include <stdint.h>

/* ==== Public Function Implementations ===================================== */

bool
vmxDeckBoardBootInit
(
    embrBootApp_t *pBoot,
    uint32_t       taskCount
)
{
    // The slot's flash offset, as the port reads it (not a mapped address).
    // NOLINTBEGIN(performance-no-int-to-ptr)
    const embrBootAppConfig_t cfg = {
        .pSlot = (const void *)VMXDECK_FLASH_SLOT_ADDRESS,
        .pInfoBlock =
            embrBootAppEspidfInfoBlock(VMXDECK_FLASH_INFO_BLOCK_ADDRESS),
        .pMailbox            = embrBootAppEspidfMailbox(),
        .stateAddress        = VMXDECK_FLASH_STATE_ADDRESS,
        .stateWordStride     = 4U,
        .programGranuleBytes = 4U,
        .taskCount           = taskCount,
        .pPort               = embrBootAppEspidfPort(),
    };
    // NOLINTEND(performance-no-int-to-ptr)
    return embrBootAppInit(pBoot, &cfg);
}
