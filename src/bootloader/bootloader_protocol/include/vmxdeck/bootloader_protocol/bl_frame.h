/**
 * @file bl_frame.h
 * @ingroup vmxdeck_bootloader_protocol
 * @brief Encoding and streaming decoding of bootloader protocol frames.
 *
 * The decoder drops anything that fails COBS, CRC, sync or length checks
 * without a response, so app-protocol frames and stray bytes can't confuse
 * it. It resynchronises at the next `0x00`. Nothing allocates.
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

/** @brief A decoded frame; its `pPayload` points into the decoder's buffer. */
typedef struct vmxDeckBlFrame
{
    /** @brief Type (a command, with #VMXDECK_BL_RESPONSE_BIT for responses). */
    uint8_t type;
    /** @brief Sequence number. */
    uint8_t seq;
    /** @brief Flags (0 in v1). */
    uint8_t flags;
    /** @brief Payload length. */
    uint16_t payloadLen;
    /** @brief The payload, valid only during the callback. */
    const uint8_t *pPayload;
} vmxDeckBlFrame_t;

/** @brief Called for each valid frame. */
typedef void (*vmxDeckBlFrameHandler_t)(
    const vmxDeckBlFrame_t *pFrame,
    void                   *pUserData
);

/** @brief Streaming decoder state. */
typedef struct vmxDeckBlDecoder
{
    /** @brief Encoded bytes of the frame being received. */
    uint8_t encoded[VMXDECK_BL_MAX_ENCODED_FRAME];
    /** @brief Decoded frame. */
    uint8_t raw[VMXDECK_BL_MAX_RAW_FRAME];
    /** @brief Bytes in `encoded`. */
    size_t len;
    /** @brief True while skipping an oversize frame until the next `0x00`. */
    bool bOverflow;
    /** @brief Valid frames delivered. */
    uint32_t framesOk;
    /** @brief Frames dropped by a check. */
    uint32_t framesDropped;
} vmxDeckBlDecoder_t;

/* ==== Public Function Declarations ======================================== */

/**
 * @brief Encodes one frame into @p pOut, delimiter included.
 * @return False if @p payloadLen exceeds #VMXDECK_BL_MAX_PAYLOAD or @p outCap
 *         is too small.
 */
bool vmxDeckBlFrameEncode(
    uint8_t        type,
    uint8_t        seq,
    const uint8_t *pPayload,
    uint16_t       payloadLen,
    uint8_t       *pOut,
    size_t         outCap,
    size_t        *pOutLen
);

/** @brief Resets @p pDecoder to an empty state. */
void vmxDeckBlDecoderInit(vmxDeckBlDecoder_t *pDecoder);

/** @brief Feeds received bytes; calls @p handler for each valid frame. */
void vmxDeckBlDecoderFeed(
    vmxDeckBlDecoder_t     *pDecoder,
    const uint8_t          *pData,
    size_t                  len,
    vmxDeckBlFrameHandler_t handler,
    void                   *pUserData
);

#ifdef __cplusplus
}
#endif
