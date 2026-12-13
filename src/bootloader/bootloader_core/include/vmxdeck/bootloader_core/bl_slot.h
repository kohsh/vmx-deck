/**
 * @file bl_slot.h
 * @ingroup vmxdeck_bootloader_core
 * @brief Reading the app slot: its header, state words and checks, and the
 *        few writes the core makes to its state words.
 */
#pragma once

/* ==== Library Includes ==================================================== */

#include <vmxdeck/boot_contract/slot_layout.h>
#include <vmxdeck/bootloader_core/bl_hal.h>
#include <vmxdeck/firmware_image/image_header.h>

/* ==== Standard Library Includes =========================================== */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Types =============================================================== */

/** @brief What the slot holds, as read now. */
typedef struct vmxDeckBlSlot
{
    /** @brief The header as read (magic included). */
    uint8_t header[VMXDECK_FW_HEADER_SIZE];
    /** @brief The magic reads exactly `"VXFW"`. */
    bool bMagic;
    /** @brief The header check without the magic. */
    vmxDeckFwHeaderVerdict_t verdict;
    /** @brief The `UPLOAD_OPEN` word. */
    vmxDeckSlotWord_t uploadOpen;
    /** @brief The `CONSENTED` word. */
    vmxDeckSlotWord_t consented;
    /** @brief Trial words that are not erased (a torn one counts as used). */
    uint8_t trialsUsed;
    /** @brief The `CONFIRMED` word. */
    vmxDeckSlotWord_t confirmed;
} vmxDeckBlSlot_t;

/* ==== Public Function Declarations ======================================== */

/** @brief Address of the body. */
uint32_t vmxDeckBlBodyAddress(const vmxDeckBlConfig_t *pConfig);

/** @brief The largest body the slot holds. */
uint32_t vmxDeckBlMaxBodySize(const vmxDeckBlConfig_t *pConfig);

/** @brief The limits uploads are checked against. */
vmxDeckFwLimits_t vmxDeckBlLimits(const vmxDeckBlConfig_t *pConfig);

/** @brief Reads the header and state words (not the body). */
void vmxDeckBlSlotRead(
    const vmxDeckBlHal_t    *pHal,
    const vmxDeckBlConfig_t *pConfig,
    vmxDeckBlSlot_t         *pSlot
);

/** @brief Reads one state word at slot offset @p offset. */
uint32_t vmxDeckBlSlotReadWord(
    const vmxDeckBlHal_t    *pHal,
    const vmxDeckBlConfig_t *pConfig,
    uint32_t                 offset
);

/**
 * @brief Programs @p value at slot offset @p offset and reads it back. Also
 *        used to solidify a word that already reads its value.
 * @return False on a flash error or a read-back mismatch.
 */
bool vmxDeckBlSlotProgramWord(
    const vmxDeckBlHal_t    *pHal,
    const vmxDeckBlConfig_t *pConfig,
    uint32_t                 offset,
    uint32_t                 value
);

/** @brief True if the body's CRC matches the header's `body_crc`. */
bool vmxDeckBlSlotBodyCrcMatches(
    const vmxDeckBlHal_t    *pHal,
    const vmxDeckBlConfig_t *pConfig,
    const uint8_t            header[VMXDECK_FW_HEADER_SIZE]
);

/**
 * @brief The signature policy of a header: 0 signed by a known key,
 *        1 needs consent, or -1 a bad signature from a known key.
 */
int vmxDeckBlSignaturePolicy(
    const vmxDeckBlConfig_t *pConfig,
    const uint8_t            header[VMXDECK_FW_HEADER_SIZE]
);

#ifdef __cplusplus
}
#endif
