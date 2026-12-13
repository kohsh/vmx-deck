/**
 * @file image_header.c
 * @brief Firmware image header encoding, decoding and checks.
 */

/* ==== Application Includes ================================================ */

#include <embr/boot/image/crc32.h>
#include <embr/boot/image/image_header.h>

/* ==== Standard Library Includes =========================================== */

#include <string.h>

/* ==== Private Macros ====================================================== */

_Static_assert(
    EMBR_BOOT_IMAGE_OFF_HEADER_CRC + 4U == EMBR_BOOT_IMAGE_HEADER_SIZE,
    "header_crc ends the header"
);
_Static_assert(
    EMBR_BOOT_IMAGE_OFF_SIGNATURE + EMBR_BOOT_IMAGE_SIGNATURE_SIZE ==
        EMBR_BOOT_IMAGE_OFF_RESERVED_C,
    "signature is followed by reserved_c"
);
_Static_assert(
    EMBR_BOOT_IMAGE_OFF_GIT_SHA + EMBR_BOOT_IMAGE_GIT_SHA_SIZE ==
        EMBR_BOOT_IMAGE_OFF_RESERVED_A,
    "git_sha is followed by reserved_a"
);
_Static_assert(
    EMBR_BOOT_IMAGE_OFF_BODY_HASH + EMBR_BOOT_IMAGE_BODY_HASH_SIZE ==
        EMBR_BOOT_IMAGE_OFF_VERSION,
    "body hash is followed by version"
);
_Static_assert(
    ((EMBR_BOOT_IMAGE_CRC_END - EMBR_BOOT_IMAGE_CRC_BEGIN) % 4U) == 0U,
    "the header CRC covers whole words"
);

/* ==== Public Function Implementations ===================================== */

uint16_t
embrBootImageReadU16
(
    const uint8_t *pData
)
{
    return (uint16_t)((uint32_t)pData[0] | ((uint32_t)pData[1] << 8U));
}

uint32_t
embrBootImageReadU32
(
    const uint8_t *pData
)
{
    return (uint32_t)pData[0] | ((uint32_t)pData[1] << 8U) |
           ((uint32_t)pData[2] << 16U) | ((uint32_t)pData[3] << 24U);
}

void
embrBootImageWriteU16
(
    uint8_t *pData,
    uint16_t value
)
{
    pData[0] = (uint8_t)(value & 0xFFU);
    pData[1] = (uint8_t)((uint32_t)value >> 8U);
}

