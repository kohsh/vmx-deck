/**
 * @file bl_info.h
 * @ingroup vmxdeck_bootloader_protocol
 * @brief The `GET_INFO` response: its fixed prefix and TLVs.
 *
 * The prefix carries its own length, so later minor versions can grow it; a
 * reader takes the fields it knows and skips the rest. TLVs follow it and
 * unknown types are skipped.
 */
#pragma once

/* ==== Library Includes ==================================================== */

#include <vmxdeck/bootloader_protocol/bl_protocol.h>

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
typedef struct vmxDeckBlInfo
{
    uint16_t protocolMajor;
    uint16_t protocolMinor;
    /** @brief Prefix length as sent (64 in v1.0). */
    uint16_t prefixLength;
    uint16_t maxPayload;
    uint32_t capabilities;
    uint32_t bootloaderVersion;
    uint32_t boardId;
    uint8_t  uid[VMXDECK_BL_UID_SIZE];
    uint32_t slotAddress;
    uint32_t slotSize;
    uint32_t stagingAddress;
    uint32_t stagingSize;
    /** @brief #vmxDeckBlState_t. */
    uint8_t state;
    /** @brief #vmxDeckBlEntryReason_t. */
    uint8_t entryReason;
    /** @brief #vmxDeckBlAppStatus_t in the low nibble, trials used in the high nibble. */
    uint8_t appStatus;
    /** @brief #vmxDeckBlUploadStatus_t. */
    uint8_t  uploadStatus;
    uint32_t appVersion;
    /** @brief The first 4 bytes of the app's body hash, little-endian. */
    uint32_t appHashPrefix;
    /** @brief Bits 0–7: write-protected sectors; 8–9: BOR level (3 = off); 16–23: RDP byte. */
    uint32_t optionBytes;
} vmxDeckBlInfo_t;

/** @brief Called for each TLV by vmxDeckBlInfoForEachTlv(). */
typedef void (*vmxDeckBlTlvHandler_t)(
    uint8_t        type,
    const uint8_t *pData,
    uint8_t        len,
    void          *pUserData
);

/* ==== Public Function Declarations ======================================== */

/** @brief Writes the 64-byte v1.0 prefix of @p pInfo into @p pOut. */
void vmxDeckBlInfoEncodePrefix(
    const vmxDeckBlInfo_t *pInfo,
    uint8_t                pOut[VMXDECK_BL_INFO_PREFIX_SIZE]
);

/**
 * @brief Appends one TLV at @p *pLen in @p pOut.
 * @return False (and nothing written) if it doesn't fit in @p outCap.
 */
bool vmxDeckBlInfoAppendTlv(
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
vmxDeckBlInfoDecode(const uint8_t *pData, size_t len, vmxDeckBlInfo_t *pInfo);

/**
 * @brief Calls @p handler for each TLV after the prefix.
 * @return False if a TLV runs past the end (the ones before it were delivered).
 */
bool vmxDeckBlInfoForEachTlv(
    const uint8_t        *pData,
    size_t                len,
    vmxDeckBlTlvHandler_t handler,
    void                 *pUserData
);

#ifdef __cplusplus
}
#endif
