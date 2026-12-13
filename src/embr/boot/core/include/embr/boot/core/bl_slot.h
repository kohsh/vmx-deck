/**
 * @file bl_slot.h
 * @ingroup embr_boot_core
 * @brief Reading the app slot: its header, state words and checks, and the
 *        few writes the core makes to its state words.
 */
#pragma once

/* ==== Library Includes ==================================================== */

#include <embr/boot/contract/slot_layout.h>
#include <embr/boot/core/bl_hal.h>
#include <embr/boot/image/image_header.h>

/* ==== Standard Library Includes =========================================== */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Types =============================================================== */

/** @brief What the slot holds, as read now. */
typedef struct embrBootSlot
{
    /** @brief The header as read (magic included). */
    uint8_t header[EMBR_BOOT_IMAGE_HEADER_SIZE];
    /** @brief The magic reads exactly `"EMFW"`. */
    bool bMagic;
    /** @brief The header check without the magic. */
    embrBootImageHeaderVerdict_t verdict;
    /** @brief The `UPLOAD_OPEN` word. */
    embrBootSlotWord_t uploadOpen;
    /** @brief The `CONSENTED` word. */
    embrBootSlotWord_t consented;
    /** @brief Trial words that are not erased (a torn one counts as used). */
    uint8_t trialsUsed;
    /** @brief The `CONFIRMED` word. */
    embrBootSlotWord_t confirmed;
} embrBootSlot_t;

/* ==== Public Function Declarations ======================================== */

/** @brief Address of the body. */
uint32_t embrBootBodyAddress(const embrBootConfig_t *pConfig);

/** @brief The largest body the slot holds. */
uint32_t embrBootMaxBodySize(const embrBootConfig_t *pConfig);

/** @brief The limits uploads are checked against. */
embrBootImageLimits_t embrBootLimits(const embrBootConfig_t *pConfig);

/** @brief Reads the header and state words (not the body). */
void embrBootSlotRead(
    const embrBootHal_t    *pHal,
    const embrBootConfig_t *pConfig,
    embrBootSlot_t         *pSlot
);

/** @brief Reads one state word at slot offset @p offset. */
uint32_t embrBootSlotReadWord(
    const embrBootHal_t    *pHal,
    const embrBootConfig_t *pConfig,
    uint32_t                offset
);

/**
 * @brief Programs @p value at slot offset @p offset and reads it back. Also
 *        used to solidify a word that already reads its value.
 * @return False on a flash error or a read-back mismatch.
 */
bool embrBootSlotProgramWord(
    const embrBootHal_t    *pHal,
    const embrBootConfig_t *pConfig,
    uint32_t                offset,
    uint32_t                value
);

/** @brief True if the body's CRC matches the header's `body_crc`. */
bool embrBootSlotBodyCrcMatches(
    const embrBootHal_t    *pHal,
    const embrBootConfig_t *pConfig,
    const uint8_t           header[EMBR_BOOT_IMAGE_HEADER_SIZE]
);

/**
 * @brief The signature policy of a header: 0 signed by a known key,
 *        1 needs consent, or -1 a bad signature from a known key.
 */
int embrBootSignaturePolicy(
    const embrBootConfig_t *pConfig,
    const uint8_t           header[EMBR_BOOT_IMAGE_HEADER_SIZE]
);

#ifdef __cplusplus
}
#endif
