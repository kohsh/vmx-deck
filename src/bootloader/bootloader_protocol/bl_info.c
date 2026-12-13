/**
 * @file bl_info.c
 * @brief `INFO` prefix and TLV encoding and decoding.
 */

/* ==== Application Includes ================================================ */

#include <vmxdeck/bootloader_protocol/bl_info.h>

/* ==== Standard Library Includes =========================================== */

#include <string.h>

/* ==== Private Function Implementations ==================================== */

static void
blPutU16
(
    uint8_t *pOut,
    uint16_t value
)
{
    pOut[0] = (uint8_t)(value & 0xFFU);
    pOut[1] = (uint8_t)((uint32_t)value >> 8U);
}

static void
blPutU32
(
    uint8_t *pOut,
    uint32_t value
)
{
    for (uint32_t i = 0U; i < 4U; ++i)
    {
        pOut[i] = (uint8_t)((value >> (8U * i)) & 0xFFU);
    }
}

static uint16_t
blGetU16
(
    const uint8_t *pIn
)
{
    return (uint16_t)((uint32_t)pIn[0] | ((uint32_t)pIn[1] << 8U));
}

static uint32_t
blGetU32
(
    const uint8_t *pIn
)
{
    return (uint32_t)pIn[0] | ((uint32_t)pIn[1] << 8U) |
           ((uint32_t)pIn[2] << 16U) | ((uint32_t)pIn[3] << 24U);
}

/* ==== Public Function Implementations ===================================== */

void
vmxDeckBlInfoEncodePrefix
(
    const vmxDeckBlInfo_t *pInfo,
    uint8_t                pOut[VMXDECK_BL_INFO_PREFIX_SIZE]
)
{
    (void)memset(pOut, 0, VMXDECK_BL_INFO_PREFIX_SIZE);
    blPutU16(&pOut[VMXDECK_BL_INFO_PROTOCOL_MAJOR], pInfo->protocolMajor);
    blPutU16(&pOut[VMXDECK_BL_INFO_PROTOCOL_MINOR], pInfo->protocolMinor);
    blPutU16(&pOut[VMXDECK_BL_INFO_PREFIX_LENGTH], VMXDECK_BL_INFO_PREFIX_SIZE);
    blPutU16(&pOut[VMXDECK_BL_INFO_MAX_PAYLOAD], pInfo->maxPayload);
    blPutU32(&pOut[VMXDECK_BL_INFO_CAPABILITIES], pInfo->capabilities);
    blPutU32(
        &pOut[VMXDECK_BL_INFO_BOOTLOADER_VERSION], pInfo->bootloaderVersion
    );
    blPutU32(&pOut[VMXDECK_BL_INFO_BOARD_ID], pInfo->boardId);
    (void)memcpy(&pOut[VMXDECK_BL_INFO_UID], pInfo->uid, VMXDECK_BL_UID_SIZE);
    blPutU32(&pOut[VMXDECK_BL_INFO_SLOT_ADDRESS], pInfo->slotAddress);
    blPutU32(&pOut[VMXDECK_BL_INFO_SLOT_SIZE], pInfo->slotSize);
    blPutU32(&pOut[VMXDECK_BL_INFO_STAGING_ADDRESS], pInfo->stagingAddress);
    blPutU32(&pOut[VMXDECK_BL_INFO_STAGING_SIZE], pInfo->stagingSize);
    pOut[VMXDECK_BL_INFO_STATE]         = pInfo->state;
    pOut[VMXDECK_BL_INFO_ENTRY_REASON]  = pInfo->entryReason;
    pOut[VMXDECK_BL_INFO_APP_STATUS]    = pInfo->appStatus;
    pOut[VMXDECK_BL_INFO_UPLOAD_STATUS] = pInfo->uploadStatus;
    blPutU32(&pOut[VMXDECK_BL_INFO_APP_VERSION], pInfo->appVersion);
    blPutU32(&pOut[VMXDECK_BL_INFO_APP_HASH_PREFIX], pInfo->appHashPrefix);
    blPutU32(&pOut[VMXDECK_BL_INFO_OPTION_BYTES], pInfo->optionBytes);
}

