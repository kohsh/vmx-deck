/**
 * @file SecureHostTransport.h
 * @brief The host's end of the secure channel, around a network transport.
 *
 * @defgroup vmxdeck_server_transport Server Transport (C++20)
 * @brief The secure channel's transports, around any Embr Link transport
 * (`embr::link::ITransport`): the host's end and a client's.
 * @{
 */
#pragma once

/* ==== Library Includes ==================================================== */
#include <embr/link/transport/ITransport.h>
#include <vmxdeck/client_auth/HostKey.h>

/* ==== Standard Library Includes =========================================== */
#include <memory>
#include <string>

namespace vmxdeck::server_transport
{

/**
 * @brief Decrypts what a network client sends and encrypts what goes back,
 *        so the session above sees plain wire frames.
 *
 * The client's first bytes decide: `vmxDeckSecureMagic` starts the secure
 * channel with the host key; anything else is a plain client, let through
 * unless encryption is required (then the link reports itself down).
 * What the session sends before that is held, then sealed or passed on.
 * Thread-safe like any transport.
 */
class SecureHostTransport final : public embr::link::ITransport
{
  public:
    /**
     * @param pInner The connection (TCP or WebSocket).
     * @param pKey The host's long-term key.
     * @param bRequireSecure Refuse clients that do not encrypt.
     */
    SecureHostTransport(
        std::shared_ptr<embr::link::ITransport>              pInner,
        std::shared_ptr<const vmxdeck::client_auth::HostKey> pKey,
        bool                                                 bRequireSecure
    );
    ~SecureHostTransport() override;
    SecureHostTransport(const SecureHostTransport &)            = delete;
    SecureHostTransport &operator=(const SecureHostTransport &) = delete;

    void setCallbacks(embr::link::TransportCallbacks callbacks) override;
    bool start() override;
    void stop() override;
    bool send(std::span<const uint8_t> data) override;
    void flush(std::chrono::milliseconds timeout) override;
    [[nodiscard]] bool        isConnected() const override;
    [[nodiscard]] std::string endpointDescription() const override;
    [[nodiscard]] bool        isLoopbackPeer() const override;

    /** @brief True once the client's channel is established. */
    [[nodiscard]] bool isEncrypted() const;

  private:
    struct Impl;
    std::shared_ptr<Impl> m_pImpl;
};

} // namespace vmxdeck::server_transport

/** @} */ /* end of vmxdeck_server_transport */
