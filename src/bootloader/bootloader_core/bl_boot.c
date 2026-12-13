/**
 * @file bl_boot.c
 * @brief The fast-path boot decision.
 */

/* ==== Application Includes ================================================ */

#include <vmxdeck/bootloader_core/bl_boot.h>
#include <vmxdeck/bootloader_core/bl_slot.h>

/* ==== Private Function Implementations ==================================== */

static void
bootEnterUpdateMode
(
    vmxDeckBlBootResult_t *pResult,
    vmxDeckBlEntryReason_t reason,
    uint32_t               appStatus
)
{
    pResult->action    = VMXDECK_BL_BOOT_UPDATE_MODE;
    pResult->reason    = reason;
    pResult->appStatus = (uint8_t)appStatus;
}

/** @brief The app's vector table makes sense: stack in RAM, entry in the body. */
static bool
bootVectorsValid
(
    const vmxDeckBlHal_t    *pHal,
    const vmxDeckBlConfig_t *pConfig,
    uint32_t                 bodySize,
    vmxDeckBlBootResult_t   *pResult
)
{
    uint8_t        vectors[8];
    const uint32_t body = vmxDeckBlBodyAddress(pConfig);
    pHal->flashRead(pHal->pCtx, body, vectors, sizeof vectors);
    const uint32_t sp           = vmxDeckFwReadU32(&vectors[0]);
    const uint32_t entry        = vmxDeckFwReadU32(&vectors[4]);
    const uint32_t entryAddress = entry & ~1UL;

    if ((bodySize < sizeof vectors) || (sp <= pConfig->pLayout->ramStart) ||
        (sp > pConfig->pLayout->mailboxAddress) || ((sp & 7U) != 0U) ||
        ((entry & 1U) == 0U) || (entryAddress < body) ||
        (entryAddress >= (body + bodySize)))
    {
        return false;
    }
    pResult->stackPointer = sp;
    pResult->entry        = entry;
    return true;
}

/* ==== Public Function Implementations ===================================== */

void
vmxDeckBlMailboxOnReset
(
    vmxDeckMailbox_t *pMailbox,
    uint32_t          resetCause
)
{
    if (((resetCause & VMXDECK_RESET_POWER) != 0U) ||
        !vmxDeckMailboxIsValid(pMailbox))
    {
        vmxDeckMailboxReset(pMailbox);
    }
    if ((pMailbox->inBootloader != 0U) &&
        ((resetCause & VMXDECK_RESET_WATCHDOG) != 0U))
    {
        pMailbox->bootloaderResets++;
    }
    pMailbox->resetCause = resetCause;
    vmxDeckMailboxSeal(pMailbox);
}

bool
vmxDeckBlButtonHeld
(
    const vmxDeckBlHal_t    *pHal,
    const vmxDeckBlConfig_t *pConfig
)
{
    if (!pHal->buttonDown(pHal->pCtx))
    {
        return false;
    }
    const uint32_t start = pHal->nowMs(pHal->pCtx);
    while ((pHal->nowMs(pHal->pCtx) - start) < pConfig->buttonHoldMs)
    {
        pHal->watchdogKick(pHal->pCtx);
        if (!pHal->buttonDown(pHal->pCtx))
        {
            return false;
        }
    }
    return true;
}

