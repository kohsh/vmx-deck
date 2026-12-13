/**
 * @file image_header.h
 * @ingroup vmxdeck_firmware_image
 * @brief The 256-byte firmware image header (format version 1): its byte
 *        layout, encoding, decoding and checks.
 *
 * A firmware package (`.vxfw`) is this header followed by the body. The
 * bootloader keeps the same header at the start of the app slot. All fields
 * are little-endian and every offset is fixed for ever; new fields only take
 * reserved bytes. See `docs/future_work/usb_bootloader_plan.md` §4.2.
 *
 * @defgroup vmxdeck_firmware_image Firmware Image (C11)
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
#define VMXDECK_FW_HEADER_SIZE 256U
/** @brief Header format version written by this code. */
#define VMXDECK_FW_HEADER_VERSION 1U
/** @brief The magic, `"VXFW"` in memory order, read as a little-endian word. */
#define VMXDECK_FW_MAGIC 0x57465856UL

/** @name Field offsets
 *  @{ */
#define VMXDECK_FW_OFF_MAGIC              0U
#define VMXDECK_FW_OFF_HEADER_VERSION     4U
#define VMXDECK_FW_OFF_HEADER_SIZE        6U
#define VMXDECK_FW_OFF_BOARD_ID           8U
#define VMXDECK_FW_OFF_LOAD_ADDRESS       12U
#define VMXDECK_FW_OFF_BODY_SIZE          16U
#define VMXDECK_FW_OFF_BODY_CRC           20U
#define VMXDECK_FW_OFF_BODY_HASH          24U
#define VMXDECK_FW_OFF_VERSION            56U
#define VMXDECK_FW_OFF_SECURITY_COUNTER   60U
#define VMXDECK_FW_OFF_MIN_PROTOCOL_MINOR 64U
#define VMXDECK_FW_OFF_FLAGS              66U
#define VMXDECK_FW_OFF_GIT_SHA            68U
#define VMXDECK_FW_OFF_RESERVED_A         88U
#define VMXDECK_FW_OFF_SIGNATURE_SCHEME   128U
#define VMXDECK_FW_OFF_KEY_ID             130U
#define VMXDECK_FW_OFF_RESERVED_B         131U
#define VMXDECK_FW_OFF_SIGNATURE          132U
#define VMXDECK_FW_OFF_RESERVED_C         196U
#define VMXDECK_FW_OFF_HEADER_CRC         252U
/** @} */

/** @brief Size of the body hash: the first 32 bytes of SHA-512 over the body. */
#define VMXDECK_FW_BODY_HASH_SIZE 32U
/** @brief Size of the git commit field (a SHA-1, raw bytes). */
#define VMXDECK_FW_GIT_SHA_SIZE 20U
/** @brief Size of an Ed25519 signature. */
#define VMXDECK_FW_SIGNATURE_SIZE 64U
/** @brief First header byte the signature covers. */
#define VMXDECK_FW_SIGNED_BEGIN 4U
/** @brief One past the last header byte the signature covers. */
#define VMXDECK_FW_SIGNED_END 128U
/** @brief First header byte the header CRC covers (the magic is excluded). */
#define VMXDECK_FW_CRC_BEGIN 4U
/** @brief One past the last header byte the header CRC covers. */
#define VMXDECK_FW_CRC_END 252U

/** @brief `signature_scheme`: unsigned (needs consent on the device). */
#define VMXDECK_FW_SIG_NONE 0U
/** @brief `signature_scheme`: Ed25519 (RFC 8032) over header bytes 4–127. */
#define VMXDECK_FW_SIG_ED25519 1U

/** @brief `flags` bit 0: a debug build. */
#define VMXDECK_FW_FLAG_DEBUG 0x0001U

/* ==== Types =============================================================== */

/**
 * @brief The header's fields, decoded. Reserved bytes are not kept here; the
 *        encoder writes them as `0xFF`.
 */
