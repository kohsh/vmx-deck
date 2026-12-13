/**
 * @file bl_boot.h
 * @ingroup embr_boot_core
 * @brief The fast-path boot decision: jump to the app or enter update mode.
 *
 * Runs at the reset clock before any peripheral but the watchdog, two inputs
 * and the CRC unit has been started. It may program one trial word, solidify
 * a word it acts on, and update the mailbox. See
 * `docs/future_work/usb_bootloader_plan.md` §4.4.
 */
#pragma once

/* ==== Library Includes ==================================================== */

#include <embr/boot/contract/mailbox.h>
#include <embr/boot/core/bl_hal.h>

/* ==== Standard Library Includes =========================================== */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Types =============================================================== */

/** @brief What the platform should do next. */
typedef enum embrBootBootAction
{
    /** @brief Jump to the app (embrBootBootResult_t::stackPointer and ::entry). */
    EMBR_BOOT_BOOT_JUMP = 0,
    /** @brief Start update mode (embrBootBootResult_t::reason). */
    EMBR_BOOT_BOOT_UPDATE_MODE = 1,
} embrBootBootAction_t;

/** @brief The boot decision. */
typedef struct embrBootBootResult
{
    embrBootBootAction_t action;
    /** @brief Why update mode (#EMBR_BOOT_REASON_NONE for a jump). */
    embrBootEntryReason_t reason;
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
    /** @brief The app's status for `INFO` (#embrBootAppStatus_t). */
    uint8_t appStatus;
} embrBootBootResult_t;

/* ==== Public Function Declarations ======================================== */

/**
 * @brief Prepares the mailbox for this boot: an invalid one is replaced by an
 *        empty one, and @p resetCause (`EMBR_BOOT_RESET_*`) is recorded.
 */
void embrBootMailboxOnReset(embrBootMailbox_t *pMailbox, uint32_t resetCause);

/**
 * @brief True if the update button is down now and stays down for the
 *        configured hold time (refreshing the watchdog while it waits).
 */
bool
embrBootButtonHeld(const embrBootHal_t *pHal, const embrBootConfig_t *pConfig);

/**
 * @brief Decides this boot. @p pMailbox must have been prepared by
 *        embrBootMailboxOnReset(); it is updated and sealed.
 */
void embrBootBoot(
    const embrBootHal_t    *pHal,
    const embrBootConfig_t *pConfig,
    embrBootMailbox_t      *pMailbox,
    bool                    bButtonHeld,
    embrBootBootResult_t   *pResult
);

#ifdef __cplusplus
}
#endif
