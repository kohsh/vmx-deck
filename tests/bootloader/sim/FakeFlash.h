/**
 * @file FakeFlash.h
 * @brief A strict model of STM32F4 internal flash for bootloader tests.
 *
 * - Programming only clears bits; asking a firmly-cleared bit to be 1 is
 *   counted as a violation (the real part would leave it 0).
 * - Erases take several polls, like the real part's busy flag.
 * - Every program and erase is an operation; a power cut can be armed at any
 *   operation. The cut operation is left half done: a program clears a
 *   random subset of its bits and leaves them weak; an erase leaves the
 *   sector a mix of old, erased and weak bits. Weak bits read randomly until
 *   programmed again or erased. After the cut the flash is dead: nothing
 *   more changes until powerOn().
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmxdeck/bootloader_core/bl_hal.h>
#include <vmxdeck/bootloader_core/bl_layout.h>

/* ==== Standard Library Includes =========================================== */
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

namespace vmxdeck::bltest
{

/** @brief Flash with operation counting, cut injection and weak bits. */
class FakeFlash
{
  public:
    /** @brief Erased flash shaped like @p layout. */
    FakeFlash(const vmxDeckBlLayout_t &layout, uint32_t seed);

    void                  read(uint32_t address, uint8_t *pOut, size_t len);
    bool                  programWord(uint32_t address, uint32_t value);
    bool                  eraseStart(uint8_t sectorIndex);
    vmxDeckBlEraseState_t erasePoll();

    /** @brief Cuts the power during operation number @p op (counted from 0). */
    void armCut(
        uint64_t op
    )
    {
        m_cutAt = op;
    }

    /** @brief The power is back: the flash works again, no cut armed. */
    void powerOn();

    /** @brief True after the armed cut happened. */
    [[nodiscard]] bool dead() const
    {
        return m_bDead;
    }

    /** @brief Program and erase operations so far. */
    [[nodiscard]] uint64_t ops() const
    {
        return m_ops;
    }

    /** @brief Programs that asked a cleared bit to be 1. */
    [[nodiscard]] int violations() const
    {
        return m_violations;
    }

    /** @brief Words currently holding weak bits. */
    [[nodiscard]] size_t weakWords() const;

    /** @brief Writes bytes directly (test setup, no rules). */
    void poke(uint32_t address, const std::vector<uint8_t> &bytes);

    /** @brief Reads one word without weak-bit noise (the stored value). */
    [[nodiscard]] uint32_t peekWord(uint32_t address) const;

  private:
    [[nodiscard]] size_t indexOf(uint32_t address) const;
    bool                 cutNow();

    const vmxDeckBlLayout_t &m_layout;
    uint32_t                 m_base;
    std::vector<uint32_t>    m_words;
    std::vector<uint32_t>    m_weak;
    std::mt19937             m_rng;
    uint64_t                 m_ops = 0;
    std::optional<uint64_t>  m_cutAt;
    bool                     m_bDead      = false;
    int                      m_violations = 0;
    std::optional<uint8_t>   m_eraseSector;
    int                      m_erasePollsLeft = 0;
};

} // namespace vmxdeck::bltest
