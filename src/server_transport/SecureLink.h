/**
 * @file SecureLink.h
 * @ingroup vmxdeck_server_transport
 * @brief One end of the secure channel, over a byte sender (internal).
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <vmxdeck/secure_channel/secure_channel.h>

/* ==== Standard Library Includes =========================================== */
#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace vmxdeck::server_transport
{

/**
 * @brief One end of the secure channel: hellos and records out through a
 *        sender, plaintext back to the caller. Not thread-safe: the secure
 *        transports lock around it.
 */
class SecureLink
{
  public:
    /** @brief Sends wire bytes to the peer. */
    using Sender = std::function<bool(std::span<const uint8_t>)>;
    /** @brief A host key fingerprint. */
    using Fingerprint = std::array<uint8_t, VMXDECK_SECURE_FINGERPRINT_SIZE>;

    /** @brief A link sending through @p sender. */
    explicit SecureLink(Sender sender);
    ~SecureLink();
    SecureLink(const SecureLink &)            = delete;
    SecureLink &operator=(const SecureLink &) = delete;

    /** @brief Starts a client end and sends its hello.
     *  @return False if the random generator failed. */
    bool startClient();
    /** @brief Starts a host end with its static secret.
     *  @return False if the random generator failed. */
    bool startHost(std::span<const uint8_t, VMXDECK_SECURE_KEY_SIZE> secret);

    /**
     * @brief Consumes wire bytes; opened plaintext is appended to @p plain.
     *        A host answers a hello through the sender.
     */
    vmxDeckSecureState_t
    feed(std::span<const uint8_t> data, std::vector<uint8_t> &plain);

    /** @brief Seals @p plain (in records) and sends it.
     *  @return False if not established or the sender refused. */
    bool seal(std::span<const uint8_t> plain);

    /** @brief The channel's state. */
    [[nodiscard]] vmxDeckSecureState_t state() const;
    /** @brief The host key's fingerprint (once a client's link is up). */
    [[nodiscard]] Fingerprint hostFingerprint() const;

  private:
    Sender                 m_send;
    vmxDeckSecureChannel_t m_channel{};
};

} // namespace vmxdeck::server_transport
