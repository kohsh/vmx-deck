/**
 * @file frame.h
 * @ingroup vmxdeck_wire_protocol
 * @brief The deck's wire frames: Embr's frame layer (`<embr/codec/frame.h>`,
 *        COBS of the packet and its CRC-16, then 0x00) at the deck's packet
 *        sizes, with the decoder's buffer built in.
 */
#pragma once

/* ==== Library Includes ==================================================== */

#include <embr/codec/frame.h>
#include <vmxdeck/wire_protocol/vmx_serial_if.h>

/* ==== Standard Library Includes =========================================== */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Types =============================================================== */

/**
 * @brief Called for each good packet (`[header][payload]`, CRC removed);
 *        the bytes are valid only during the call.
 */
typedef embrFrameCallback_t vmxDeckFrameCallback_t;

/**
 * @brief A frame decoder with its buffer: Embr's decoder, sized for the
 *        deck's largest packet, accepting nothing shorter than a header.
 *        Its counters are in @c frame (`framesOk`, `crcErrors`, ...).
 */
typedef struct vmxDeckFrameDecoder
{
    /** @brief Where a frame accumulates and decodes. */
    uint8_t buf[VMXDECK_MAX_ENCODED_FRAME_SIZE];
    /** @brief Embr's decoder on @c buf, with the counters. */
    embrFrameDecoder_t frame;
} vmxDeckFrameDecoder_t;

/* ==== Public Function Declarations ======================================== */

/**
 * @brief Frames one packet: CRC-16 (LE), COBS, then 0x00.
 *
 * @param pPacket   Unframed packet bytes (`[header][payload]`).
 * @param packetLen Its length: from `VMXDECK_HEADER_SIZE` to
 *                  `VMXDECK_HEADER_SIZE + VMXDECK_MAX_PAYLOAD_SIZE`.
 * @param pOutBuf   Destination, `VMXDECK_MAX_ENCODED_FRAME_SIZE` bytes always
 *                  enough.
 * @param outCap    Capacity of @p pOutBuf in bytes.
 * @param pOutLen   Receives the frame's length, delimiter included.
 * @return false on a NULL pointer, a length out of range or too small a
 *         buffer.
 */
bool vmxDeckFrameEncode(
    const uint8_t *pPacket,
    size_t         packetLen,
    uint8_t       *pOutBuf,
    size_t         outCap,
    size_t        *pOutLen
);

/**
 * @brief Sets up a decoder on its own buffer and zeroes its counters. Call
 *        it again after copying or moving the decoder.
 * @param pDecoder Decoder to set up (no-op if NULL).
 */
void vmxDeckFrameDecoderInit(vmxDeckFrameDecoder_t *pDecoder);

/**
 * @brief Drops a partly received frame; the counters stay.
 * @param pDecoder Decoder to reset (no-op if NULL).
 */
void vmxDeckFrameDecoderReset(vmxDeckFrameDecoder_t *pDecoder);

/**
 * @brief Feeds received bytes, calling @p pCallback for each good packet.
 *
 * @param pDecoder  Initialized decoder.
 * @param pData     Received bytes.
 * @param dataLen   Number of bytes in @p pData.
 * @param pCallback Called per good packet (may be NULL to only count).
 * @param pUserData Passed to @p pCallback.
 */
void vmxDeckFrameDecoderFeed(
    vmxDeckFrameDecoder_t *pDecoder,
    const uint8_t         *pData,
    size_t                 dataLen,
    vmxDeckFrameCallback_t pCallback,
    void                  *pUserData
);

#ifdef __cplusplus
}
#endif
