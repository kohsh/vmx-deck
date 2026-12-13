/**
 * @file bl_protocol.h
 * @ingroup vmxdeck_bootloader_protocol
 * @brief Bootloader protocol v1: frozen command, status and state codes, and
 *        the byte layout of every request and response.
 *
 * A frame is COBS-encoded `[header (8)][payload][CRC-16 (2, little-endian)]`
 * followed by a `0x00` delimiter. The header is `'V' 'B'`, the protocol
 * major version, the type, a sequence number, flags (0) and the payload
 * length (u16, little-endian). A response's type is the request's with bit 7
 * set and echoes its sequence number; its payload starts with a status byte.
 *
 * Codes are never reused or renumbered. A minor version only adds commands,
 * TLVs, capability bits and `INFO` prefix bytes. See
 * `docs/future_work/usb_bootloader_plan.md` §4.12.
 *
 * @defgroup vmxdeck_bootloader_protocol Bootloader Protocol (C11)
 * @brief The frozen wire protocol between the host and the bootloader: COBS frames with a CRC-16, commands, status codes and the INFO record.
 */
#pragma once

/* ==== Standard Library Includes =========================================== */

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Defines ============================================================= */

/** @brief Protocol major version: 1 for ever on this serial prefix. */
#define VMXDECK_BL_PROTOCOL_MAJOR 1U
/** @brief Protocol minor version implemented by this code. */
#define VMXDECK_BL_PROTOCOL_MINOR 0U

/** @brief First header byte. */
#define VMXDECK_BL_SYNC0 0x56U
/** @brief Second header byte. */
#define VMXDECK_BL_SYNC1 0x42U
/** @brief Header size in bytes. */
#define VMXDECK_BL_HEADER_SIZE 8U
/** @brief CRC-16 trailer size in bytes. */
#define VMXDECK_BL_CRC_SIZE 2U
/** @brief Largest payload either side sends (a device may advertise less). */
#define VMXDECK_BL_MAX_PAYLOAD 1032U
/** @brief Largest `WRITE` data block. */
#define VMXDECK_BL_MAX_WRITE_DATA 1024U
/** @brief Largest frame before COBS encoding. */
#define VMXDECK_BL_MAX_RAW_FRAME                                               \
    (VMXDECK_BL_HEADER_SIZE + VMXDECK_BL_MAX_PAYLOAD + VMXDECK_BL_CRC_SIZE)
/** @brief Largest frame after COBS encoding, with its delimiter. */
#define VMXDECK_BL_MAX_ENCODED_FRAME                                           \
    (VMXDECK_BL_MAX_RAW_FRAME + (VMXDECK_BL_MAX_RAW_FRAME / 254U) + 2U)

/** @brief Response bit in the type byte. */
#define VMXDECK_BL_RESPONSE_BIT 0x80U

/** @name Header offsets
 *  @{ */
#define VMXDECK_BL_HDR_SYNC0 0U
#define VMXDECK_BL_HDR_SYNC1 1U
#define VMXDECK_BL_HDR_MAJOR 2U
#define VMXDECK_BL_HDR_TYPE  3U
#define VMXDECK_BL_HDR_SEQ   4U
#define VMXDECK_BL_HDR_FLAGS 5U
#define VMXDECK_BL_HDR_LEN   6U
/** @} */

/** @name Commands (frozen)
 *  @{ */
/** @brief → nothing; ← status, `INFO` (§ INFO prefix, then TLVs). */
#define VMXDECK_BL_CMD_GET_INFO 0x01U
/** @brief → 256-byte header, u8 flags; ← status, u8 resumed. */
#define VMXDECK_BL_CMD_BEGIN 0x02U
/** @brief → u32 offset, data; ← status, u32 bytes accepted. */
#define VMXDECK_BL_CMD_WRITE 0x03U
/** @brief → nothing; ← status, u8 policy. */
#define VMXDECK_BL_CMD_FINISH 0x04U
/** @brief Reserved for `INSTALL` on a bootloader with a staging copy. */
#define VMXDECK_BL_CMD_INSTALL_RESERVED 0x05U
/** @brief → nothing; ← status, u8 state, u8 operation, u32 done, u32 total, u8 last error. */
#define VMXDECK_BL_CMD_STATUS 0x06U
/** @brief → nothing; ← status. A running erase finishes first. */
#define VMXDECK_BL_CMD_ABORT 0x07U
/** @brief → u8 mode; ← status, then a reset. */
#define VMXDECK_BL_CMD_REBOOT 0x08U
/** @} */

