/**
 * @file info_block.h
 * @ingroup embr_boot_contract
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

/** @brief Info block magic, `"EMBL"`. */
#define EMBR_BOOT_INFO_BLOCK_MAGIC 0x4C424D45UL

/* ==== Types =============================================================== */

/** @brief The info block (32 bytes). */
typedef struct embrBootInfoBlock
{
    /** @brief #EMBR_BOOT_INFO_BLOCK_MAGIC. */
    uint32_t magic;
    /** @brief The bootloader's version (major, minor, patch16). */
    uint32_t bootloaderVersion;
    /** @brief Protocol major (high half) and minor (low half). */
    uint32_t protocolVersion;
    /** @brief `EMBR_BOOT_CAP_*` bits. */
    uint32_t capabilities;
    /** @brief The board ID. */
    uint32_t boardId;
    /** @brief Reserved, 0. */
    uint32_t reserved[2];
    /** @brief CRC-32/MPEG-2 over the words above. */
    uint32_t crc;
} embrBootInfoBlock_t;

/* ==== Public Function Declarations ======================================== */

/** @brief True if @p pBlock has its magic and a matching CRC. */
bool embrBootInfoBlockIsValid(const embrBootInfoBlock_t *pBlock);

/** @brief Computes the CRC a block with these fields must carry. */
uint32_t embrBootInfoBlockComputeCrc(const embrBootInfoBlock_t *pBlock);

#ifdef __cplusplus
}
#endif
