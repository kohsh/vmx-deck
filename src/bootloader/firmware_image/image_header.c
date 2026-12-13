/**
 * @file image_header.c
 * @brief Firmware image header encoding, decoding and checks.
 */

/* ==== Application Includes ================================================ */

#include <vmxdeck/firmware_image/crc32.h>
#include <vmxdeck/firmware_image/image_header.h>

/* ==== Standard Library Includes =========================================== */

#include <string.h>

/* ==== Private Macros ====================================================== */

_Static_assert(
    VMXDECK_FW_OFF_HEADER_CRC + 4U == VMXDECK_FW_HEADER_SIZE,
    "header_crc ends the header"
);
_Static_assert(
    VMXDECK_FW_OFF_SIGNATURE + VMXDECK_FW_SIGNATURE_SIZE ==
        VMXDECK_FW_OFF_RESERVED_C,
    "signature is followed by reserved_c"
);
_Static_assert(
    VMXDECK_FW_OFF_GIT_SHA + VMXDECK_FW_GIT_SHA_SIZE ==
        VMXDECK_FW_OFF_RESERVED_A,
    "git_sha is followed by reserved_a"
);
_Static_assert(
    VMXDECK_FW_OFF_BODY_HASH + VMXDECK_FW_BODY_HASH_SIZE ==
        VMXDECK_FW_OFF_VERSION,
    "body hash is followed by version"
);
_Static_assert(
    ((VMXDECK_FW_CRC_END - VMXDECK_FW_CRC_BEGIN) % 4U) == 0U,
    "the header CRC covers whole words"
);

/* ==== Public Function Implementations ===================================== */

uint16_t
vmxDeckFwReadU16
(
    const uint8_t *pData
)
{
    return (uint16_t)((uint32_t)pData[0] | ((uint32_t)pData[1] << 8U));
}

uint32_t
vmxDeckFwReadU32
(
    const uint8_t *pData
)
{
    return (uint32_t)pData[0] | ((uint32_t)pData[1] << 8U) |
           ((uint32_t)pData[2] << 16U) | ((uint32_t)pData[3] << 24U);
}

void
vmxDeckFwWriteU16
(
    uint8_t *pData,
    uint16_t value
)
{
    pData[0] = (uint8_t)(value & 0xFFU);
    pData[1] = (uint8_t)((uint32_t)value >> 8U);
}

void
vmxDeckFwWriteU32
(
    uint8_t *pData,
    uint32_t value
)
{
    pData[0] = (uint8_t)(value & 0xFFU);
    pData[1] = (uint8_t)((value >> 8U) & 0xFFU);
    pData[2] = (uint8_t)((value >> 16U) & 0xFFU);
    pData[3] = (uint8_t)((value >> 24U) & 0xFFU);
}

void
vmxDeckFwHeaderEncode
(
    const vmxDeckFwHeader_t *pHeader,
    uint8_t                  pOut[VMXDECK_FW_HEADER_SIZE]
)
{
    (void)memset(pOut, 0xFF, VMXDECK_FW_HEADER_SIZE);
    vmxDeckFwWriteU32(&pOut[VMXDECK_FW_OFF_MAGIC], VMXDECK_FW_MAGIC);
    vmxDeckFwWriteU16(
        &pOut[VMXDECK_FW_OFF_HEADER_VERSION], pHeader->headerVersion
    );
    vmxDeckFwWriteU16(&pOut[VMXDECK_FW_OFF_HEADER_SIZE], pHeader->headerSize);
    vmxDeckFwWriteU32(&pOut[VMXDECK_FW_OFF_BOARD_ID], pHeader->boardId);
    vmxDeckFwWriteU32(&pOut[VMXDECK_FW_OFF_LOAD_ADDRESS], pHeader->loadAddress);
    vmxDeckFwWriteU32(&pOut[VMXDECK_FW_OFF_BODY_SIZE], pHeader->bodySize);
    vmxDeckFwWriteU32(&pOut[VMXDECK_FW_OFF_BODY_CRC], pHeader->bodyCrc);
    (void)memcpy(
        &pOut[VMXDECK_FW_OFF_BODY_HASH], pHeader->bodyHash,
        VMXDECK_FW_BODY_HASH_SIZE
    );
    vmxDeckFwWriteU32(&pOut[VMXDECK_FW_OFF_VERSION], pHeader->version);
    vmxDeckFwWriteU32(
        &pOut[VMXDECK_FW_OFF_SECURITY_COUNTER], pHeader->securityCounter
    );
    vmxDeckFwWriteU16(
        &pOut[VMXDECK_FW_OFF_MIN_PROTOCOL_MINOR], pHeader->minProtocolMinor
    );
    vmxDeckFwWriteU16(&pOut[VMXDECK_FW_OFF_FLAGS], pHeader->flags);
    (void)memcpy(
        &pOut[VMXDECK_FW_OFF_GIT_SHA], pHeader->gitSha, VMXDECK_FW_GIT_SHA_SIZE
    );
    vmxDeckFwWriteU16(
        &pOut[VMXDECK_FW_OFF_SIGNATURE_SCHEME], pHeader->signatureScheme
    );
    pOut[VMXDECK_FW_OFF_KEY_ID] = pHeader->keyId;
    (void)memcpy(
        &pOut[VMXDECK_FW_OFF_SIGNATURE], pHeader->signature,
        VMXDECK_FW_SIGNATURE_SIZE
    );
    vmxDeckFwWriteU32(&pOut[VMXDECK_FW_OFF_HEADER_CRC], pHeader->headerCrc);
}