/** @brief `BEGIN` flags bit 0: erase even if the upload could resume. */
#define VMXDECK_BL_BEGIN_ERASE_ANYWAY 0x01U

/** @brief `REBOOT` mode: start the app if it is valid. */
#define VMXDECK_BL_REBOOT_APP 0U
/** @brief `REBOOT` mode: come back to the bootloader. */
#define VMXDECK_BL_REBOOT_STAY 1U

/** @brief `FINISH` policy: the image was signed by a known key. */
#define VMXDECK_BL_POLICY_SIGNED 0U
/** @brief `FINISH` policy: the user consented to an unsigned image. */
#define VMXDECK_BL_POLICY_CONSENTED 1U

/** @name Payload sizes
 *  @{ */
#define VMXDECK_BL_BEGIN_REQUEST_SIZE   257U
#define VMXDECK_BL_BEGIN_RESPONSE_SIZE  2U
#define VMXDECK_BL_WRITE_HEADER_SIZE    4U
#define VMXDECK_BL_WRITE_RESPONSE_SIZE  5U
#define VMXDECK_BL_FINISH_RESPONSE_SIZE 2U
#define VMXDECK_BL_STATUS_RESPONSE_SIZE 12U
#define VMXDECK_BL_REBOOT_REQUEST_SIZE  1U
/** @} */

/** @name Capability bits
 *  @{ */
#define VMXDECK_BL_CAP_ED25519      (1UL << 0U)
#define VMXDECK_BL_CAP_RESUME       (1UL << 1U)
#define VMXDECK_BL_CAP_STAGING      (1UL << 2U)
#define VMXDECK_BL_CAP_CONSENT      (1UL << 3U)
#define VMXDECK_BL_CAP_DISPLAY      (1UL << 4U)
#define VMXDECK_BL_CAP_CRASH_REPORT (1UL << 5U)
/** @} */

/** @name INFO prefix offsets (64 bytes in v1.0)
 *  @{ */
#define VMXDECK_BL_INFO_PROTOCOL_MAJOR     0U
#define VMXDECK_BL_INFO_PROTOCOL_MINOR     2U
#define VMXDECK_BL_INFO_PREFIX_LENGTH      4U
#define VMXDECK_BL_INFO_MAX_PAYLOAD        6U
#define VMXDECK_BL_INFO_CAPABILITIES       8U
#define VMXDECK_BL_INFO_BOOTLOADER_VERSION 12U
#define VMXDECK_BL_INFO_BOARD_ID           16U
#define VMXDECK_BL_INFO_UID                20U
#define VMXDECK_BL_INFO_SLOT_ADDRESS       32U
#define VMXDECK_BL_INFO_SLOT_SIZE          36U
#define VMXDECK_BL_INFO_STAGING_ADDRESS    40U
#define VMXDECK_BL_INFO_STAGING_SIZE       44U
#define VMXDECK_BL_INFO_STATE              48U
#define VMXDECK_BL_INFO_ENTRY_REASON       49U
#define VMXDECK_BL_INFO_APP_STATUS         50U
#define VMXDECK_BL_INFO_UPLOAD_STATUS      51U
#define VMXDECK_BL_INFO_APP_VERSION        52U
#define VMXDECK_BL_INFO_APP_HASH_PREFIX    56U
#define VMXDECK_BL_INFO_OPTION_BYTES       60U
#define VMXDECK_BL_INFO_PREFIX_SIZE        64U
/** @} */

/** @brief Size of the MCU unique ID in `INFO`. */
#define VMXDECK_BL_UID_SIZE 12U

/** @name INFO TLV types (u8 type, u8 length, data; unknown types are skipped)
 *  @{ */
/** @brief The bootloader's git commit (20 bytes). */
#define VMXDECK_BL_TLV_GIT_SHA 0x01U
/** @brief Reset flags of the last reset (u32, the platform's RCC_CSR bits). */
#define VMXDECK_BL_TLV_RESET_FLAGS 0x02U
/** @brief Crash counter (u8) and last fault address (u32). */
#define VMXDECK_BL_TLV_CRASH 0x03U
/** @brief The key IDs the bootloader holds (one byte each). */
#define VMXDECK_BL_TLV_KEY_IDS 0x04U
/** @brief The slot's header, bytes 0–127. */
#define VMXDECK_BL_TLV_SLOT_HEADER_LO 0x05U
/** @brief The slot's header, bytes 128–255. */
#define VMXDECK_BL_TLV_SLOT_HEADER_HI 0x06U
/** @} */

