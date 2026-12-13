/**
 * @file FaultyTransport.h
 * @brief A byte transport that can be told to fail: a link that drops, or a
 *        frame damaged on its way to the device.
 * @ingroup vmxdeck_client_front_panel_sim
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmxdeck/firmware_update/ByteTransport.h>

/* ==== Standard Library Includes =========================================== */
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace vmxdeck::client_front_panel_sim
{

/**
 * @addtogroup vmxdeck_client_front_panel_sim
 * @{
 */

/**
 * @brief Passes bytes to and from another transport until told to fail.
 *
 * The faults may be armed from any thread (the updater's progress callback,
 * the UI); they take effect on the next write or read.
 */
class FaultyTransport : public firmware_update::ByteTransport
{
  public:
    /** @param inner The transport underneath; must outlive this one. */
    explicit FaultyTransport(firmware_update::ByteTransport &inner);

    /** @brief From now on every write and read throws TransportClosed. */
    void dropLink();

    /** @brief Flips one bit in the middle of the next write. */
    void corruptNextWrite();

    /**
     * @brief Changes one byte of the next `WRITE`'s data and frames it again
     *        (a good CRC): the device stores it, and only its check of the
     *        whole image at `FINISH` can catch it.
     */
    void corruptNextWriteData();

    /** @brief Writes damaged so far. */
    [[nodiscard]] int corruptedWrites() const;

    void write(std::span<const uint8_t> data) override;
    size_t
    read(std::span<uint8_t> buffer, std::chrono::milliseconds timeout) override;
    void sleep(std::chrono::milliseconds duration) override;

  private:
    /// The frame in @p data with a data byte changed; empty if it isn't a WRITE.
    static std::vector<uint8_t> withDataChanged(std::span<const uint8_t> data);

    void throwIfDropped() const;

    firmware_update::ByteTransport &m_inner;
    std::atomic<bool>               m_bDropped{false};
    std::atomic<bool>               m_bCorruptNext{false};
    std::atomic<bool>               m_bCorruptDataNext{false};
    std::atomic<int>                m_corrupted{0};
};

/** @} */

} // namespace vmxdeck::client_front_panel_sim
