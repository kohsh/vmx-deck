/**
 * @file SecureHostTransport.cpp
 * @ingroup vmxdeck_server_transport
 * @brief The host's end of the secure channel.
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/server_transport/SecureHostTransport.h>

/* ==== Application Includes ================================================ */
#include "SecureLink.h"

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <utility>
#include <vector>

namespace vmxdeck::server_transport
{

namespace
{

/** @brief Most bytes the session may send before the client's mode is
 *         known (the session says little before the client's hello). */
constexpr size_t kMaxHeldBytes = size_t{64U} * 1024U;

enum class Mode : uint8_t
{
    Sniffing, /**< Reading the client's first bytes. */
    Plain,    /**< A plain client, passed through. */
    Secure,   /**< The secure channel (handshaking or established). */
    Closed,   /**< Refused or failed: nothing more either way. */
};

} // namespace

/* ==== Internal Types ====================================================== */

struct SecureHostTransport::Impl
{
    std::shared_ptr<ITransport>                          pInner;
    std::shared_ptr<const vmxdeck::client_auth::HostKey> pKey;
    bool                                                 bRequireSecure;
    TransportCallbacks                                   callbacks;

    // Recursive: a synchronous transport (tests) can feed back into this
    // one from inside its own send.
    mutable std::recursive_mutex mutex;
    Mode                         mode = Mode::Sniffing;
    SecureLink                   link;
    std::vector<uint8_t>         sniffed; /**< The client's first bytes. */
    std::vector<uint8_t>         held; /**< Sent before the mode was known. */
    std::vector<uint8_t>         backlog; /**< Arrived during a feed. */
    bool                         bFeeding = false;

    Impl(
        std::shared_ptr<ITransport>                          inner,
        std::shared_ptr<const vmxdeck::client_auth::HostKey> key,
        bool                                                 bRequire
    )
    : pInner(std::move(inner)), pKey(std::move(key)), bRequireSecure(bRequire),
      link([this](std::span<const uint8_t> data) { return pInner->send(data); })
    {
    }

    /** @brief The client's bytes: works out the mode, then opens records.
     *  Called with the mutex held. @return False if the link must close. */
    bool process(
        std::span<const uint8_t> data,
        std::vector<uint8_t>    &plain
    )
    {
        if (mode == Mode::Sniffing)
        {
            const size_t take = std::min(
                data.size(), VMXDECK_SECURE_MAGIC_SIZE - sniffed.size()
            );
            sniffed.insert(
                sniffed.end(), data.begin(),
                data.begin() + static_cast<std::ptrdiff_t>(take)
            );
            data = data.subspan(take);
            if (!std::equal(sniffed.begin(), sniffed.end(), vmxDeckSecureMagic))
            {
                if (bRequireSecure)
                {
                    return false;
                }
                mode = Mode::Plain;
                plain.insert(plain.end(), sniffed.begin(), sniffed.end());
                (void)pInner->send(held);
                held.clear();
            }
            else if (sniffed.size() < VMXDECK_SECURE_MAGIC_SIZE)
            {
                return true;
            }
            else
            {
                if (!link.startHost(pKey->secret()))
                {
                    return false;
                }
                mode = Mode::Secure;
                if (link.feed(sniffed, plain) == VMXDECK_SECURE_FAILED)
                {
                    return false;
                }
            }
        }
        if (mode == Mode::Plain)
        {
            plain.insert(plain.end(), data.begin(), data.end());
            return true;
        }
        const bool bWasUp = (link.state() == VMXDECK_SECURE_ESTABLISHED);
        if (link.feed(data, plain) == VMXDECK_SECURE_FAILED)
        {
            return false;
        }
        if (!bWasUp && (link.state() == VMXDECK_SECURE_ESTABLISHED) &&
            !held.empty())
        {
            (void)link.seal(held);
            held.clear();
        }
        return true;
    }

