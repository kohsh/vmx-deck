/**
 * @file SecureClientTransport.cpp
 * @ingroup vmxdeck_server_transport
 * @brief A client's end of the secure channel.
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_auth/Hex.h>
#include <vmxdeck/server_transport/SecureClientTransport.h>

/* ==== Application Includes ================================================ */
#include "SecureLink.h"

/* ==== Standard Library Includes =========================================== */
#include <mutex>
#include <utility>
#include <vector>

namespace vmxdeck::server_transport
{

/* ==== Internal Types ====================================================== */

struct SecureClientTransport::Impl
{
    std::shared_ptr<ITransport> pInner;
    std::string                 pinned;
    TransportCallbacks          callbacks;

    mutable std::recursive_mutex mutex;
    SecureLink                   link;
    bool                         bUp      = false; /**< Reported connected. */
    bool                         bFailed  = false;
    bool                         bFeeding = false;
    std::vector<uint8_t>         backlog;
    std::string                  fingerprint;

    Impl(
        std::shared_ptr<ITransport> inner,
        std::string                 pin
    )
    : pInner(std::move(inner)), pinned(std::move(pin)),
      link([this](std::span<const uint8_t> data) { return pInner->send(data); })
    {
        for (char &c : pinned)
        {
            if ((c >= 'A') && (c <= 'F'))
            {
                c = static_cast<char>(c - 'A' + 'a');
            }
        }
    }

    void onConnected()
    {
        bool bFail = false;
        {
            const std::scoped_lock lock(mutex);
            bUp     = false;
            bFailed = false;
            backlog.clear();
            fingerprint.clear();
            bFail   = !link.startClient();
            bFailed = bFail;
        }
        if (bFail && callbacks.onDisconnected)
        {
            callbacks.onDisconnected("the random generator failed");
        }
    }

    void onBytes(
        std::span<const uint8_t> data
    )
    {
        std::vector<uint8_t> plain;
        std::string          failure;
        bool                 bNowUp = false;
        {
            const std::scoped_lock lock(mutex);
            if (bFailed)
            {
                return;
            }
            if (bFeeding)
            {
                backlog.insert(backlog.end(), data.begin(), data.end());
                return;
            }
            bFeeding = true;
            std::vector<uint8_t> chunk(data.begin(), data.end());
            while (!chunk.empty() && failure.empty())
            {
                const bool bWasUp =
                    (link.state() == VMXDECK_SECURE_ESTABLISHED);
                if (link.feed(chunk, plain) == VMXDECK_SECURE_FAILED)
                {
                    failure = "the encrypted channel failed";
                }
                else if (!bWasUp &&
                         (link.state() == VMXDECK_SECURE_ESTABLISHED))
                {
                    fingerprint = vmxdeck::client_auth::Hex::encode(
                        link.hostFingerprint()
                    );
                    if (!pinned.empty() && (fingerprint != pinned))
                    {
                        failure = "the host's key " + fingerprint +
                                  " is not the expected " + pinned;
                    }
                    else
                    {
                        bUp    = true;
                        bNowUp = true;
                    }
                }
                chunk = std::exchange(backlog, {});
            }
            bFeeding = false;
            if (!failure.empty())
            {
                bFailed = true;
                bUp     = false;
                plain.clear(); // Nothing from a wrong host.
                backlog.clear();
            }
        }
        if (bNowUp && callbacks.onConnected)
        {
            callbacks.onConnected();
        }
        if (!plain.empty() && callbacks.onBytesReceived)
        {
            callbacks.onBytesReceived(plain);
        }
        if (!failure.empty() && callbacks.onDisconnected)
        {
            callbacks.onDisconnected(failure);
        }
    }

    void onDisconnected(
        const std::string &reason
    )
    {
        bool bWasUp = false;
        {
            const std::scoped_lock lock(mutex);
            bWasUp  = bUp;
            bUp     = false;
            bFailed = true;
        }
        if (bWasUp && callbacks.onDisconnected)
        {
            callbacks.onDisconnected(reason);
        }
    }
};

/* ==== Public Function Implementations ===================================== */

SecureClientTransport::SecureClientTransport
(
    std::shared_ptr<ITransport> pInner,
    std::string                 pinnedFingerprint
)
: m_pImpl(
      std::make_shared<Impl>(std::move(pInner), std::move(pinnedFingerprint))
  )
{
}

SecureClientTransport::~SecureClientTransport()
{
    m_pImpl->pInner->stop();
}

void
SecureClientTransport::setCallbacks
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
                if (const auto pImpl = weak.lock())
                {
                    pImpl->onConnected();
                }
            },
            .onDisconnected =
                [weak](const std::string &reason)
            {
                if (const auto pImpl = weak.lock())
                {
                    pImpl->onDisconnected(reason);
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
SecureClientTransport::start()
{
    return m_pImpl->pInner->start();
}

void
SecureClientTransport::stop()
{
    m_pImpl->pInner->stop();
}

bool
SecureClientTransport::send
(
    std::span<const uint8_t> data
)
{
    const std::scoped_lock lock(m_pImpl->mutex);
    return m_pImpl->bUp && m_pImpl->link.seal(data);
}

void
SecureClientTransport::flush
(
    std::chrono::milliseconds timeout
)
{
    m_pImpl->pInner->flush(timeout);
}

bool
SecureClientTransport::isConnected() const
{
    const std::scoped_lock lock(m_pImpl->mutex);
    return m_pImpl->bUp;
}

std::string
SecureClientTransport::endpointDescription() const
{
    const std::string fingerprint = hostFingerprint();
    std::string       out         = m_pImpl->pInner->endpointDescription();
    if (!fingerprint.empty())
    {
        out += " (encrypted, host key " + fingerprint + ")";
    }
    return out;
}

bool
SecureClientTransport::isLoopbackPeer() const
{
    return m_pImpl->pInner->isLoopbackPeer();
}

std::string
SecureClientTransport::hostFingerprint() const
{
    const std::scoped_lock lock(m_pImpl->mutex);
    return m_pImpl->fingerprint;
}

} // namespace vmxdeck::server_transport
