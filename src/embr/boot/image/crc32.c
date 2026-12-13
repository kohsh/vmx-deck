/**
 * @file crc32.c
 * @brief Bitwise CRC-32/MPEG-2 over 32-bit words (no lookup table, to stay
 *        small in the bootloader, which uses the CRC unit instead).
 */

/* ==== Application Includes ================================================ */

#include <embr/boot/image/crc32.h>

/* ==== Public Function Implementations ===================================== */

uint32_t
embrBootImageCrc32Word
(
    uint32_t crc,
    uint32_t word
)
{
    crc ^= word;
    for (uint32_t bit = 0U; bit < 32U; ++bit)
    {
        if ((crc & 0x80000000UL) != 0U)
        {
            crc = (crc << 1U) ^ 0x04C11DB7UL;
        }
        else
        {
            crc <<= 1U;
        }
    }
    return crc;
}

uint32_t
embrBootImageCrc32Update
(
    uint32_t       crc,
    const uint8_t *pData,
    size_t         len
)
{
    if (pData == NULL)
    {
        return crc;
    }
    for (size_t i = 0U; (i + 4U) <= len; i += 4U)
    {
        const uint32_t word =
            (uint32_t)pData[i] | ((uint32_t)pData[i + 1U] << 8U) |
            ((uint32_t)pData[i + 2U] << 16U) | ((uint32_t)pData[i + 3U] << 24U);
        crc = embrBootImageCrc32Word(crc, word);
    }
    return crc;
}
