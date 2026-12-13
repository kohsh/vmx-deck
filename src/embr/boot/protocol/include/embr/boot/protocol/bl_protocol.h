/**
 * @file bl_protocol.h
 * @ingroup embr_boot_protocol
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
 * @defgroup embr_boot_protocol Bootloader Protocol (C11)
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
#define EMBR_BOOT_PROTOCOL_MAJOR 1U
/** @brief Protocol minor version implemented by this code. */
#define EMBR_BOOT_PROTOCOL_MINOR 0U

/** @brief First header byte. */
#define EMBR_BOOT_SYNC0 0x45U
/** @brief Second header byte. */
#define EMBR_BOOT_SYNC1 0x42U
/** @brief Header size in bytes. */
#define EMBR_BOOT_HEADER_SIZE 8U
/** @brief CRC-16 trailer size in bytes. */
#define EMBR_BOOT_CRC_SIZE 2U
/** @brief Largest payload either side sends (a device may advertise less). */
#define EMBR_BOOT_MAX_PAYLOAD 1032U
/** @brief Largest `WRITE` data block. */
#define EMBR_BOOT_MAX_WRITE_DATA 1024U
/** @brief Largest frame before COBS encoding. */
#define EMBR_BOOT_MAX_RAW_FRAME                                                \
    (EMBR_BOOT_HEADER_SIZE + EMBR_BOOT_MAX_PAYLOAD + EMBR_BOOT_CRC_SIZE)
/** @brief Largest frame after COBS encoding, with its delimiter. */
#define EMBR_BOOT_MAX_ENCODED_FRAME                                            \
    (EMBR_BOOT_MAX_RAW_FRAME + (EMBR_BOOT_MAX_RAW_FRAME / 254U) + 2U)

/** @brief Response bit in the type byte. */
#define EMBR_BOOT_RESPONSE_BIT 0x80U

/** @name Header offsets
 *  @{ */
#define EMBR_BOOT_HDR_SYNC0 0U
#define EMBR_BOOT_HDR_SYNC1 1U
#define EMBR_BOOT_HDR_MAJOR 2U
#define EMBR_BOOT_HDR_TYPE  3U
#define EMBR_BOOT_HDR_SEQ   4U
#define EMBR_BOOT_HDR_FLAGS 5U
#define EMBR_BOOT_HDR_LEN   6U
/** @} */

/** @name Commands (frozen)
 *  @{ */
/** @brief → nothing; ← status, `INFO` (§ INFO prefix, then TLVs). */
#define EMBR_BOOT_CMD_GET_INFO 0x01U
/** @brief → 256-byte header, u8 flags; ← status, u8 resumed. */
#define EMBR_BOOT_CMD_BEGIN 0x02U
/** @brief → u32 offset, data; ← status, u32 bytes accepted. */
#define EMBR_BOOT_CMD_WRITE 0x03U
/** @brief → nothing; ← status, u8 policy. */
#define EMBR_BOOT_CMD_FINISH 0x04U
/** @brief Reserved for `INSTALL` on a bootloader with a staging copy. */
#define EMBR_BOOT_CMD_INSTALL_RESERVED 0x05U
/** @brief → nothing; ← status, u8 state, u8 operation, u32 done, u32 total, u8 last error. */
#define EMBR_BOOT_CMD_STATUS 0x06U
/** @brief → nothing; ← status. A running erase finishes first. */
#define EMBR_BOOT_CMD_ABORT 0x07U
/** @brief → u8 mode; ← status, then a reset. */
#define EMBR_BOOT_CMD_REBOOT 0x08U
/** @} */

/** @brief `BEGIN` flags bit 0: erase even if the upload could resume. */
#define EMBR_BOOT_BEGIN_ERASE_ANYWAY 0x01U

/** @brief `REBOOT` mode: start the app if it is valid. */
#define EMBR_BOOT_REBOOT_APP 0U
/** @brief `REBOOT` mode: come back to the bootloader. */
#define EMBR_BOOT_REBOOT_STAY 1U

