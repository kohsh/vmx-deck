/**
 * @file image_header.h
 * @ingroup embr_boot_image
 * @brief The 256-byte firmware image header (format version 1): its byte
 *        layout, encoding, decoding and checks.
 *
 * A firmware package (`.embr`) is this header followed by the body. The
 * bootloader keeps the same header at the start of the app slot. All fields
 * are little-endian and every offset is fixed for ever; new fields only take
 * reserved bytes. See `docs/future_work/usb_bootloader_plan.md` §4.2.
 *
 * @defgroup embr_boot_image Firmware Image (C11)
 * @brief The firmware image format shared by the bootloader and the host: the 256-byte header, CRC-32/MPEG-2, the body hash and Ed25519 signatures.
 */
#pragma once

/* ==== Standard Library Includes =========================================== */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Defines ============================================================= */

/** @brief Header size in bytes (format version 1). */
#define EMBR_BOOT_IMAGE_HEADER_SIZE 256U
/** @brief Header format version written by this code. */
#define EMBR_BOOT_IMAGE_HEADER_VERSION 1U
/** @brief The magic, `"EMFW"` in memory order, read as a little-endian word. */
#define EMBR_BOOT_IMAGE_MAGIC 0x57464D45UL

/** @name Field offsets
 *  @{ */
#define EMBR_BOOT_IMAGE_OFF_MAGIC              0U
#define EMBR_BOOT_IMAGE_OFF_HEADER_VERSION     4U
#define EMBR_BOOT_IMAGE_OFF_HEADER_SIZE        6U
#define EMBR_BOOT_IMAGE_OFF_BOARD_ID           8U
#define EMBR_BOOT_IMAGE_OFF_LOAD_ADDRESS       12U
#define EMBR_BOOT_IMAGE_OFF_BODY_SIZE          16U
#define EMBR_BOOT_IMAGE_OFF_BODY_CRC           20U
#define EMBR_BOOT_IMAGE_OFF_BODY_HASH          24U
#define EMBR_BOOT_IMAGE_OFF_VERSION            56U
#define EMBR_BOOT_IMAGE_OFF_SECURITY_COUNTER   60U
#define EMBR_BOOT_IMAGE_OFF_MIN_PROTOCOL_MINOR 64U
#define EMBR_BOOT_IMAGE_OFF_FLAGS              66U
#define EMBR_BOOT_IMAGE_OFF_GIT_SHA            68U
#define EMBR_BOOT_IMAGE_OFF_RESERVED_A         88U
#define EMBR_BOOT_IMAGE_OFF_SIGNATURE_SCHEME   128U
#define EMBR_BOOT_IMAGE_OFF_KEY_ID             130U
#define EMBR_BOOT_IMAGE_OFF_RESERVED_B         131U
#define EMBR_BOOT_IMAGE_OFF_SIGNATURE          132U
#define EMBR_BOOT_IMAGE_OFF_RESERVED_C         196U
#define EMBR_BOOT_IMAGE_OFF_HEADER_CRC         252U
/** @} */

/** @brief Size of the body hash: the first 32 bytes of SHA-512 over the body. */
#define EMBR_BOOT_IMAGE_BODY_HASH_SIZE 32U
/** @brief Size of the git commit field (a SHA-1, raw bytes). */
#define EMBR_BOOT_IMAGE_GIT_SHA_SIZE 20U
/** @brief Size of an Ed25519 signature. */
#define EMBR_BOOT_IMAGE_SIGNATURE_SIZE 64U
/** @brief First header byte the signature covers. */
#define EMBR_BOOT_IMAGE_SIGNED_BEGIN 4U
/** @brief One past the last header byte the signature covers. */
#define EMBR_BOOT_IMAGE_SIGNED_END 128U
/** @brief First header byte the header CRC covers (the magic is excluded). */
#define EMBR_BOOT_IMAGE_CRC_BEGIN 4U
/** @brief One past the last header byte the header CRC covers. */
#define EMBR_BOOT_IMAGE_CRC_END 252U

/** @brief `signature_scheme`: unsigned (needs consent on the device). */
#define EMBR_BOOT_IMAGE_SIG_NONE 0U
/** @brief `signature_scheme`: Ed25519 (RFC 8032) over header bytes 4–127. */
#define EMBR_BOOT_IMAGE_SIG_ED25519 1U

/** @brief `flags` bit 0: a debug build. */
#define EMBR_BOOT_IMAGE_FLAG_DEBUG 0x0001U

/* ==== Types =============================================================== */

/**
 * @brief The header's fields, decoded. Reserved bytes are not kept here; the
 *        encoder writes them as `0xFF`.
 */
