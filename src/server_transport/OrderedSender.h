/**
 * @file OrderedSender.h
 * @ingroup vmxdeck_server_transport
 * @brief Queues bytes in order and sends them with no lock held (internal).
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <embr/link/transport/ITransport.h>

/* ==== Standard Library Includes =========================================== */
#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <vector>

namespace vmxdeck::server_transport
{

/**
 * @brief The secure transports' outgoing bytes: queued in order under the
 *        caller's lock, then sent once that lock is released.
 *
 * Sending under a lock could deadlock two ends whose transport delivers
 * synchronously (each holding its lock while the other's runs). One caller
 * at a time drains; the others leave their bytes to it, in queue order.
 */
class OrderedSender
{
  public:
    /** @brief Sends through @p pInner. */
    explicit OrderedSender(std::shared_ptr<embr::link::ITransport> pInner);

    /** @brief Appends @p data to the queue. Thread-safe. */
    void queue(std::span<const uint8_t> data);
    /** @brief Sends everything queued. Call with no lock held. */
    void drain();
    /** @brief Drops anything still queued. */
    void clear();

  private:
    std::shared_ptr<embr::link::ITransport> m_pInner;
    std::mutex                              m_queueMutex;
    std::mutex                              m_drainMutex;
    std::vector<uint8_t>                    m_queue;
};

} // namespace vmxdeck::server_transport
