/**
 * @file frame.c
 * @ingroup vmxdeck_wire_protocol
 * @brief The deck's wire frames on Embr's frame layer.
 */

/* ==== Library Includes ==================================================== */

#include <vmxdeck/wire_protocol/frame.h>

/* ==== Compile-Time Checks ================================================= */

_Static_assert(
    VMXDECK_MAX_ENCODED_FRAME_SIZE ==
        EMBR_FRAME_MAX_ENCODED_SIZE(
            VMXDECK_HEADER_SIZE + VMXDECK_MAX_PAYLOAD_SIZE
        ),
    "the deck's frame size is Embr's for its largest packet"
);
_Static_assert(VMXDECK_FRAME_DELIMITER == EMBR_FRAME_DELIMITER, "delimiter");
_Static_assert(VMXDECK_CRC_SIZE == EMBR_FRAME_CRC_SIZE, "CRC size");

/* ==== Public Function Implementations ===================================== */

bool
vmxDeckFrameEncode
(
    const uint8_t *pPacket,
    size_t         packetLen,
    uint8_t       *pOutBuf,
    size_t         outCap,
    size_t        *pOutLen
)
{
    if ((packetLen < VMXDECK_HEADER_SIZE) ||
        (packetLen > (VMXDECK_HEADER_SIZE + VMXDECK_MAX_PAYLOAD_SIZE)))
    {
        return false;
    }
    return embrFrameEncode(pPacket, packetLen, pOutBuf, outCap, pOutLen);
}

void
vmxDeckFrameDecoderInit
(
    vmxDeckFrameDecoder_t *pDecoder
)
{
    if (pDecoder == NULL)
    {
        return;
    }
    /* The buffer holds a frame without its delimiter. */
    embrFrameDecoderInit(
        &pDecoder->frame, pDecoder->buf, sizeof(pDecoder->buf) - 1U,
        VMXDECK_HEADER_SIZE
    );
}

void
vmxDeckFrameDecoderReset
(
    vmxDeckFrameDecoder_t *pDecoder
)
{
    if (pDecoder == NULL)
    {
        return;
    }
    embrFrameDecoderReset(&pDecoder->frame);
}

void
vmxDeckFrameDecoderFeed
(
    vmxDeckFrameDecoder_t *pDecoder,
    const uint8_t         *pData,
    size_t                 dataLen,
    vmxDeckFrameCallback_t pCallback,
    void                  *pUserData
)
{
    if (pDecoder == NULL)
    {
        return;
    }
    embrFrameDecoderFeed(
        &pDecoder->frame, pData, dataLen, pCallback, pUserData
    );
}
