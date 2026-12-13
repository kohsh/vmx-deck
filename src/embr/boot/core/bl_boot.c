/**
 * @file bl_boot.c
 * @brief The fast-path boot decision.
 */

/* ==== Application Includes ================================================ */

#include <embr/boot/core/bl_boot.h>
#include <embr/boot/core/bl_slot.h>

/* ==== Private Function Implementations ==================================== */

static void
bootEnterUpdateMode
(
    embrBootBootResult_t *pResult,
    embrBootEntryReason_t reason,
    uint32_t              appStatus
)
{
    pResult->action    = EMBR_BOOT_BOOT_UPDATE_MODE;
    pResult->reason    = reason;
    pResult->appStatus = (uint8_t)appStatus;
}

/** @brief The app's vector table makes sense: stack in RAM, entry in the body. */
static bool
bootVectorsValid
(
    const embrBootHal_t    *pHal,
    const embrBootConfig_t *pConfig,
    uint32_t                bodySize,
    embrBootBootResult_t   *pResult
)
{
    uint8_t        vectors[8];
    const uint32_t body = embrBootBodyAddress(pConfig);
    pHal->flashRead(pHal->pCtx, body, vectors, sizeof vectors);
    const uint32_t sp           = embrBootImageReadU32(&vectors[0]);
    const uint32_t entry        = embrBootImageReadU32(&vectors[4]);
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
embrBootMailboxOnReset
(
    embrBootMailbox_t *pMailbox,
    uint32_t           resetCause
)
{
    if (((resetCause & EMBR_BOOT_RESET_POWER) != 0U) ||
        !embrBootMailboxIsValid(pMailbox))
    {
        embrBootMailboxReset(pMailbox);
    }
    if ((pMailbox->inBootloader != 0U) &&
        ((resetCause & EMBR_BOOT_RESET_WATCHDOG) != 0U))
    {
        pMailbox->bootloaderResets++;
    }
    pMailbox->resetCause = resetCause;
    embrBootMailboxSeal(pMailbox);
}

bool
embrBootButtonHeld
(
    const embrBootHal_t    *pHal,
    const embrBootConfig_t *pConfig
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
embrBootBoot
(
    const embrBootHal_t    *pHal,
    const embrBootConfig_t *pConfig,
    embrBootMailbox_t      *pMailbox,
    bool                    bButtonHeld,
    embrBootBootResult_t   *pResult
)
{
    *pResult        = (embrBootBootResult_t){0};
    pResult->action = EMBR_BOOT_BOOT_UPDATE_MODE;

    /* A crash of the app that ran before this reset: a watchdog reset or a
     * lockup outside the bootloader, or a fault the app's handler recorded. */
    const bool bAppCrashed =
        ((pMailbox->inBootloader == 0U) &&
         (((pMailbox->resetCause &
            (EMBR_BOOT_RESET_WATCHDOG | EMBR_BOOT_RESET_LOCKUP)) != 0U) ||
          (pMailbox->faultRecorded != 0U))) != 0;
    pMailbox->faultRecorded = 0U;

    embrBootSlot_t slot;
    embrBootSlotRead(pHal, pConfig, &slot);
    pResult->trialsUsed = slot.trialsUsed;

    const uint32_t bodySize =
        embrBootImageReadU32(&slot.header[EMBR_BOOT_IMAGE_OFF_BODY_SIZE]);
    if (!slot.bMagic)
    {
        if (slot.uploadOpen == EMBR_BOOT_SLOT_WORD_SET)
        {
            bootEnterUpdateMode(
                pResult, EMBR_BOOT_REASON_UNFINISHED, EMBR_BOOT_APP_UNFINISHED
            );
        }
        else
        {
            bootEnterUpdateMode(
                pResult, EMBR_BOOT_REASON_NO_APP, EMBR_BOOT_APP_NONE
            );
        }
    }
    else if ((slot.verdict != EMBR_BOOT_IMAGE_HEADER_OK) ||
             !embrBootSlotBodyCrcMatches(pHal, pConfig, slot.header) ||
             !bootVectorsValid(pHal, pConfig, bodySize, pResult))
    {
        bootEnterUpdateMode(
            pResult, EMBR_BOOT_REASON_CORRUPT, EMBR_BOOT_APP_CORRUPT
        );
    }
    else
    {
        pResult->bAppValid = true;
        /* A torn CONFIRMED counts as set: the app only writes it once healthy. */
        pResult->bAppConfirmed = slot.confirmed != EMBR_BOOT_SLOT_WORD_UNSET;
        if (pResult->bAppConfirmed)
        {
            pResult->appStatus = (uint8_t)EMBR_BOOT_APP_CONFIRMED;
        }
        else
        {
            pResult->appStatus = (uint8_t)((uint32_t)EMBR_BOOT_APP_UNCONFIRMED |
                                           ((uint32_t)slot.trialsUsed << 4U));
        }
    }

    if (pResult->bAppConfirmed && bAppCrashed)
    {
        pMailbox->crashCount++;
    }

    /* Requests and the button take precedence over starting the app. */
    if ((pMailbox->requests & EMBR_BOOT_MAILBOX_REQ_ENTER_BOOTLOADER) != 0U)
    {
        pMailbox->requests &= ~EMBR_BOOT_MAILBOX_REQ_ENTER_BOOTLOADER;
        pResult->action     = EMBR_BOOT_BOOT_UPDATE_MODE;
        pResult->reason     = EMBR_BOOT_REASON_REQUESTED;
    }
    else if (bButtonHeld)
    {
        pResult->action = EMBR_BOOT_BOOT_UPDATE_MODE;
        pResult->reason = EMBR_BOOT_REASON_BUTTON;
    }
    else if (!pResult->bAppValid)
    {
        /* The reason was set above. */
    }
    else if (pResult->bAppConfirmed)
    {
        if (slot.confirmed == EMBR_BOOT_SLOT_WORD_TORN)
        {
            (void)embrBootSlotProgramWord(
                pHal, pConfig, EMBR_BOOT_SLOT_OFF_CONFIRMED,
                EMBR_BOOT_SLOT_SET_CONFIRMED
            );
        }
        if (pMailbox->crashCount >= EMBR_BOOT_MAILBOX_CRASH_LIMIT)
        {
            bootEnterUpdateMode(
                pResult, EMBR_BOOT_REASON_CRASH_LOOP, EMBR_BOOT_APP_CRASH_LOOP
            );
        }
        else
        {
            pResult->action = EMBR_BOOT_BOOT_JUMP;
        }
    }
    else if (slot.trialsUsed >= EMBR_BOOT_SLOT_TRIALS)
    {
        bootEnterUpdateMode(
            pResult, EMBR_BOOT_REASON_FAILED_TRIALS,
            (uint32_t)EMBR_BOOT_APP_FAILED_TRIALS |
                (EMBR_BOOT_SLOT_TRIALS << 4U)
        );
    }
    else
    {
        /* Solidify the magic (a cut FINISH may have left it weak), then burn
         * the next trial before running the app. */
        const bool bProgrammed =
            (embrBootSlotProgramWord(
                 pHal, pConfig, EMBR_BOOT_IMAGE_OFF_MAGIC, EMBR_BOOT_IMAGE_MAGIC
             ) &&
             embrBootSlotProgramWord(
                 pHal, pConfig,
                 EMBR_BOOT_SLOT_OFF_TRIAL0 + (4U * slot.trialsUsed),
                 EMBR_BOOT_SLOT_SET_TRIAL + slot.trialsUsed
             )) != 0;
        if (bProgrammed)
        {
            pResult->trialsUsed = (uint8_t)(slot.trialsUsed + 1U);
            pResult->action     = EMBR_BOOT_BOOT_JUMP;
        }
        else
        {
            bootEnterUpdateMode(
                pResult, EMBR_BOOT_REASON_CORRUPT, EMBR_BOOT_APP_CORRUPT
            );
        }
    }

    if (pResult->action == EMBR_BOOT_BOOT_JUMP)
    {
        pResult->reason        = EMBR_BOOT_REASON_NONE;
        pMailbox->inBootloader = 0U;
    }
    else
    {
        pMailbox->inBootloader    = 1U;
        pMailbox->lastEntryReason = (uint32_t)pResult->reason;
    }
    embrBootMailboxSeal(pMailbox);
}
