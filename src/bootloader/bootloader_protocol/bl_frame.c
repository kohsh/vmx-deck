/**
 * @file bl_frame.c
 * @brief Bootloader frame encoding and streaming decoding on the wire
 *        protocol's COBS and CRC-16.
 */

/* ==== Application Includes ================================================ */

#include <vmxdeck/bootloader_protocol/bl_frame.h>

/* ==== Library Includes ==================================================== */

#include <vmxdeck/wire_protocol/cobs.h>
#include <vmxdeck/wire_protocol/crc16.h>

/* ==== Standard Library Includes =========================================== */

#include <string.h>

/* ==== Private Function Implementations ==================================== */

static void
blDecoderDeliver
(
    vmxDeckBlDecoder_t     *pDecoder,
    vmxDeckBlFrameHandler_t handler,
    void                   *pUserData
)
{
    size_t rawLen = 0U;
    if (!vmxDeckCobsDecode(
            pDecoder->encoded, pDecoder->len, pDecoder->raw,
            sizeof pDecoder->raw, &rawLen
        ) ||
        (rawLen < (VMXDECK_BL_HEADER_SIZE + VMXDECK_BL_CRC_SIZE)))
    {
        pDecoder->framesDropped++;
        return;
    }

    const uint8_t *pRaw    = pDecoder->raw;
    const size_t   bodyLen = rawLen - VMXDECK_BL_CRC_SIZE;
    const uint16_t crc     = (uint16_t)((uint32_t)pRaw[bodyLen] |
                                        ((uint32_t)pRaw[bodyLen + 1U] << 8U));
    const uint16_t payloadLen =
        (uint16_t)((uint32_t)pRaw[VMXDECK_BL_HDR_LEN] |
                   ((uint32_t)pRaw[VMXDECK_BL_HDR_LEN + 1U] << 8U));

    if ((crc != vmxDeckCrc16(pRaw, bodyLen)) ||
        (pRaw[VMXDECK_BL_HDR_SYNC0] != VMXDECK_BL_SYNC0) ||
        (pRaw[VMXDECK_BL_HDR_SYNC1] != VMXDECK_BL_SYNC1) ||
        (pRaw[VMXDECK_BL_HDR_MAJOR] != VMXDECK_BL_PROTOCOL_MAJOR) ||
        (((size_t)payloadLen + VMXDECK_BL_HEADER_SIZE) != bodyLen) ||
        (payloadLen > VMXDECK_BL_MAX_PAYLOAD))
    {
        pDecoder->framesDropped++;
        return;
    }

    const vmxDeckBlFrame_t frame = {
        .type       = pRaw[VMXDECK_BL_HDR_TYPE],
        .seq        = pRaw[VMXDECK_BL_HDR_SEQ],
        .flags      = pRaw[VMXDECK_BL_HDR_FLAGS],
        .payloadLen = payloadLen,
        .pPayload   = &pRaw[VMXDECK_BL_HEADER_SIZE],
    };
    pDecoder->framesOk++;
    handler(&frame, pUserData);
}

/* ==== Public Function Implementations ===================================== */

bool
vmxDeckBlFrameEncode
(
    uint8_t        type,
    uint8_t        seq,
    const uint8_t *pPayload,
    uint16_t       payloadLen,
    uint8_t       *pOut,
    size_t         outCap,
    size_t        *pOutLen
)
{
    if ((payloadLen > VMXDECK_BL_MAX_PAYLOAD) ||
        ((pPayload == NULL) && (payloadLen > 0U)) || (pOut == NULL) ||
        (pOutLen == NULL))
    {
        return false;
    }

    uint8_t raw[VMXDECK_BL_MAX_RAW_FRAME];
    raw[VMXDECK_BL_HDR_SYNC0]    = VMXDECK_BL_SYNC0;
    raw[VMXDECK_BL_HDR_SYNC1]    = VMXDECK_BL_SYNC1;
    raw[VMXDECK_BL_HDR_MAJOR]    = VMXDECK_BL_PROTOCOL_MAJOR;
    raw[VMXDECK_BL_HDR_TYPE]     = type;
    raw[VMXDECK_BL_HDR_SEQ]      = seq;
    raw[VMXDECK_BL_HDR_FLAGS]    = 0U;
    raw[VMXDECK_BL_HDR_LEN]      = (uint8_t)(payloadLen & 0xFFU);
    raw[VMXDECK_BL_HDR_LEN + 1U] = (uint8_t)((uint32_t)payloadLen >> 8U);
    if (payloadLen > 0U)
    {
        (void)memcpy(&raw[VMXDECK_BL_HEADER_SIZE], pPayload, payloadLen);
    }
    const size_t   bodyLen = VMXDECK_BL_HEADER_SIZE + (size_t)payloadLen;
    const uint16_t crc     = vmxDeckCrc16(raw, bodyLen);
    raw[bodyLen]           = (uint8_t)(crc & 0xFFU);
    raw[bodyLen + 1U]      = (uint8_t)((uint32_t)crc >> 8U);

    size_t encodedLen = 0U;
    if ((outCap < 1U) ||
        !vmxDeckCobsEncode(
            raw, bodyLen + VMXDECK_BL_CRC_SIZE, pOut, outCap - 1U, &encodedLen
        ))
    {
        return false;
    }
    pOut[encodedLen] = 0U;
    *pOutLen         = encodedLen + 1U;
    return true;
}

void
vmxDeckBlDecoderInit
(
    vmxDeckBlDecoder_t *pDecoder
)
{
    pDecoder->len           = 0U;
    pDecoder->bOverflow     = false;
    pDecoder->framesOk      = 0U;
    pDecoder->framesDropped = 0U;
}

void
vmxDeckBlDecoderFeed
(
    vmxDeckBlDecoder_t     *pDecoder,
    const uint8_t          *pData,
    size_t                  len,
    vmxDeckBlFrameHandler_t handler,
    void                   *pUserData
)
{
    for (size_t i = 0U; i < len; ++i)
    {
        const uint8_t byte = pData[i];
        if (byte == 0U)
        {
            if (pDecoder->bOverflow)
            {
                pDecoder->framesDropped++;
            }
            else if (pDecoder->len > 0U)
            {
                blDecoderDeliver(pDecoder, handler, pUserData);
            }
            pDecoder->len       = 0U;
            pDecoder->bOverflow = false;
        }
        else if (pDecoder->bOverflow)
        {
            /* Skip until the next delimiter. */
        }
        else if (pDecoder->len >= sizeof pDecoder->encoded)
        {
            pDecoder->bOverflow = true;
        }
        else
        {
            pDecoder->encoded[pDecoder->len] = byte;
            pDecoder->len++;
        }
    }
}