typedef struct embrBootImageHeader
{
    /** @brief `header_version`, 1. */
    uint16_t headerVersion;
    /** @brief `header_size`, 256. */
    uint16_t headerSize;
    /** @brief The board the image is built for. */
    uint32_t boardId;
    /** @brief Where the body is linked to run. */
    uint32_t loadAddress;
    /** @brief Body size in bytes, a multiple of 4. */
    uint32_t bodySize;
    /** @brief CRC-32/MPEG-2 over the body as 32-bit words (embrBootImageCrc32Update()). */
    uint32_t bodyCrc;
    /** @brief The first 32 bytes of SHA-512 over the body (embrBootImageHashInit()). */
    uint8_t bodyHash[EMBR_BOOT_IMAGE_BODY_HASH_SIZE];
    /** @brief Version: major in bits 31–24, minor 23–16, patch 15–0. */
    uint32_t version;
    /** @brief Reserved for anti-rollback; 0 in v1. */
    uint32_t securityCounter;
    /** @brief The oldest bootloader protocol 1.x minor this image needs. */
    uint16_t minProtocolMinor;
    /** @brief Flags (#EMBR_BOOT_IMAGE_FLAG_DEBUG). */
    uint16_t flags;
    /** @brief The commit the image was built from. */
    uint8_t gitSha[EMBR_BOOT_IMAGE_GIT_SHA_SIZE];
    /** @brief #EMBR_BOOT_IMAGE_SIG_NONE or #EMBR_BOOT_IMAGE_SIG_ED25519. */
    uint16_t signatureScheme;
    /** @brief The public-key slot that signed it. */
    uint8_t keyId;
    /** @brief The Ed25519 signature; zero when unsigned. */
    uint8_t signature[EMBR_BOOT_IMAGE_SIGNATURE_SIZE];
    /** @brief CRC-32/MPEG-2 over header bytes 4–251. */
    uint32_t headerCrc;
} embrBootImageHeader_t;

/** @brief What a device accepts, for embrBootImageHeaderCheck(). */
typedef struct embrBootImageLimits
{
    /** @brief The device's board ID. */
    uint32_t boardId;
    /** @brief Where the device's app body runs. */
    uint32_t loadAddress;
    /** @brief The largest body the device's slot holds. */
    uint32_t maxBodySize;
    /** @brief The device's bootloader protocol minor version. */
    uint16_t protocolMinor;
} embrBootImageLimits_t;

/** @brief The verdict of embrBootImageHeaderCheck(), one reason per failure. */
typedef enum embrBootImageHeaderVerdict
{
    EMBR_BOOT_IMAGE_HEADER_OK = 0,
    EMBR_BOOT_IMAGE_HEADER_BAD_MAGIC,
    EMBR_BOOT_IMAGE_HEADER_BAD_VERSION,
    EMBR_BOOT_IMAGE_HEADER_BAD_SIZE,
    EMBR_BOOT_IMAGE_HEADER_BAD_CRC,
    EMBR_BOOT_IMAGE_HEADER_WRONG_BOARD,
    EMBR_BOOT_IMAGE_HEADER_BAD_LOAD_ADDRESS,
    EMBR_BOOT_IMAGE_HEADER_BODY_EMPTY,
    EMBR_BOOT_IMAGE_HEADER_BODY_TOO_LARGE,
    EMBR_BOOT_IMAGE_HEADER_BODY_UNALIGNED,
    EMBR_BOOT_IMAGE_HEADER_NEEDS_NEWER_BOOTLOADER,
    EMBR_BOOT_IMAGE_HEADER_UNKNOWN_SIGNATURE_SCHEME,
} embrBootImageHeaderVerdict_t;

/* ==== Public Function Declarations ======================================== */

/**
 * @brief Encodes @p pHeader into @p pOut, with the magic and `0xFF` in every
 *        reserved byte. The stored `headerCrc` is written as given; call
 *        embrBootImageHeaderSeal() to compute it.
 */
void embrBootImageHeaderEncode(
    const embrBootImageHeader_t *pHeader,
    uint8_t                      pOut[EMBR_BOOT_IMAGE_HEADER_SIZE]
);

/** @brief Decodes every field of @p pRaw into @p pHeader (no checks). */
void embrBootImageHeaderDecode(
    const uint8_t          pRaw[EMBR_BOOT_IMAGE_HEADER_SIZE],
    embrBootImageHeader_t *pHeader
);

/** @brief Computes the header CRC of @p pRaw (bytes 4–251). */
uint32_t
embrBootImageHeaderComputeCrc(const uint8_t pRaw[EMBR_BOOT_IMAGE_HEADER_SIZE]);

/** @brief Writes the header CRC of @p pRaw into its `header_crc` field. */
void embrBootImageHeaderSeal(uint8_t pRaw[EMBR_BOOT_IMAGE_HEADER_SIZE]);

/**
 * @brief Checks @p pRaw against @p pLimits. The magic is checked only when
 *        @p bRequireMagic is true (an upload's header has it; the slot's
 *        header gets it last). Checks run in a fixed order and the first
 *        failure is returned.
 */
embrBootImageHeaderVerdict_t embrBootImageHeaderCheck(
    const uint8_t                pRaw[EMBR_BOOT_IMAGE_HEADER_SIZE],
    const embrBootImageLimits_t *pLimits,
    bool                         bRequireMagic
);

/** @brief Reads a little-endian 16-bit value. */
uint16_t embrBootImageReadU16(const uint8_t *pData);

/** @brief Reads a little-endian 32-bit value. */
uint32_t embrBootImageReadU32(const uint8_t *pData);

/** @brief Writes a little-endian 16-bit value. */
void embrBootImageWriteU16(uint8_t *pData, uint16_t value);

/** @brief Writes a little-endian 32-bit value. */
void embrBootImageWriteU32(uint8_t *pData, uint32_t value);

#ifdef __cplusplus
}
#endif