void
vmxDeckBlBoot
(
    const vmxDeckBlHal_t    *pHal,
    const vmxDeckBlConfig_t *pConfig,
    vmxDeckMailbox_t        *pMailbox,
    bool                     bButtonHeld,
    vmxDeckBlBootResult_t   *pResult
)
{
    *pResult        = (vmxDeckBlBootResult_t){0};
    pResult->action = VMXDECK_BL_BOOT_UPDATE_MODE;

    /* A crash of the app that ran before this reset: a watchdog reset or a
     * lockup outside the bootloader, or a fault the app's handler recorded. */
    const bool bAppCrashed =
        ((pMailbox->inBootloader == 0U) &&
         (((pMailbox->resetCause &
            (VMXDECK_RESET_WATCHDOG | VMXDECK_RESET_LOCKUP)) != 0U) ||
          (pMailbox->faultRecorded != 0U))) != 0;
    pMailbox->faultRecorded = 0U;

    vmxDeckBlSlot_t slot;
    vmxDeckBlSlotRead(pHal, pConfig, &slot);
    pResult->trialsUsed = slot.trialsUsed;

    const uint32_t bodySize =
        vmxDeckFwReadU32(&slot.header[VMXDECK_FW_OFF_BODY_SIZE]);
    if (!slot.bMagic)
    {
        if (slot.uploadOpen == VMXDECK_SLOT_WORD_SET)
        {
            bootEnterUpdateMode(
                pResult, VMXDECK_BL_REASON_UNFINISHED, VMXDECK_BL_APP_UNFINISHED
            );
        }
        else
        {
            bootEnterUpdateMode(
                pResult, VMXDECK_BL_REASON_NO_APP, VMXDECK_BL_APP_NONE
            );
        }
    }
    else if ((slot.verdict != VMXDECK_FW_HEADER_OK) ||
             !vmxDeckBlSlotBodyCrcMatches(pHal, pConfig, slot.header) ||
             !bootVectorsValid(pHal, pConfig, bodySize, pResult))
    {
        bootEnterUpdateMode(
            pResult, VMXDECK_BL_REASON_CORRUPT, VMXDECK_BL_APP_CORRUPT
        );
    }
    else
    {
        pResult->bAppValid = true;
        /* A torn CONFIRMED counts as set: the app only writes it once healthy. */
        pResult->bAppConfirmed = slot.confirmed != VMXDECK_SLOT_WORD_UNSET;
        if (pResult->bAppConfirmed)
        {
            pResult->appStatus = (uint8_t)VMXDECK_BL_APP_CONFIRMED;
        }
        else
        {
            pResult->appStatus =
                (uint8_t)((uint32_t)VMXDECK_BL_APP_UNCONFIRMED |
                          ((uint32_t)slot.trialsUsed << 4U));
        }
    }

    if (pResult->bAppConfirmed && bAppCrashed)
    {
        pMailbox->crashCount++;
    }

    /* Requests and the button take precedence over starting the app. */
    if ((pMailbox->requests & VMXDECK_MAILBOX_REQ_ENTER_BOOTLOADER) != 0U)
    {
        pMailbox->requests &= ~VMXDECK_MAILBOX_REQ_ENTER_BOOTLOADER;
        pResult->action     = VMXDECK_BL_BOOT_UPDATE_MODE;
        pResult->reason     = VMXDECK_BL_REASON_REQUESTED;
    }
    else if (bButtonHeld)
    {
        pResult->action = VMXDECK_BL_BOOT_UPDATE_MODE;
        pResult->reason = VMXDECK_BL_REASON_BUTTON;
    }
    else if (!pResult->bAppValid)
    {
        /* The reason was set above. */
    }
    else if (pResult->bAppConfirmed)
    {
        if (slot.confirmed == VMXDECK_SLOT_WORD_TORN)
        {
            (void)vmxDeckBlSlotProgramWord(
                pHal, pConfig, VMXDECK_SLOT_OFF_CONFIRMED,
                VMXDECK_SLOT_SET_CONFIRMED
            );
        }
        if (pMailbox->crashCount >= VMXDECK_MAILBOX_CRASH_LIMIT)
        {
            bootEnterUpdateMode(
                pResult, VMXDECK_BL_REASON_CRASH_LOOP, VMXDECK_BL_APP_CRASH_LOOP
            );
        }
        else
        {
            pResult->action = VMXDECK_BL_BOOT_JUMP;
        }
    }
    else if (slot.trialsUsed >= VMXDECK_SLOT_TRIALS)
    {
        bootEnterUpdateMode(
            pResult, VMXDECK_BL_REASON_FAILED_TRIALS,
            (uint32_t)VMXDECK_BL_APP_FAILED_TRIALS | (VMXDECK_SLOT_TRIALS << 4U)
        );
    }
    else
    {
        /* Solidify the magic (a cut FINISH may have left it weak), then burn
         * the next trial before running the app. */
        const bool bProgrammed =
            (vmxDeckBlSlotProgramWord(
                 pHal, pConfig, VMXDECK_FW_OFF_MAGIC, VMXDECK_FW_MAGIC
             ) &&
             vmxDeckBlSlotProgramWord(
                 pHal, pConfig,
                 VMXDECK_SLOT_OFF_TRIAL0 + (4U * slot.trialsUsed),
                 VMXDECK_SLOT_SET_TRIAL + slot.trialsUsed
             )) != 0;
        if (bProgrammed)
        {
            pResult->trialsUsed = (uint8_t)(slot.trialsUsed + 1U);
            pResult->action     = VMXDECK_BL_BOOT_JUMP;
        }
        else
        {
            bootEnterUpdateMode(
                pResult, VMXDECK_BL_REASON_CORRUPT, VMXDECK_BL_APP_CORRUPT
            );
        }
    }

    if (pResult->action == VMXDECK_BL_BOOT_JUMP)
    {
        pResult->reason        = VMXDECK_BL_REASON_NONE;
        pMailbox->inBootloader = 0U;
    }
    else
    {
        pMailbox->inBootloader    = 1U;
        pMailbox->lastEntryReason = (uint32_t)pResult->reason;
    }
    vmxDeckMailboxSeal(pMailbox);
}