/** @brief `FINISH` policy: the image was signed by a known key. */
#define EMBR_BOOT_POLICY_SIGNED 0U
/** @brief `FINISH` policy: the user consented to an unsigned image. */
#define EMBR_BOOT_POLICY_CONSENTED 1U

/** @name Payload sizes
 *  @{ */
#define EMBR_BOOT_BEGIN_REQUEST_SIZE   257U
#define EMBR_BOOT_BEGIN_RESPONSE_SIZE  2U
#define EMBR_BOOT_WRITE_HEADER_SIZE    4U
#define EMBR_BOOT_WRITE_RESPONSE_SIZE  5U
#define EMBR_BOOT_FINISH_RESPONSE_SIZE 2U
#define EMBR_BOOT_STATUS_RESPONSE_SIZE 12U
#define EMBR_BOOT_REBOOT_REQUEST_SIZE  1U
/** @} */

/** @name Capability bits
 *  @{ */
#define EMBR_BOOT_CAP_ED25519      (1UL << 0U)
#define EMBR_BOOT_CAP_RESUME       (1UL << 1U)
#define EMBR_BOOT_CAP_STAGING      (1UL << 2U)
#define EMBR_BOOT_CAP_CONSENT      (1UL << 3U)
#define EMBR_BOOT_CAP_DISPLAY      (1UL << 4U)
#define EMBR_BOOT_CAP_CRASH_REPORT (1UL << 5U)
/** @} */

/** @name INFO prefix offsets (64 bytes in v1.0)
 *  @{ */
#define EMBR_BOOT_INFO_PROTOCOL_MAJOR     0U
#define EMBR_BOOT_INFO_PROTOCOL_MINOR     2U
#define EMBR_BOOT_INFO_PREFIX_LENGTH      4U
#define EMBR_BOOT_INFO_MAX_PAYLOAD        6U
#define EMBR_BOOT_INFO_CAPABILITIES       8U
#define EMBR_BOOT_INFO_BOOTLOADER_VERSION 12U
#define EMBR_BOOT_INFO_BOARD_ID           16U
#define EMBR_BOOT_INFO_UID                20U
#define EMBR_BOOT_INFO_SLOT_ADDRESS       32U
#define EMBR_BOOT_INFO_SLOT_SIZE          36U
#define EMBR_BOOT_INFO_STAGING_ADDRESS    40U
#define EMBR_BOOT_INFO_STAGING_SIZE       44U
#define EMBR_BOOT_INFO_STATE              48U
#define EMBR_BOOT_INFO_ENTRY_REASON       49U
#define EMBR_BOOT_INFO_APP_STATUS         50U
#define EMBR_BOOT_INFO_UPLOAD_STATUS      51U
#define EMBR_BOOT_INFO_APP_VERSION        52U
#define EMBR_BOOT_INFO_APP_HASH_PREFIX    56U
#define EMBR_BOOT_INFO_OPTION_BYTES       60U
#define EMBR_BOOT_INFO_PREFIX_SIZE        64U
/** @} */

/** @brief Size of the MCU unique ID in `INFO`. */
#define EMBR_BOOT_UID_SIZE 12U

/** @name INFO TLV types (u8 type, u8 length, data; unknown types are skipped)
 *  @{ */
/** @brief The bootloader's git commit (20 bytes). */
#define EMBR_BOOT_TLV_GIT_SHA 0x01U
/** @brief Reset flags of the last reset (u32, the platform's RCC_CSR bits). */
#define EMBR_BOOT_TLV_RESET_FLAGS 0x02U
/** @brief Crash counter (u8) and last fault address (u32). */
#define EMBR_BOOT_TLV_CRASH 0x03U
/** @brief The key IDs the bootloader holds (one byte each). */
#define EMBR_BOOT_TLV_KEY_IDS 0x04U
/** @brief The slot's header, bytes 0–127. */
#define EMBR_BOOT_TLV_SLOT_HEADER_LO 0x05U
/** @brief The slot's header, bytes 128–255. */
#define EMBR_BOOT_TLV_SLOT_HEADER_HI 0x06U
/** @} */

/* ==== Types =============================================================== */

