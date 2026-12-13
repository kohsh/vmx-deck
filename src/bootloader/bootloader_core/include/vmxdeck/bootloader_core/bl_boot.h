/**
 * @file bl_boot.h
 * @ingroup vmxdeck_bootloader_core
 * @brief The fast-path boot decision: jump to the app or enter update mode.
 *
 * Runs at the reset clock before any peripheral but the watchdog, two inputs
 * and the CRC unit has been started. It may program one trial word, solidify
 * a word it acts on, and update the mailbox. See
 * `docs/future_work/usb_bootloader_plan.md` §4.4.
 */
#pragma once

/* ==== Library Includes ==================================================== */

#include <vmxdeck/boot_contract/mailbox.h>
#include <vmxdeck/bootloader_core/bl_hal.h>

/* ==== Standard Library Includes =========================================== */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Types =============================================================== */

/** @brief What the platform should do next. */
typedef enum vmxDeckBlBootAction
{
    /** @brief Jump to the app (vmxDeckBlBootResult_t::stackPointer and ::entry). */
    VMXDECK_BL_BOOT_JUMP = 0,
    /** @brief Start update mode (vmxDeckBlBootResult_t::reason). */
    VMXDECK_BL_BOOT_UPDATE_MODE = 1,
} vmxDeckBlBootAction_t;

/** @brief The boot decision. */
typedef struct vmxDeckBlBootResult
{
    vmxDeckBlBootAction_t action;
    /** @brief Why update mode (#VMXDECK_BL_REASON_NONE for a jump). */
    vmxDeckBlEntryReason_t reason;
    /** @brief The app's initial stack pointer. */
    uint32_t stackPointer;
    /** @brief The app's reset handler (Thumb bit set). */
    uint32_t entry;
    /** @brief The app passed every boot check. */
    bool bAppValid;
    /** @brief The app is confirmed. */
    bool bAppConfirmed;
    /** @brief Trial boots used, after this boot's. */
    uint8_t trialsUsed;
    /** @brief The app's status for `INFO` (#vmxDeckBlAppStatus_t). */
    uint8_t appStatus;
} vmxDeckBlBootResult_t;

/* ==== Public Function Declarations ======================================== */

/**
 * @brief Prepares the mailbox for this boot: an invalid one is replaced by an
 *        empty one, and @p resetCause (`VMXDECK_RESET_*`) is recorded.
 */
void vmxDeckBlMailboxOnReset(vmxDeckMailbox_t *pMailbox, uint32_t resetCause);

/**
 * @brief True if the update button is down now and stays down for the
 *        configured hold time (refreshing the watchdog while it waits).
 */
bool vmxDeckBlButtonHeld(
    const vmxDeckBlHal_t    *pHal,
    const vmxDeckBlConfig_t *pConfig
);

/**
 * @brief Decides this boot. @p pMailbox must have been prepared by
 *        vmxDeckBlMailboxOnReset(); it is updated and sealed.
 */
void vmxDeckBlBoot(
    const vmxDeckBlHal_t    *pHal,
    const vmxDeckBlConfig_t *pConfig,
    vmxDeckMailbox_t        *pMailbox,
    bool                     bButtonHeld,
    vmxDeckBlBootResult_t   *pResult
);

#ifdef __cplusplus
}
#endif