void
vmxDeckFwHeaderDecode
(
    const uint8_t      pRaw[VMXDECK_FW_HEADER_SIZE],
    vmxDeckFwHeader_t *pHeader
)
{
    pHeader->headerVersion =
        vmxDeckFwReadU16(&pRaw[VMXDECK_FW_OFF_HEADER_VERSION]);
    pHeader->headerSize  = vmxDeckFwReadU16(&pRaw[VMXDECK_FW_OFF_HEADER_SIZE]);
    pHeader->boardId     = vmxDeckFwReadU32(&pRaw[VMXDECK_FW_OFF_BOARD_ID]);
    pHeader->loadAddress = vmxDeckFwReadU32(&pRaw[VMXDECK_FW_OFF_LOAD_ADDRESS]);
    pHeader->bodySize    = vmxDeckFwReadU32(&pRaw[VMXDECK_FW_OFF_BODY_SIZE]);
    pHeader->bodyCrc     = vmxDeckFwReadU32(&pRaw[VMXDECK_FW_OFF_BODY_CRC]);
    (void)memcpy(
        pHeader->bodyHash, &pRaw[VMXDECK_FW_OFF_BODY_HASH],
        VMXDECK_FW_BODY_HASH_SIZE
    );
    pHeader->version = vmxDeckFwReadU32(&pRaw[VMXDECK_FW_OFF_VERSION]);
    pHeader->securityCounter =
        vmxDeckFwReadU32(&pRaw[VMXDECK_FW_OFF_SECURITY_COUNTER]);
    pHeader->minProtocolMinor =
        vmxDeckFwReadU16(&pRaw[VMXDECK_FW_OFF_MIN_PROTOCOL_MINOR]);
    pHeader->flags = vmxDeckFwReadU16(&pRaw[VMXDECK_FW_OFF_FLAGS]);
    (void)memcpy(
        pHeader->gitSha, &pRaw[VMXDECK_FW_OFF_GIT_SHA], VMXDECK_FW_GIT_SHA_SIZE
    );
    pHeader->signatureScheme =
        vmxDeckFwReadU16(&pRaw[VMXDECK_FW_OFF_SIGNATURE_SCHEME]);
    pHeader->keyId = pRaw[VMXDECK_FW_OFF_KEY_ID];
    (void)memcpy(
        pHeader->signature, &pRaw[VMXDECK_FW_OFF_SIGNATURE],
        VMXDECK_FW_SIGNATURE_SIZE
    );
    pHeader->headerCrc = vmxDeckFwReadU32(&pRaw[VMXDECK_FW_OFF_HEADER_CRC]);
}

uint32_t
vmxDeckFwHeaderComputeCrc
(
    const uint8_t pRaw[VMXDECK_FW_HEADER_SIZE]
)
{
    return vmxDeckFwCrc32Update(
        VMXDECK_FW_CRC32_INIT, &pRaw[VMXDECK_FW_CRC_BEGIN],
        VMXDECK_FW_CRC_END - VMXDECK_FW_CRC_BEGIN
    );
}

void
vmxDeckFwHeaderSeal
(
    uint8_t pRaw[VMXDECK_FW_HEADER_SIZE]
)
{
    vmxDeckFwWriteU32(
        &pRaw[VMXDECK_FW_OFF_HEADER_CRC], vmxDeckFwHeaderComputeCrc(pRaw)
    );
}

vmxDeckFwHeaderVerdict_t
vmxDeckFwHeaderCheck
(
    const uint8_t            pRaw[VMXDECK_FW_HEADER_SIZE],
    const vmxDeckFwLimits_t *pLimits,
    bool                     bRequireMagic
)
{
    if (bRequireMagic &&
        (vmxDeckFwReadU32(&pRaw[VMXDECK_FW_OFF_MAGIC]) != VMXDECK_FW_MAGIC))
    {
        return VMXDECK_FW_HEADER_BAD_MAGIC;
    }
    if (vmxDeckFwReadU32(&pRaw[VMXDECK_FW_OFF_HEADER_CRC]) !=
        vmxDeckFwHeaderComputeCrc(pRaw))
    {
        return VMXDECK_FW_HEADER_BAD_CRC;
    }

    vmxDeckFwHeader_t header;
    vmxDeckFwHeaderDecode(pRaw, &header);

    if (header.headerVersion != VMXDECK_FW_HEADER_VERSION)
    {
        return VMXDECK_FW_HEADER_BAD_VERSION;
    }
    if (header.headerSize != VMXDECK_FW_HEADER_SIZE)
    {
        return VMXDECK_FW_HEADER_BAD_SIZE;
    }
    if (header.boardId != pLimits->boardId)
    {
        return VMXDECK_FW_HEADER_WRONG_BOARD;
    }
    if (header.loadAddress != pLimits->loadAddress)
    {
        return VMXDECK_FW_HEADER_BAD_LOAD_ADDRESS;
    }
    if (header.bodySize == 0U)
    {
        return VMXDECK_FW_HEADER_BODY_EMPTY;
    }
    if (header.bodySize > pLimits->maxBodySize)
    {
        return VMXDECK_FW_HEADER_BODY_TOO_LARGE;
    }
    if ((header.bodySize % 4U) != 0U)
    {
        return VMXDECK_FW_HEADER_BODY_UNALIGNED;
    }
    if (header.minProtocolMinor > pLimits->protocolMinor)
    {
        return VMXDECK_FW_HEADER_NEEDS_NEWER_BOOTLOADER;
    }
    if ((header.signatureScheme != VMXDECK_FW_SIG_NONE) &&
        (header.signatureScheme != VMXDECK_FW_SIG_ED25519))
    {
        return VMXDECK_FW_HEADER_UNKNOWN_SIGNATURE_SCHEME;
    }

    return VMXDECK_FW_HEADER_OK;
}
