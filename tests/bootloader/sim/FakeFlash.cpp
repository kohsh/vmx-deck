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
const vmxDeckBlSector_t *
findSector
(
    const vmxDeckBlLayout_t &layout,
    uint8_t                  index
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
    const vmxDeckBlLayout_t &layout,
    uint32_t                 seed
)
: m_layout(layout), m_base(layout.pSectors[0].address), m_rng(seed)
{
    const vmxDeckBlSector_t &last  = layout.pSectors[layout.sectorCount - 1];
    const size_t             words = (last.address + last.size - m_base) / 4U;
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
FakeFlash::programWord
(
    uint32_t address,
    uint32_t value
)
{
    if ((address & 3U) != 0U)
    {
        return false;
    }
    const size_t w = indexOf(address);
    if (m_bDead)
    {
        return true; // The CPU has no power: nothing happens.
    }
    const bool     bCut = cutNow();
    const uint32_t firm = m_words[w] & ~m_weak[w];
    // A firmly cleared bit asked to be 1.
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
        m_bDead              = true;
        return true;
    }
    m_words[w] &= value;
    m_weak[w]  &= ~toClear; // Programming a bit to 0 makes it firm.
    return true;
}

bool
FakeFlash::eraseStart
(
    uint8_t sectorIndex
)
{
    const vmxDeckBlSector_t *pSector = findSector(m_layout, sectorIndex);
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

vmxDeckBlEraseState_t
FakeFlash::erasePoll()
{
    if (m_bDead)
    {
        return VMXDECK_BL_ERASE_BUSY;
    }
    if (!m_eraseSector)
    {
        return VMXDECK_BL_ERASE_DONE;
    }
    if (--m_erasePollsLeft > 0)
    {
        return VMXDECK_BL_ERASE_BUSY;
    }
    m_eraseSector.reset();
    return VMXDECK_BL_ERASE_DONE;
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