/** @brief Response status codes (frozen, numbered from 0). */
typedef enum embrBootStatus
{
    EMBR_BOOT_OK                         = 0,
    EMBR_BOOT_BUSY                       = 1,
    EMBR_BOOT_ERR_UNSUPPORTED            = 2,
    EMBR_BOOT_ERR_BAD_FRAME              = 3,
    EMBR_BOOT_ERR_BAD_STATE              = 4,
    EMBR_BOOT_ERR_BAD_HEADER             = 5,
    EMBR_BOOT_ERR_WRONG_BOARD            = 6,
    EMBR_BOOT_ERR_TOO_LARGE              = 7,
    EMBR_BOOT_ERR_NEEDS_NEWER_BOOTLOADER = 8,
    EMBR_BOOT_ERR_OUT_OF_RANGE           = 9,
    EMBR_BOOT_ERR_NOT_ERASED             = 10,
    EMBR_BOOT_ERR_FLASH                  = 11,
    EMBR_BOOT_ERR_HASH_MISMATCH          = 12,
    EMBR_BOOT_ERR_BAD_SIGNATURE          = 13,
    EMBR_BOOT_ERR_CONSENT_DENIED         = 14,
    EMBR_BOOT_ERR_UNSAFE_POWER           = 15,
} embrBootStatus_t;

/** @brief The upload session's state (`STATUS`, `INFO`). */
typedef enum embrBootState
{
    /** @brief No upload in progress. */
    EMBR_BOOT_STATE_IDLE = 0,
    /** @brief Waiting for the user's consent press. */
    EMBR_BOOT_STATE_CONSENT = 1,
    /** @brief Erasing the slot. */
    EMBR_BOOT_STATE_ERASING = 2,
    /** @brief Accepting `WRITE`s. */
    EMBR_BOOT_STATE_RECEIVING = 3,
    /** @brief The image is complete and verified; `REBOOT` starts it. */
    EMBR_BOOT_STATE_FINISHED = 4,
} embrBootState_t;

/** @brief Why the bootloader is in update mode. */
typedef enum embrBootEntryReason
{
    EMBR_BOOT_REASON_NONE          = 0,
    EMBR_BOOT_REASON_REQUESTED     = 1,
    EMBR_BOOT_REASON_BUTTON        = 2,
    EMBR_BOOT_REASON_NO_APP        = 3,
    EMBR_BOOT_REASON_UNFINISHED    = 4,
    EMBR_BOOT_REASON_CORRUPT       = 5,
    EMBR_BOOT_REASON_FAILED_TRIALS = 6,
    EMBR_BOOT_REASON_CRASH_LOOP    = 7,
} embrBootEntryReason_t;

/**
 * @brief The app's status (`INFO` byte 50, low nibble). The high nibble holds
 *        the number of trial boots used (0–3).
 */
typedef enum embrBootAppStatus
{
    EMBR_BOOT_APP_NONE          = 0,
    EMBR_BOOT_APP_CONFIRMED     = 1,
    EMBR_BOOT_APP_UNCONFIRMED   = 2,
    EMBR_BOOT_APP_FAILED_TRIALS = 3,
    EMBR_BOOT_APP_CRASH_LOOP    = 4,
    EMBR_BOOT_APP_CORRUPT       = 5,
    EMBR_BOOT_APP_UNFINISHED    = 6,
} embrBootAppStatus_t;

/** @brief Upload status (`INFO` byte 51). */
typedef enum embrBootUploadStatus
{
    EMBR_BOOT_UPLOAD_NONE     = 0,
    EMBR_BOOT_UPLOAD_OPEN     = 1,
    EMBR_BOOT_UPLOAD_FINISHED = 2,
} embrBootUploadStatus_t;

/** @brief The long operation `STATUS` reports. */
typedef enum embrBootOperation
{
    EMBR_BOOT_OP_NONE    = 0,
    EMBR_BOOT_OP_ERASE   = 1,
    EMBR_BOOT_OP_CONSENT = 2,
} embrBootOperation_t;

#ifdef __cplusplus
}
#endif