void
embrBootImageWriteU32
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
embrBootImageHeaderEncode
(
    const embrBootImageHeader_t *pHeader,
    uint8_t                      pOut[EMBR_BOOT_IMAGE_HEADER_SIZE]
)
{
    (void)memset(pOut, 0xFF, EMBR_BOOT_IMAGE_HEADER_SIZE);
    embrBootImageWriteU32(
        &pOut[EMBR_BOOT_IMAGE_OFF_MAGIC], EMBR_BOOT_IMAGE_MAGIC
    );
    embrBootImageWriteU16(
        &pOut[EMBR_BOOT_IMAGE_OFF_HEADER_VERSION], pHeader->headerVersion
    );
    embrBootImageWriteU16(
        &pOut[EMBR_BOOT_IMAGE_OFF_HEADER_SIZE], pHeader->headerSize
    );
    embrBootImageWriteU32(
        &pOut[EMBR_BOOT_IMAGE_OFF_BOARD_ID], pHeader->boardId
    );
    embrBootImageWriteU32(
        &pOut[EMBR_BOOT_IMAGE_OFF_LOAD_ADDRESS], pHeader->loadAddress
    );
    embrBootImageWriteU32(
        &pOut[EMBR_BOOT_IMAGE_OFF_BODY_SIZE], pHeader->bodySize
    );
    embrBootImageWriteU32(
        &pOut[EMBR_BOOT_IMAGE_OFF_BODY_CRC], pHeader->bodyCrc
    );
    (void)memcpy(
        &pOut[EMBR_BOOT_IMAGE_OFF_BODY_HASH], pHeader->bodyHash,
        EMBR_BOOT_IMAGE_BODY_HASH_SIZE
    );
    embrBootImageWriteU32(&pOut[EMBR_BOOT_IMAGE_OFF_VERSION], pHeader->version);
    embrBootImageWriteU32(
        &pOut[EMBR_BOOT_IMAGE_OFF_SECURITY_COUNTER], pHeader->securityCounter
    );
    embrBootImageWriteU16(
        &pOut[EMBR_BOOT_IMAGE_OFF_MIN_PROTOCOL_MINOR], pHeader->minProtocolMinor
    );
    embrBootImageWriteU16(&pOut[EMBR_BOOT_IMAGE_OFF_FLAGS], pHeader->flags);
    (void)memcpy(
        &pOut[EMBR_BOOT_IMAGE_OFF_GIT_SHA], pHeader->gitSha,
        EMBR_BOOT_IMAGE_GIT_SHA_SIZE
    );
    embrBootImageWriteU16(
        &pOut[EMBR_BOOT_IMAGE_OFF_SIGNATURE_SCHEME], pHeader->signatureScheme
    );
    pOut[EMBR_BOOT_IMAGE_OFF_KEY_ID] = pHeader->keyId;
    (void)memcpy(
        &pOut[EMBR_BOOT_IMAGE_OFF_SIGNATURE], pHeader->signature,
        EMBR_BOOT_IMAGE_SIGNATURE_SIZE
    );
    embrBootImageWriteU32(
        &pOut[EMBR_BOOT_IMAGE_OFF_HEADER_CRC], pHeader->headerCrc
    );
}

void
embrBootImageHeaderDecode
(
    const uint8_t          pRaw[EMBR_BOOT_IMAGE_HEADER_SIZE],
    embrBootImageHeader_t *pHeader
)
{
    pHeader->headerVersion =
        embrBootImageReadU16(&pRaw[EMBR_BOOT_IMAGE_OFF_HEADER_VERSION]);
    pHeader->headerSize =
        embrBootImageReadU16(&pRaw[EMBR_BOOT_IMAGE_OFF_HEADER_SIZE]);
    pHeader->boardId =
        embrBootImageReadU32(&pRaw[EMBR_BOOT_IMAGE_OFF_BOARD_ID]);
    pHeader->loadAddress =
        embrBootImageReadU32(&pRaw[EMBR_BOOT_IMAGE_OFF_LOAD_ADDRESS]);
    pHeader->bodySize =
        embrBootImageReadU32(&pRaw[EMBR_BOOT_IMAGE_OFF_BODY_SIZE]);
    pHeader->bodyCrc =
        embrBootImageReadU32(&pRaw[EMBR_BOOT_IMAGE_OFF_BODY_CRC]);
    (void)memcpy(
        pHeader->bodyHash, &pRaw[EMBR_BOOT_IMAGE_OFF_BODY_HASH],
        EMBR_BOOT_IMAGE_BODY_HASH_SIZE
    );
    pHeader->version = embrBootImageReadU32(&pRaw[EMBR_BOOT_IMAGE_OFF_VERSION]);
    pHeader->securityCounter =
        embrBootImageReadU32(&pRaw[EMBR_BOOT_IMAGE_OFF_SECURITY_COUNTER]);
    pHeader->minProtocolMinor =
        embrBootImageReadU16(&pRaw[EMBR_BOOT_IMAGE_OFF_MIN_PROTOCOL_MINOR]);
    pHeader->flags = embrBootImageReadU16(&pRaw[EMBR_BOOT_IMAGE_OFF_FLAGS]);
    (void)memcpy(
        pHeader->gitSha, &pRaw[EMBR_BOOT_IMAGE_OFF_GIT_SHA],
        EMBR_BOOT_IMAGE_GIT_SHA_SIZE
    );
    pHeader->signatureScheme =
        embrBootImageReadU16(&pRaw[EMBR_BOOT_IMAGE_OFF_SIGNATURE_SCHEME]);
    pHeader->keyId = pRaw[EMBR_BOOT_IMAGE_OFF_KEY_ID];
    (void)memcpy(
        pHeader->signature, &pRaw[EMBR_BOOT_IMAGE_OFF_SIGNATURE],
        EMBR_BOOT_IMAGE_SIGNATURE_SIZE
    );
    pHeader->headerCrc =
        embrBootImageReadU32(&pRaw[EMBR_BOOT_IMAGE_OFF_HEADER_CRC]);
}