/* ==== Types =============================================================== */

/** @brief Response status codes (frozen, numbered from 0). */
typedef enum vmxDeckBlStatus
{
    VMXDECK_BL_OK                         = 0,
    VMXDECK_BL_BUSY                       = 1,
    VMXDECK_BL_ERR_UNSUPPORTED            = 2,
    VMXDECK_BL_ERR_BAD_FRAME              = 3,
    VMXDECK_BL_ERR_BAD_STATE              = 4,
    VMXDECK_BL_ERR_BAD_HEADER             = 5,
    VMXDECK_BL_ERR_WRONG_BOARD            = 6,
    VMXDECK_BL_ERR_TOO_LARGE              = 7,
    VMXDECK_BL_ERR_NEEDS_NEWER_BOOTLOADER = 8,
    VMXDECK_BL_ERR_OUT_OF_RANGE           = 9,
    VMXDECK_BL_ERR_NOT_ERASED             = 10,
    VMXDECK_BL_ERR_FLASH                  = 11,
    VMXDECK_BL_ERR_HASH_MISMATCH          = 12,
    VMXDECK_BL_ERR_BAD_SIGNATURE          = 13,
    VMXDECK_BL_ERR_CONSENT_DENIED         = 14,
    VMXDECK_BL_ERR_UNSAFE_POWER           = 15,
} vmxDeckBlStatus_t;

/** @brief The upload session's state (`STATUS`, `INFO`). */
typedef enum vmxDeckBlState
{
    /** @brief No upload in progress. */
    VMXDECK_BL_STATE_IDLE = 0,
    /** @brief Waiting for the user's consent press. */
    VMXDECK_BL_STATE_CONSENT = 1,
    /** @brief Erasing the slot. */
    VMXDECK_BL_STATE_ERASING = 2,
    /** @brief Accepting `WRITE`s. */
    VMXDECK_BL_STATE_RECEIVING = 3,
    /** @brief The image is complete and verified; `REBOOT` starts it. */
    VMXDECK_BL_STATE_FINISHED = 4,
} vmxDeckBlState_t;

/** @brief Why the bootloader is in update mode. */
typedef enum vmxDeckBlEntryReason
{
    VMXDECK_BL_REASON_NONE          = 0,
    VMXDECK_BL_REASON_REQUESTED     = 1,
    VMXDECK_BL_REASON_BUTTON        = 2,
    VMXDECK_BL_REASON_NO_APP        = 3,
    VMXDECK_BL_REASON_UNFINISHED    = 4,
    VMXDECK_BL_REASON_CORRUPT       = 5,
    VMXDECK_BL_REASON_FAILED_TRIALS = 6,
    VMXDECK_BL_REASON_CRASH_LOOP    = 7,
} vmxDeckBlEntryReason_t;

/**
 * @brief The app's status (`INFO` byte 50, low nibble). The high nibble holds
 *        the number of trial boots used (0–3).
 */
typedef enum vmxDeckBlAppStatus
{
    VMXDECK_BL_APP_NONE          = 0,
    VMXDECK_BL_APP_CONFIRMED     = 1,
    VMXDECK_BL_APP_UNCONFIRMED   = 2,
    VMXDECK_BL_APP_FAILED_TRIALS = 3,
    VMXDECK_BL_APP_CRASH_LOOP    = 4,
    VMXDECK_BL_APP_CORRUPT       = 5,
    VMXDECK_BL_APP_UNFINISHED    = 6,
} vmxDeckBlAppStatus_t;

/** @brief Upload status (`INFO` byte 51). */
typedef enum vmxDeckBlUploadStatus
{
    VMXDECK_BL_UPLOAD_NONE     = 0,
    VMXDECK_BL_UPLOAD_OPEN     = 1,
    VMXDECK_BL_UPLOAD_FINISHED = 2,
} vmxDeckBlUploadStatus_t;

/** @brief The long operation `STATUS` reports. */
typedef enum vmxDeckBlOperation
{
    VMXDECK_BL_OP_NONE    = 0,
    VMXDECK_BL_OP_ERASE   = 1,
    VMXDECK_BL_OP_CONSENT = 2,
} vmxDeckBlOperation_t;

#ifdef __cplusplus
}
#endif
