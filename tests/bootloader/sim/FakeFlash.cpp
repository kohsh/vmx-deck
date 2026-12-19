/**
 * @file FakeFlash.cpp
 * @brief Strict flash model with cut injection.
 */

/* ==== Application Includes ================================================ */
#include "FakeFlash.h"

/* ==== Standard Library Includes =========================================== */
#include <cstring>
#include <stdexcept>

namespace vmxdeck::bltest
{

namespace
{
const embrBootSector_t *
findSector
(
    const embrBootLayout_t &layout,
    uint32_t                index
)
{
    for (size_t i = 0; i < layout.sectorCount; ++i)
    {
        if (layout.pSectors[i].index == index)
        {
            return &layout.pSectors[i];
        }
    }
    return nullptr;
}
} // namespace

FakeFlash::FakeFlash
(
    const embrBootLayout_t &layout,
    uint32_t                seed
)
: m_layout(layout), m_base(layout.pSectors[0].address), m_rng(seed)
{
    const embrBootSector_t &last  = layout.pSectors[layout.sectorCount - 1];
    const size_t            words = (last.address + last.size - m_base) / 4U;
    m_words.assign(words, 0xFFFFFFFFU);
    m_weak.assign(words, 0U);
}

size_t
FakeFlash::indexOf
(
    uint32_t address
) const
{
    if (address < m_base || (address - m_base) / 4U >= m_words.size())
    {
        throw std::out_of_range("flash address out of range");
    }
    return (address - m_base) / 4U;
}

void
FakeFlash::read
(
    uint32_t address,
    uint8_t *pOut,
    size_t   len
)
{
    for (size_t i = 0; i < len; ++i)
    {
        const uint32_t a     = address + static_cast<uint32_t>(i);
        const size_t   w     = indexOf(a & ~3U);
        uint32_t       value = m_words[w];
        if (m_weak[w] != 0U)
        {
            value = (value & ~m_weak[w]) |
                    (static_cast<uint32_t>(m_rng()) & m_weak[w]);
        }
        pOut[i] = static_cast<uint8_t>(value >> (8U * (a & 3U)));
    }
}

uint32_t
FakeFlash::peekWord
(
    uint32_t address
) const
{
    return m_words[indexOf(address)];
}

bool
FakeFlash::cutNow()
{
    if (m_bDead)
    {
        return true;
    }
    const bool bCut = m_cutAt && *m_cutAt == m_ops;
    ++m_ops;
    return bCut;
}

bool
FakeFlash::program
(
    uint32_t       address,
    const uint8_t *pData,
    size_t         len
)
{
    const uint32_t granule =
        m_layout.programGranuleBytes > 0U ? m_layout.programGranuleBytes : 4U;
    if ((address % granule) != 0U || len != granule || (len & 3U) != 0U ||
        pData == nullptr)
    {
        return false;
    }
    if (m_bDead)
    {
        return true; // The CPU has no power: nothing happens.
    }
    const size_t wordCount = len / 4U;
    if (m_layout.bStrictEcc)
    {
        for (size_t i = 0; i < wordCount; ++i)
        {
            const size_t w = indexOf(address + static_cast<uint32_t>(i * 4U));
            if (m_words[w] != 0xFFFFFFFFU || m_weak[w] != 0U)
            {
                ++m_violations;
                return false;
            }
        }
    }
    const bool bCut = cutNow();
    for (size_t i = 0; i < wordCount; ++i)
    {
        const size_t   w = indexOf(address + static_cast<uint32_t>(i * 4U));
        const uint32_t value =
            static_cast<uint32_t>(pData[i * 4U]) |
            (static_cast<uint32_t>(pData[(i * 4U) + 1U]) << 8U) |
            (static_cast<uint32_t>(pData[(i * 4U) + 2U]) << 16U) |
            (static_cast<uint32_t>(pData[(i * 4U) + 3U]) << 24U);
        const uint32_t firm = m_words[w] & ~m_weak[w];
        if (((~firm) & value & ~m_weak[w]) != 0U)
        {
            ++m_violations;
        }
        const uint32_t toClear = ~value;
        if (bCut)
        {
            const uint32_t done  = toClear & static_cast<uint32_t>(m_rng());
            m_words[w]          &= ~done;
            m_weak[w]           |= toClear & ~done & m_words[w];
            m_weak[w]           |= done & static_cast<uint32_t>(m_rng());
        }
        else
        {
            m_words[w] &= value;
            m_weak[w]  &= ~toClear;
        }
    }
    if (bCut)
    {
        m_bDead = true;
    }
    return true;
}

bool
FakeFlash::programWord
(
    uint32_t address,
    uint32_t value
)
{
    const uint8_t bytes[4] = {
        static_cast<uint8_t>(value),
        static_cast<uint8_t>(value >> 8U),
        static_cast<uint8_t>(value >> 16U),
        static_cast<uint8_t>(value >> 24U),
    };
    return program(address, bytes, sizeof(bytes));
}

bool
FakeFlash::eraseStart
(
    uint32_t sectorIndex
)
{
    const embrBootSector_t *pSector = findSector(m_layout, sectorIndex);
    if (pSector == nullptr || m_eraseSector)
    {
        return false;
    }
    if (m_bDead)
    {
        return true;
    }
    const size_t first = indexOf(pSector->address);
    const size_t count = pSector->size / 4U;
    if (cutNow())
    {
        for (size_t i = first; i < first + count; ++i)
        {
            const auto erased  = static_cast<uint32_t>(m_rng());
            m_words[i]        |= erased;
            m_weak[i] =
                static_cast<uint32_t>(m_rng()) & static_cast<uint32_t>(m_rng());
        }
        m_bDead = true;
        return true;
    }
    for (size_t i = first; i < first + count; ++i)
    {
        m_words[i] = 0xFFFFFFFFU;
        m_weak[i]  = 0U;
    }
    m_eraseSector = sectorIndex;
    // About 4 polls per 16 KB.
    m_erasePollsLeft = static_cast<int>(pSector->size / 4096U);
    return true;
}

embrBootEraseState_t
FakeFlash::erasePoll()
{
    if (m_bDead)
    {
        return EMBR_BOOT_ERASE_BUSY;
    }
    if (!m_eraseSector)
    {
        return EMBR_BOOT_ERASE_DONE;
    }
    if (--m_erasePollsLeft > 0)
    {
        return EMBR_BOOT_ERASE_BUSY;
    }
    m_eraseSector.reset();
    return EMBR_BOOT_ERASE_DONE;
}

void
FakeFlash::powerOn()
{
    m_bDead = false;
    m_cutAt.reset();
    m_eraseSector.reset();
}

size_t
FakeFlash::weakWords() const
{
    size_t n = 0;
    for (uint32_t const weak : m_weak)
    {
        n += weak != 0U ? 1U : 0U;
    }
    return n;
}

void
FakeFlash::poke
(
    uint32_t                    address,
    const std::vector<uint8_t> &bytes
)
{
    for (size_t i = 0; i < bytes.size(); ++i)
    {
        const uint32_t a      = address + static_cast<uint32_t>(i);
        const size_t   w      = indexOf(a & ~3U);
        const uint32_t shift  = 8U * (a & 3U);
        m_words[w]            = (m_words[w] & ~(0xFFU << shift)) |
                                (static_cast<uint32_t>(bytes[i]) << shift);
        m_weak[w]            &= ~(0xFFU << shift);
    }
}

} // namespace vmxdeck::bltest
