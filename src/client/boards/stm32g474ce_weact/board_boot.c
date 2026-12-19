/**
 * @file board_boot.c
 * @ingroup vmxdeck_client_firmware
 * @brief The WeAct STM32G474CE's side of the bootloader contract: where the
 *        slot, the info block and the mailbox are (flash_map.cmake), the
 *        STM32G4 port, and the fault hook that records a crash for the
 *        bootloader.
 */

/* ==== Application Includes ================================================ */
#include "board.h"

/* ==== Library Includes ==================================================== */
#include <embr/board/stm32g474ce_weact/board.h>
#include <embr/boot/app/stm32g4/app_port.h>
#include <embr/boot/contract/slot_layout.h>

/* ==== Standard Library Includes =========================================== */
#include <stddef.h>
#include <stdint.h>

/* ==== Private Macros ====================================================== */

/** @brief The mailbox: the top 64 bytes of RAM (flash_map.cmake). */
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
        .pMailbox     = (embrBootMailbox_t *)BOARD_BOOT_MAILBOX_ADDRESS,
        .stateAddress = VMXDECK_FLASH_SLOT_ADDRESS + EMBR_BOOT_SLOT_OFF_STATE,
        .stateWordStride     = 8U,
        .programGranuleBytes = 8U,
        .taskCount           = taskCount,
        .pPort               = embrBootAppStm32g4Port(),
    };
    // NOLINTEND(performance-no-int-to-ptr)

    const bool bManaged = embrBootAppInit(pBoot, &cfg);
    s_pBoot             = pBoot;
    embrBoardWeActG474SetFaultHook(s_onFault);
    return bManaged;
}
