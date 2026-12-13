/**
 * @file bl_info.h
 * @ingroup embr_boot_protocol
 * @brief The `GET_INFO` response: its fixed prefix and TLVs.
 *
 * The prefix carries its own length, so later minor versions can grow it; a
 * reader takes the fields it knows and skips the rest. TLVs follow it and
 * unknown types are skipped.
 */
#pragma once

/* ==== Library Includes ==================================================== */

#include <embr/boot/protocol/bl_protocol.h>

/* ==== Standard Library Includes =========================================== */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Types =============================================================== */

/** @brief The fields of the `INFO` prefix. */
typedef struct embrBootInfo
{
    uint16_t protocolMajor;
    uint16_t protocolMinor;
    /** @brief Prefix length as sent (64 in v1.0). */
    uint16_t prefixLength;
    uint16_t maxPayload;
    uint32_t capabilities;
    uint32_t bootloaderVersion;
    uint32_t boardId;
    uint8_t  uid[EMBR_BOOT_UID_SIZE];
    uint32_t slotAddress;
    uint32_t slotSize;
    uint32_t stagingAddress;
    uint32_t stagingSize;
    /** @brief #embrBootState_t. */
    uint8_t state;
    /** @brief #embrBootEntryReason_t. */
    uint8_t entryReason;
    /** @brief #embrBootAppStatus_t in the low nibble, trials used in the high nibble. */
    uint8_t appStatus;
    /** @brief #embrBootUploadStatus_t. */
    uint8_t  uploadStatus;
    uint32_t appVersion;
    /** @brief The first 4 bytes of the app's body hash, little-endian. */
    uint32_t appHashPrefix;
    /** @brief Bits 0–7: write-protected sectors; 8–9: BOR level (3 = off); 16–23: RDP byte. */
    uint32_t optionBytes;
} embrBootInfo_t;

/** @brief Called for each TLV by embrBootInfoForEachTlv(). */
typedef void (*embrBootTlvHandler_t)(
    uint8_t        type,
    const uint8_t *pData,
    uint8_t        len,
    void          *pUserData
);

/* ==== Public Function Declarations ======================================== */

/** @brief Writes the 64-byte v1.0 prefix of @p pInfo into @p pOut. */
void embrBootInfoEncodePrefix(
    const embrBootInfo_t *pInfo,
    uint8_t               pOut[EMBR_BOOT_INFO_PREFIX_SIZE]
);

/**
 * @brief Appends one TLV at @p *pLen in @p pOut.
 * @return False (and nothing written) if it doesn't fit in @p outCap.
 */
bool embrBootInfoAppendTlv(
    uint8_t       *pOut,
    size_t         outCap,
    size_t        *pLen,
    uint8_t        type,
    const uint8_t *pData,
    uint8_t        len
);

/**
 * @brief Decodes an `INFO` body (the response payload after its status
 *        byte). Accepts a longer prefix than v1.0's and ignores its extra
 *        bytes.
 * @return False if the body is shorter than the v1.0 prefix or its stated
 *         prefix length.
 */
bool
embrBootInfoDecode(const uint8_t *pData, size_t len, embrBootInfo_t *pInfo);

/**
 * @brief Calls @p handler for each TLV after the prefix.
 * @return False if a TLV runs past the end (the ones before it were delivered).
 */
bool embrBootInfoForEachTlv(
    const uint8_t       *pData,
    size_t               len,
    embrBootTlvHandler_t handler,
    void                *pUserData
);

#ifdef __cplusplus
}
#endif