typedef struct vmxDeckFwHeader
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
    /** @brief CRC-32/MPEG-2 over the body as 32-bit words (vmxDeckFwCrc32Update()). */
    uint32_t bodyCrc;
    /** @brief The first 32 bytes of SHA-512 over the body (vmxDeckFwHashInit()). */
    uint8_t bodyHash[VMXDECK_FW_BODY_HASH_SIZE];
    /** @brief Version: major in bits 31–24, minor 23–16, patch 15–0. */
    uint32_t version;
    /** @brief Reserved for anti-rollback; 0 in v1. */
    uint32_t securityCounter;
    /** @brief The oldest bootloader protocol 1.x minor this image needs. */
    uint16_t minProtocolMinor;
    /** @brief Flags (#VMXDECK_FW_FLAG_DEBUG). */
    uint16_t flags;
    /** @brief The commit the image was built from. */
    uint8_t gitSha[VMXDECK_FW_GIT_SHA_SIZE];
    /** @brief #VMXDECK_FW_SIG_NONE or #VMXDECK_FW_SIG_ED25519. */
    uint16_t signatureScheme;
    /** @brief The public-key slot that signed it. */
    uint8_t keyId;
    /** @brief The Ed25519 signature; zero when unsigned. */
    uint8_t signature[VMXDECK_FW_SIGNATURE_SIZE];
    /** @brief CRC-32/MPEG-2 over header bytes 4–251. */
    uint32_t headerCrc;
} vmxDeckFwHeader_t;

/** @brief What a device accepts, for vmxDeckFwHeaderCheck(). */
typedef struct vmxDeckFwLimits
{
    /** @brief The device's board ID. */
    uint32_t boardId;
    /** @brief Where the device's app body runs. */
    uint32_t loadAddress;
    /** @brief The largest body the device's slot holds. */
    uint32_t maxBodySize;
    /** @brief The device's bootloader protocol minor version. */
    uint16_t protocolMinor;
} vmxDeckFwLimits_t;

/** @brief The verdict of vmxDeckFwHeaderCheck(), one reason per failure. */
typedef enum vmxDeckFwHeaderVerdict
{
    VMXDECK_FW_HEADER_OK = 0,
    VMXDECK_FW_HEADER_BAD_MAGIC,
    VMXDECK_FW_HEADER_BAD_VERSION,
    VMXDECK_FW_HEADER_BAD_SIZE,
    VMXDECK_FW_HEADER_BAD_CRC,
    VMXDECK_FW_HEADER_WRONG_BOARD,
    VMXDECK_FW_HEADER_BAD_LOAD_ADDRESS,
    VMXDECK_FW_HEADER_BODY_EMPTY,
    VMXDECK_FW_HEADER_BODY_TOO_LARGE,
    VMXDECK_FW_HEADER_BODY_UNALIGNED,
    VMXDECK_FW_HEADER_NEEDS_NEWER_BOOTLOADER,
    VMXDECK_FW_HEADER_UNKNOWN_SIGNATURE_SCHEME,
} vmxDeckFwHeaderVerdict_t;

/* ==== Public Function Declarations ======================================== */

/**
 * @brief Encodes @p pHeader into @p pOut, with the magic and `0xFF` in every
 *        reserved byte. The stored `headerCrc` is written as given; call
 *        vmxDeckFwHeaderSeal() to compute it.
 */
void vmxDeckFwHeaderEncode(
    const vmxDeckFwHeader_t *pHeader,
    uint8_t                  pOut[VMXDECK_FW_HEADER_SIZE]
);

/** @brief Decodes every field of @p pRaw into @p pHeader (no checks). */
void vmxDeckFwHeaderDecode(
    const uint8_t      pRaw[VMXDECK_FW_HEADER_SIZE],
    vmxDeckFwHeader_t *pHeader
);

/** @brief Computes the header CRC of @p pRaw (bytes 4–251). */
uint32_t vmxDeckFwHeaderComputeCrc(const uint8_t pRaw[VMXDECK_FW_HEADER_SIZE]);

/** @brief Writes the header CRC of @p pRaw into its `header_crc` field. */
void vmxDeckFwHeaderSeal(uint8_t pRaw[VMXDECK_FW_HEADER_SIZE]);

/**
 * @brief Checks @p pRaw against @p pLimits. The magic is checked only when
 *        @p bRequireMagic is true (an upload's header has it; the slot's
 *        header gets it last). Checks run in a fixed order and the first
 *        failure is returned.
 */
vmxDeckFwHeaderVerdict_t vmxDeckFwHeaderCheck(
    const uint8_t            pRaw[VMXDECK_FW_HEADER_SIZE],
    const vmxDeckFwLimits_t *pLimits,
    bool                     bRequireMagic
);

/** @brief Reads a little-endian 16-bit value. */
uint16_t vmxDeckFwReadU16(const uint8_t *pData);

/** @brief Reads a little-endian 32-bit value. */
uint32_t vmxDeckFwReadU32(const uint8_t *pData);

/** @brief Writes a little-endian 16-bit value. */
void vmxDeckFwWriteU16(uint8_t *pData, uint16_t value);

/** @brief Writes a little-endian 32-bit value. */
void vmxDeckFwWriteU32(uint8_t *pData, uint32_t value);

#ifdef __cplusplus
}
#endif