bool
vmxDeckBlInfoAppendTlv
(
    uint8_t       *pOut,
    size_t         outCap,
    size_t        *pLen,
    uint8_t        type,
    const uint8_t *pData,
    uint8_t        len
)
{
    if ((*pLen > outCap) || ((outCap - *pLen) < ((size_t)len + 2U)))
    {
        return false;
    }
    pOut[*pLen]      = type;
    pOut[*pLen + 1U] = len;
    if (len > 0U)
    {
        (void)memcpy(&pOut[*pLen + 2U], pData, len);
    }
    *pLen += (size_t)len + 2U;
    return true;
}

bool
vmxDeckBlInfoDecode
(
    const uint8_t   *pData,
    size_t           len,
    vmxDeckBlInfo_t *pInfo
)
{
    if (len < VMXDECK_BL_INFO_PREFIX_SIZE)
    {
        return false;
    }
    const uint16_t prefixLength =
        blGetU16(&pData[VMXDECK_BL_INFO_PREFIX_LENGTH]);
    if ((prefixLength < VMXDECK_BL_INFO_PREFIX_SIZE) || (prefixLength > len))
    {
        return false;
    }
    pInfo->protocolMajor = blGetU16(&pData[VMXDECK_BL_INFO_PROTOCOL_MAJOR]);
    pInfo->protocolMinor = blGetU16(&pData[VMXDECK_BL_INFO_PROTOCOL_MINOR]);
    pInfo->prefixLength  = prefixLength;
    pInfo->maxPayload    = blGetU16(&pData[VMXDECK_BL_INFO_MAX_PAYLOAD]);
    pInfo->capabilities  = blGetU32(&pData[VMXDECK_BL_INFO_CAPABILITIES]);
    pInfo->bootloaderVersion =
        blGetU32(&pData[VMXDECK_BL_INFO_BOOTLOADER_VERSION]);
    pInfo->boardId = blGetU32(&pData[VMXDECK_BL_INFO_BOARD_ID]);
    (void)memcpy(pInfo->uid, &pData[VMXDECK_BL_INFO_UID], VMXDECK_BL_UID_SIZE);
    pInfo->slotAddress    = blGetU32(&pData[VMXDECK_BL_INFO_SLOT_ADDRESS]);
    pInfo->slotSize       = blGetU32(&pData[VMXDECK_BL_INFO_SLOT_SIZE]);
    pInfo->stagingAddress = blGetU32(&pData[VMXDECK_BL_INFO_STAGING_ADDRESS]);
    pInfo->stagingSize    = blGetU32(&pData[VMXDECK_BL_INFO_STAGING_SIZE]);
    pInfo->state          = pData[VMXDECK_BL_INFO_STATE];
    pInfo->entryReason    = pData[VMXDECK_BL_INFO_ENTRY_REASON];
    pInfo->appStatus      = pData[VMXDECK_BL_INFO_APP_STATUS];
    pInfo->uploadStatus   = pData[VMXDECK_BL_INFO_UPLOAD_STATUS];
    pInfo->appVersion     = blGetU32(&pData[VMXDECK_BL_INFO_APP_VERSION]);
    pInfo->appHashPrefix  = blGetU32(&pData[VMXDECK_BL_INFO_APP_HASH_PREFIX]);
    pInfo->optionBytes    = blGetU32(&pData[VMXDECK_BL_INFO_OPTION_BYTES]);
    return true;
}

bool
vmxDeckBlInfoForEachTlv
(
    const uint8_t        *pData,
    size_t                len,
    vmxDeckBlTlvHandler_t handler,
    void                 *pUserData
)
{
    if (len < VMXDECK_BL_INFO_PREFIX_SIZE)
    {
        return false;
    }
    size_t pos = blGetU16(&pData[VMXDECK_BL_INFO_PREFIX_LENGTH]);
    if (pos > len)
    {
        return false;
    }
    while (pos < len)
    {
        if ((len - pos) < 2U)
        {
            return false;
        }
        const uint8_t type   = pData[pos];
        const uint8_t tlvLen = pData[pos + 1U];
        if ((len - pos - 2U) < tlvLen)
        {
            return false;
        }
        handler(type, &pData[pos + 2U], tlvLen, pUserData);
        pos += 2U + (size_t)tlvLen;
    }
    return true;
}
