/**
 * @file crc32.h
 * @ingroup embr_boot_image
 * @brief CRC-32/MPEG-2 over 32-bit little-endian words: what the STM32F4's
 *        CRC unit computes when fed words read from memory.
 *
 * Polynomial `0x04C11DB7`, initial value `0xFFFFFFFF`, no reflection, no
 * final XOR. Each word is taken as read from memory (little-endian) and fed
 * most significant bit first, so the result equals the byte-wise MPEG-2 CRC of
 * each word's bytes in big-endian order.
 */
#pragma once

/* ==== Standard Library Includes =========================================== */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==== Defines ============================================================= */

/** @brief The CRC unit's reset value. */
#define EMBR_BOOT_IMAGE_CRC32_INIT 0xFFFFFFFFUL

/* ==== Public Function Declarations ======================================== */

/**
 * @brief Continues @p crc over @p len bytes of @p pData, taken as 32-bit
 *        little-endian words. @p len must be a multiple of 4; a trailing
 *        partial word is ignored.
 */
uint32_t
embrBootImageCrc32Update(uint32_t crc, const uint8_t *pData, size_t len);

/** @brief Continues @p crc over one 32-bit word, as the CRC unit does. */
uint32_t embrBootImageCrc32Word(uint32_t crc, uint32_t word);

#ifdef __cplusplus
}
#endif