    void onBytes(
        std::span<const uint8_t> data
    )
    {
        std::vector<uint8_t> plain;
        bool                 bClose = false;
        {
            const std::scoped_lock lock(mutex);
            if (mode == Mode::Closed)
            {
                return;
            }
            if (bFeeding)
            {
                backlog.insert(backlog.end(), data.begin(), data.end());
                return;
            }
            bFeeding = true;
            bClose   = !process(data, plain);
            while (!bClose && !backlog.empty())
            {
                const std::vector<uint8_t> more = std::exchange(backlog, {});
                bClose                          = !process(more, plain);
            }
            bFeeding = false;
            if (bClose)
            {
                mode = Mode::Closed;
                held.clear();
                backlog.clear();
            }
        }
        // The session hears outside the lock (it sends from its own lock).
        if (!plain.empty() && callbacks.onBytesReceived)
        {
            callbacks.onBytesReceived(plain);
        }
        if (bClose && callbacks.onDisconnected)
        {
            callbacks.onDisconnected(
                bRequireSecure ? "the client did not set up encryption"
                               : "the encrypted channel failed"
            );
        }
    }
};

/* ==== Public Function Implementations ===================================== */

SecureHostTransport::SecureHostTransport
(
    std::shared_ptr<ITransport>                          pInner,
    std::shared_ptr<const vmxdeck::client_auth::HostKey> pKey,
    bool                                                 bRequireSecure
)
: m_pImpl(
      std::make_shared<Impl>(std::move(pInner), std::move(pKey), bRequireSecure)
  )
{
}

SecureHostTransport::~SecureHostTransport()
{
    m_pImpl->pInner->stop();
}

void
SecureHostTransport::setCallbacks
(
    TransportCallbacks callbacks
)
{
    m_pImpl->callbacks             = std::move(callbacks);
    const std::weak_ptr<Impl> weak = m_pImpl;
    m_pImpl->pInner->setCallbacks(
        TransportCallbacks{
            .onConnected =
                [weak]
            {
                if (const auto pImpl = weak.lock();
                    pImpl && pImpl->callbacks.onConnected)
                {
                    pImpl->callbacks.onConnected();
                }
            },
            .onDisconnected =
                [weak](const std::string &reason)
            {
                const auto pImpl = weak.lock();
                if (!pImpl)
                {
                    return;
                }
                {
                    const std::scoped_lock lock(pImpl->mutex);
                    if (pImpl->mode == Mode::Closed)
                    {
                        return; // Already reported.
                    }
                    pImpl->mode = Mode::Closed;
                }
                if (pImpl->callbacks.onDisconnected)
                {
                    pImpl->callbacks.onDisconnected(reason);
                }
            },
            .onBytesReceived =
                [weak](std::span<const uint8_t> data)
            {
                if (const auto pImpl = weak.lock())
                {
                    pImpl->onBytes(data);
                }
            },
        }
    );
}

bool
SecureHostTransport::start()
{
    return m_pImpl->pInner->start();
}

void
SecureHostTransport::stop()
{
    m_pImpl->pInner->stop();
}

bool
SecureHostTransport::send
(
    std::span<const uint8_t> data
)
{
    const std::scoped_lock lock(m_pImpl->mutex);
    switch (m_pImpl->mode)
    {
        case Mode::Plain: return m_pImpl->pInner->send(data);
        case Mode::Secure:
            if (m_pImpl->link.state() == VMXDECK_SECURE_ESTABLISHED)
            {
                return m_pImpl->link.seal(data);
            }
            [[fallthrough]];
        case Mode::Sniffing:
            if ((m_pImpl->held.size() + data.size()) > kMaxHeldBytes)
            {
                return false;
            }
            m_pImpl->held.insert(m_pImpl->held.end(), data.begin(), data.end());
            return true;
        case Mode::Closed:
        default: return false;
    }
}

void
SecureHostTransport::flush
(
    std::chrono::milliseconds timeout
)
{
    m_pImpl->pInner->flush(timeout);
}

bool
SecureHostTransport::isConnected() const
{
    {
        const std::scoped_lock lock(m_pImpl->mutex);
        if (m_pImpl->mode == Mode::Closed)
        {
            return false;
        }
    }
    return m_pImpl->pInner->isConnected();
}

std::string
SecureHostTransport::endpointDescription() const
{
    return m_pImpl->pInner->endpointDescription();
}

bool
SecureHostTransport::isLoopbackPeer() const
{
    return m_pImpl->pInner->isLoopbackPeer();
}

bool
SecureHostTransport::isEncrypted() const
{
    const std::scoped_lock lock(m_pImpl->mutex);
    return (m_pImpl->mode == Mode::Secure) &&
           (m_pImpl->link.state() == VMXDECK_SECURE_ESTABLISHED);
}

} // namespace vmxdeck::server_transport
