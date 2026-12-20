/**
 * @file board_boot.c
 * @ingroup vmxdeck_client_firmware
 * @brief The Raspberry Pi Pico 2 (RP2350)'s side of the bootloader contract:
 *        dedicated state sector at 0x10010000 (256-byte page granule/stride),
 *        XIP slot at 0x10011000, info block at 0x10000200, mailbox at
 *        0x20081FC0, and the fault hook across both ARM and RISC-V.
 */

/* ==== Application Includes ================================================ */
#include "board.h"

/* ==== Library Includes ==================================================== */
#include <embr/board/rp2350_pico2/board.h>
#include <embr/boot/app/rp2350/app_port.h>

/* ==== Standard Library Includes =========================================== */
#include <stddef.h>
#include <stdint.h>

/* ==== Private Macros ====================================================== */

/** @brief Dedicated 4 KB state sector preceding the XIP app slot. */
#define BOARD_BOOT_STATE_ADDRESS (0x10010000UL)

/** @brief The mailbox: the top 64 bytes of 520 KB SRAM (flash_map.cmake). */
#define BOARD_BOOT_MAILBOX_ADDRESS                                             \
    (VMXDECK_FLASH_RAM_ADDRESS + VMXDECK_FLASH_RAM_SIZE -                      \
     (uint32_t)sizeof(embrBootMailbox_t))

/* ==== Static Variables ==================================================== */

static embrBootApp_t *s_pBoot = NULL;

/* ==== Private Function Implementations ==================================== */

/** @brief Records the fault for the bootloader's crash count, then resets. */
static void
s_onFault
(
    uint32_t faultStatus
)
{
    if (s_pBoot != NULL)
    {
        embrBootAppFaultReset(s_pBoot, faultStatus);
    }
}

/* ==== Public Function Implementations ===================================== */

bool
vmxDeckBoardBootInit
(
    embrBootApp_t *pBoot,
    uint32_t       taskCount
)
{
    // The flash map's addresses are fixed by the hardware and the bootloader.
    // NOLINTBEGIN(performance-no-int-to-ptr)
    const embrBootAppConfig_t cfg = {
        .pSlot = (const void *)VMXDECK_FLASH_SLOT_ADDRESS,
        .pInfoBlock =
            (const embrBootInfoBlock_t *)VMXDECK_FLASH_INFO_BLOCK_ADDRESS,
        .pMailbox            = (embrBootMailbox_t *)BOARD_BOOT_MAILBOX_ADDRESS,
        .stateAddress        = BOARD_BOOT_STATE_ADDRESS,
        .stateWordStride     = 256U,
        .programGranuleBytes = 256U,
        .taskCount           = taskCount,
        .pPort               = embrBootAppRp2350Port(),
    };
    // NOLINTEND(performance-no-int-to-ptr)

    const bool bManaged = embrBootAppInit(pBoot, &cfg);
    s_pBoot             = pBoot;
    embrBoardPico2SetFaultHook(s_onFault);
    return bManaged;
}
