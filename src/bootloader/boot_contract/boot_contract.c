/**
 * @file boot_contract.c
 * @brief Mailbox, info block and state word helpers shared by the bootloader
 *        and the apps it starts.
 */

/* ==== Application Includes ================================================ */

#include <vmxdeck/boot_contract/info_block.h>
#include <vmxdeck/boot_contract/mailbox.h>
#include <vmxdeck/boot_contract/slot_layout.h>

/* ==== Library Includes ==================================================== */

#include <vmxdeck/firmware_image/crc32.h>

/* ==== Standard Library Includes =========================================== */

#include <stddef.h>
#include <string.h>

/* ==== Private Macros ====================================================== */

_Static_assert(sizeof(vmxDeckMailbox_t) == 64U, "the mailbox is 64 bytes");
_Static_assert(
    offsetof(vmxDeckMailbox_t, crc) == 60U,
    "the CRC ends the mailbox"
);
_Static_assert(sizeof(vmxDeckInfoBlock_t) == 32U, "the info block is 32 bytes");

/* ==== Private Function Implementations ==================================== */

/** @brief CRC of the first @p count words of a structure of words. */
static uint32_t
contractCrcWords
(
    const void *pStruct,
    size_t      count
)
{
    const uint8_t *pBytes = (const uint8_t *)pStruct;
    uint32_t       crc    = VMXDECK_FW_CRC32_INIT;
    for (size_t i = 0U; i < count; ++i)
    {
        uint32_t word;
        (void)memcpy(&word, &pBytes[4U * i], sizeof word);
        crc = vmxDeckFwCrc32Word(crc, word);
    }
    return crc;
}

static uint32_t
mailboxCrc
(
    const vmxDeckMailbox_t *pMailbox
)
{
    /* The mailbox is all words: CRC every one before the crc field. */
    return contractCrcWords(pMailbox, offsetof(vmxDeckMailbox_t, crc) / 4U);
}

/* ==== Public Function Implementations ===================================== */

vmxDeckSlotWord_t
vmxDeckSlotClassify
(
    uint32_t value,
    uint32_t setValue
)
{
    if (value == VMXDECK_SLOT_WORD_ERASED)
    {
        return VMXDECK_SLOT_WORD_UNSET;
    }
    if (value == setValue)
    {
        return VMXDECK_SLOT_WORD_SET;
    }
    return VMXDECK_SLOT_WORD_TORN;
}

bool
vmxDeckMailboxIsValid
(
    const vmxDeckMailbox_t *pMailbox
)
{
    return ((pMailbox->magic == VMXDECK_MAILBOX_MAGIC) &&
            (pMailbox->crc == mailboxCrc(pMailbox))) != 0;
}

void
vmxDeckMailboxReset
(
    vmxDeckMailbox_t *pMailbox
)
{
    pMailbox->magic            = VMXDECK_MAILBOX_MAGIC;
    pMailbox->requests         = 0U;
    pMailbox->crashCount       = 0U;
    pMailbox->resetCause       = 0U;
    pMailbox->lastFault        = 0U;
    pMailbox->faultRecorded    = 0U;
    pMailbox->bootloaderResets = 0U;
    pMailbox->inBootloader     = 0U;
    pMailbox->lastEntryReason  = 0U;
    for (size_t i = 0U;
         i < (sizeof pMailbox->reserved / sizeof pMailbox->reserved[0]); ++i)
    {
        pMailbox->reserved[i] = 0U;
    }
    vmxDeckMailboxSeal(pMailbox);
}

void
vmxDeckMailboxSeal
(
    vmxDeckMailbox_t *pMailbox
)
{
    pMailbox->crc = mailboxCrc(pMailbox);
}

uint32_t
vmxDeckInfoBlockComputeCrc
(
    const vmxDeckInfoBlock_t *pBlock
)
{
    return contractCrcWords(pBlock, offsetof(vmxDeckInfoBlock_t, crc) / 4U);
}

bool
vmxDeckInfoBlockIsValid
(
    const vmxDeckInfoBlock_t *pBlock
)
{
    return ((pBlock->magic == VMXDECK_INFO_BLOCK_MAGIC) &&
            (pBlock->crc == vmxDeckInfoBlockComputeCrc(pBlock))) != 0;
}
