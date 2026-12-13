/**
 * @file info_block.h
 * @ingroup vmxdeck_boot_contract
 * @brief The bootloader info block: a fixed structure in the bootloader's
 *        flash (after its vector table) that the app reads to report the
 *        bootloader's version and capabilities without entering it.
 */
#pragma once

/* ==== Standard Library Includes =========================================== */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Defines ============================================================= */

/** @brief Info block magic, `"VXBL"`. */
#define VMXDECK_INFO_BLOCK_MAGIC 0x4C425856UL

/* ==== Types =============================================================== */

/** @brief The info block (32 bytes). */
typedef struct vmxDeckInfoBlock
{
    /** @brief #VMXDECK_INFO_BLOCK_MAGIC. */
    uint32_t magic;
    /** @brief The bootloader's version (major, minor, patch16). */
    uint32_t bootloaderVersion;
    /** @brief Protocol major (high half) and minor (low half). */
    uint32_t protocolVersion;
    /** @brief `VMXDECK_BL_CAP_*` bits. */
    uint32_t capabilities;
    /** @brief The board ID. */
    uint32_t boardId;
    /** @brief Reserved, 0. */
    uint32_t reserved[2];
    /** @brief CRC-32/MPEG-2 over the words above. */
    uint32_t crc;
} vmxDeckInfoBlock_t;

/* ==== Public Function Declarations ======================================== */

/** @brief True if @p pBlock has its magic and a matching CRC. */
bool vmxDeckInfoBlockIsValid(const vmxDeckInfoBlock_t *pBlock);

/** @brief Computes the CRC a block with these fields must carry. */
uint32_t vmxDeckInfoBlockComputeCrc(const vmxDeckInfoBlock_t *pBlock);

#ifdef __cplusplus
}
#endif