uint32_t
embrBootImageHeaderComputeCrc
(
    const uint8_t pRaw[EMBR_BOOT_IMAGE_HEADER_SIZE]
)
{
    return embrBootImageCrc32Update(
        EMBR_BOOT_IMAGE_CRC32_INIT, &pRaw[EMBR_BOOT_IMAGE_CRC_BEGIN],
        EMBR_BOOT_IMAGE_CRC_END - EMBR_BOOT_IMAGE_CRC_BEGIN
    );
}

void
embrBootImageHeaderSeal
(
    uint8_t pRaw[EMBR_BOOT_IMAGE_HEADER_SIZE]
)
{
    embrBootImageWriteU32(
        &pRaw[EMBR_BOOT_IMAGE_OFF_HEADER_CRC],
        embrBootImageHeaderComputeCrc(pRaw)
    );
}

embrBootImageHeaderVerdict_t
embrBootImageHeaderCheck
(
    const uint8_t                pRaw[EMBR_BOOT_IMAGE_HEADER_SIZE],
    const embrBootImageLimits_t *pLimits,
    bool                         bRequireMagic
)
{
    if (bRequireMagic &&
        (embrBootImageReadU32(&pRaw[EMBR_BOOT_IMAGE_OFF_MAGIC]) !=
         EMBR_BOOT_IMAGE_MAGIC))
    {
        return EMBR_BOOT_IMAGE_HEADER_BAD_MAGIC;
    }
    if (embrBootImageReadU32(&pRaw[EMBR_BOOT_IMAGE_OFF_HEADER_CRC]) !=
        embrBootImageHeaderComputeCrc(pRaw))
    {
        return EMBR_BOOT_IMAGE_HEADER_BAD_CRC;
    }

    embrBootImageHeader_t header;
    embrBootImageHeaderDecode(pRaw, &header);

    if (header.headerVersion != EMBR_BOOT_IMAGE_HEADER_VERSION)
    {
        return EMBR_BOOT_IMAGE_HEADER_BAD_VERSION;
    }
    if (header.headerSize != EMBR_BOOT_IMAGE_HEADER_SIZE)
    {
        return EMBR_BOOT_IMAGE_HEADER_BAD_SIZE;
    }
    if (header.boardId != pLimits->boardId)
    {
        return EMBR_BOOT_IMAGE_HEADER_WRONG_BOARD;
    }
    if (header.loadAddress != pLimits->loadAddress)
    {
        return EMBR_BOOT_IMAGE_HEADER_BAD_LOAD_ADDRESS;
    }
    if (header.bodySize == 0U)
    {
        return EMBR_BOOT_IMAGE_HEADER_BODY_EMPTY;
    }
    if (header.bodySize > pLimits->maxBodySize)
    {
        return EMBR_BOOT_IMAGE_HEADER_BODY_TOO_LARGE;
    }
    if ((header.bodySize % 4U) != 0U)
    {
        return EMBR_BOOT_IMAGE_HEADER_BODY_UNALIGNED;
    }
    if (header.minProtocolMinor > pLimits->protocolMinor)
    {
        return EMBR_BOOT_IMAGE_HEADER_NEEDS_NEWER_BOOTLOADER;
    }
    if ((header.signatureScheme != EMBR_BOOT_IMAGE_SIG_NONE) &&
        (header.signatureScheme != EMBR_BOOT_IMAGE_SIG_ED25519))
    {
        return EMBR_BOOT_IMAGE_HEADER_UNKNOWN_SIGNATURE_SCHEME;
    }

    return EMBR_BOOT_IMAGE_HEADER_OK;
}
