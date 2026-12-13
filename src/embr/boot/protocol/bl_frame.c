/**
 * @file bl_frame.c
 * @brief Bootloader frame encoding and streaming decoding on the wire
 *        protocol's COBS and CRC-16.
 */

/* ==== Application Includes ================================================ */

#include <embr/boot/protocol/bl_frame.h>

/* ==== Library Includes ==================================================== */

#include <vmxdeck/wire_protocol/cobs.h>
#include <vmxdeck/wire_protocol/crc16.h>

/* ==== Standard Library Includes =========================================== */

#include <string.h>

/* ==== Private Function Implementations ==================================== */

static void
blDecoderDeliver
(
    embrBootDecoder_t     *pDecoder,
    embrBootFrameHandler_t handler,
    void                  *pUserData
)
{
    size_t rawLen = 0U;
    if (!vmxDeckCobsDecode(
            pDecoder->encoded, pDecoder->len, pDecoder->raw,
            sizeof pDecoder->raw, &rawLen
        ) ||
        (rawLen < (EMBR_BOOT_HEADER_SIZE + EMBR_BOOT_CRC_SIZE)))
    {
        pDecoder->framesDropped++;
        return;
    }

    const uint8_t *pRaw    = pDecoder->raw;
    const size_t   bodyLen = rawLen - EMBR_BOOT_CRC_SIZE;
    const uint16_t crc     = (uint16_t)((uint32_t)pRaw[bodyLen] |
                                        ((uint32_t)pRaw[bodyLen + 1U] << 8U));
    const uint16_t payloadLen =
        (uint16_t)((uint32_t)pRaw[EMBR_BOOT_HDR_LEN] |
                   ((uint32_t)pRaw[EMBR_BOOT_HDR_LEN + 1U] << 8U));

    if ((crc != embrBootCrc16(pRaw, bodyLen)) ||
        (pRaw[EMBR_BOOT_HDR_SYNC0] != EMBR_BOOT_SYNC0) ||
        (pRaw[EMBR_BOOT_HDR_SYNC1] != EMBR_BOOT_SYNC1) ||
        (pRaw[EMBR_BOOT_HDR_MAJOR] != EMBR_BOOT_PROTOCOL_MAJOR) ||
        (((size_t)payloadLen + EMBR_BOOT_HEADER_SIZE) != bodyLen) ||
        (payloadLen > EMBR_BOOT_MAX_PAYLOAD))
    {
        pDecoder->framesDropped++;
        return;
    }

    const embrBootFrame_t frame = {
        .type       = pRaw[EMBR_BOOT_HDR_TYPE],
        .seq        = pRaw[EMBR_BOOT_HDR_SEQ],
        .flags      = pRaw[EMBR_BOOT_HDR_FLAGS],
        .payloadLen = payloadLen,
        .pPayload   = &pRaw[EMBR_BOOT_HEADER_SIZE],
    };
    pDecoder->framesOk++;
    handler(&frame, pUserData);
}

/* ==== Public Function Implementations ===================================== */

bool
embrBootFrameEncode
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
    if ((payloadLen > EMBR_BOOT_MAX_PAYLOAD) ||
        ((pPayload == NULL) && (payloadLen > 0U)) || (pOut == NULL) ||
        (pOutLen == NULL))
    {
        return false;
    }

    uint8_t raw[EMBR_BOOT_MAX_RAW_FRAME];
    raw[EMBR_BOOT_HDR_SYNC0]    = EMBR_BOOT_SYNC0;
    raw[EMBR_BOOT_HDR_SYNC1]    = EMBR_BOOT_SYNC1;
    raw[EMBR_BOOT_HDR_MAJOR]    = EMBR_BOOT_PROTOCOL_MAJOR;
    raw[EMBR_BOOT_HDR_TYPE]     = type;
    raw[EMBR_BOOT_HDR_SEQ]      = seq;
    raw[EMBR_BOOT_HDR_FLAGS]    = 0U;
    raw[EMBR_BOOT_HDR_LEN]      = (uint8_t)(payloadLen & 0xFFU);
    raw[EMBR_BOOT_HDR_LEN + 1U] = (uint8_t)((uint32_t)payloadLen >> 8U);
    if (payloadLen > 0U)
    {
        (void)memcpy(&raw[EMBR_BOOT_HEADER_SIZE], pPayload, payloadLen);
    }
    const size_t   bodyLen = EMBR_BOOT_HEADER_SIZE + (size_t)payloadLen;
    const uint16_t crc     = embrBootCrc16(raw, bodyLen);
    raw[bodyLen]           = (uint8_t)(crc & 0xFFU);
    raw[bodyLen + 1U]      = (uint8_t)((uint32_t)crc >> 8U);

    size_t encodedLen = 0U;
    if ((outCap < 1U) ||
        !vmxDeckCobsEncode(
            raw, bodyLen + EMBR_BOOT_CRC_SIZE, pOut, outCap - 1U, &encodedLen
        ))
    {
        return false;
    }
    pOut[encodedLen] = 0U;
    *pOutLen         = encodedLen + 1U;
    return true;
}

void
embrBootDecoderInit
(
    embrBootDecoder_t *pDecoder
)
{
    pDecoder->len           = 0U;
    pDecoder->bOverflow     = false;
    pDecoder->framesOk      = 0U;
    pDecoder->framesDropped = 0U;
}

void
embrBootDecoderFeed
(
    embrBootDecoder_t     *pDecoder,
    const uint8_t         *pData,
    size_t                 len,
    embrBootFrameHandler_t handler,
    void                  *pUserData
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
