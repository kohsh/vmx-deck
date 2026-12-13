/**
 * @file boot_contract.c
 * @brief Mailbox, info block and state word helpers shared by the bootloader
 *        and the apps it starts.
 */

/* ==== Application Includes ================================================ */

#include <embr/boot/contract/info_block.h>
#include <embr/boot/contract/mailbox.h>
#include <embr/boot/contract/slot_layout.h>

/* ==== Library Includes ==================================================== */

#include <embr/boot/image/crc32.h>

/* ==== Standard Library Includes =========================================== */

#include <stddef.h>
#include <string.h>

/* ==== Private Macros ====================================================== */

_Static_assert(sizeof(embrBootMailbox_t) == 64U, "the mailbox is 64 bytes");
_Static_assert(
    offsetof(embrBootMailbox_t, crc) == 60U,
    "the CRC ends the mailbox"
);
_Static_assert(
    sizeof(embrBootInfoBlock_t) == 32U,
    "the info block is 32 bytes"
);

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
    uint32_t       crc    = EMBR_BOOT_IMAGE_CRC32_INIT;
    for (size_t i = 0U; i < count; ++i)
    {
        uint32_t word;
        (void)memcpy(&word, &pBytes[4U * i], sizeof word);
        crc = embrBootImageCrc32Word(crc, word);
    }
    return crc;
}

static uint32_t
mailboxCrc
(
    const embrBootMailbox_t *pMailbox
)
{
    /* The mailbox is all words: CRC every one before the crc field. */
    return contractCrcWords(pMailbox, offsetof(embrBootMailbox_t, crc) / 4U);
}

/* ==== Public Function Implementations ===================================== */

embrBootSlotWord_t
embrBootSlotClassify
(
    uint32_t value,
    uint32_t setValue
)
{
    if (value == EMBR_BOOT_SLOT_WORD_ERASED)
    {
        return EMBR_BOOT_SLOT_WORD_UNSET;
    }
    if (value == setValue)
    {
        return EMBR_BOOT_SLOT_WORD_SET;
    }
    return EMBR_BOOT_SLOT_WORD_TORN;
}

bool
embrBootMailboxIsValid
(
    const embrBootMailbox_t *pMailbox
)
{
    return ((pMailbox->magic == EMBR_BOOT_MAILBOX_MAGIC) &&
            (pMailbox->crc == mailboxCrc(pMailbox))) != 0;
}

void
embrBootMailboxReset
(
    embrBootMailbox_t *pMailbox
)
{
    pMailbox->magic            = EMBR_BOOT_MAILBOX_MAGIC;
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
    embrBootMailboxSeal(pMailbox);
}

void
embrBootMailboxSeal
(
    embrBootMailbox_t *pMailbox
)
{
    pMailbox->crc = mailboxCrc(pMailbox);
}

uint32_t
embrBootInfoBlockComputeCrc
(
    const embrBootInfoBlock_t *pBlock
)
{
    return contractCrcWords(pBlock, offsetof(embrBootInfoBlock_t, crc) / 4U);
}

bool
embrBootInfoBlockIsValid
(
    const embrBootInfoBlock_t *pBlock
)
{
    return ((pBlock->magic == EMBR_BOOT_INFO_BLOCK_MAGIC) &&
            (pBlock->crc == embrBootInfoBlockComputeCrc(pBlock))) != 0;
}
