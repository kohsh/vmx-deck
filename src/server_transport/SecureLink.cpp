/**
 * @file SecureLink.cpp
 * @ingroup vmxdeck_server_transport
 * @brief One end of the secure channel, over a byte sender.
 */

/* ==== Application Includes ================================================ */
#include "SecureLink.h"

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_auth/SecureRandom.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <utility>

namespace vmxdeck::server_transport
{

namespace
{

struct FeedContext
{
    std::vector<uint8_t>     *pPlain;
    const SecureLink::Sender *pSend;
};

void
onPlain
(
    const uint8_t *pData,
    size_t         len,
    void *pUserData // NOLINT(misc-const-correctness): vmxDeckSecureSink_t
)
{
    const auto *pContext = static_cast<const FeedContext *>(pUserData);
    pContext->pPlain->insert(pContext->pPlain->end(), pData, pData + len);
}

void
onWire
(
    const uint8_t *pData,
    size_t         len,
    void *pUserData // NOLINT(misc-const-correctness): vmxDeckSecureSink_t
)
{
    const auto *pContext = static_cast<const FeedContext *>(pUserData);
    (void)(*pContext->pSend)(std::span<const uint8_t>(pData, len));
}

} // namespace

/* ==== Public Function Implementations ===================================== */

SecureLink::SecureLink
(
    Sender sender
)
: m_send(std::move(sender))
{
    m_channel.state = static_cast<uint8_t>(VMXDECK_SECURE_FAILED);
}

SecureLink::~SecureLink()
{
    vmxDeckSecureWipe(&m_channel);
}

bool
SecureLink::startClient()
{
    std::array<uint8_t, VMXDECK_SECURE_KEY_SIZE> random{};
    if (!vmxdeck::client_auth::SecureRandom::fill(random))
    {
        return false;
    }
    vmxDeckSecureInitClient(&m_channel, random.data());
    std::ranges::fill(random, uint8_t{0});
    std::array<uint8_t, VMXDECK_SECURE_CLIENT_HELLO_SIZE> hello{};
    vmxDeckSecureClientHello(&m_channel, hello.data());
    return m_send(hello);
}

bool
SecureLink::startHost
(
    std::span<const uint8_t, VMXDECK_SECURE_KEY_SIZE> secret
)
{
    std::array<uint8_t, VMXDECK_SECURE_KEY_SIZE> random{};
    if (!vmxdeck::client_auth::SecureRandom::fill(random))
    {
        return false;
    }
    vmxDeckSecureInitHost(&m_channel, secret.data(), random.data());
    std::ranges::fill(random, uint8_t{0});
    return true;
}

vmxDeckSecureState_t
SecureLink::feed
(
    std::span<const uint8_t> data,
    std::vector<uint8_t>    &plain
)
{
    FeedContext context{.pPlain = &plain, .pSend = &m_send};
    return vmxDeckSecureFeed(
        &m_channel, data.data(), data.size(), onPlain, onWire, &context
    );
}

bool
SecureLink::seal
(
    std::span<const uint8_t> plain
)
{
    std::array<uint8_t, VMXDECK_SECURE_MAX_RECORD> record{};
    while (!plain.empty())
    {
        const size_t take =
            std::min<size_t>(plain.size(), VMXDECK_SECURE_MAX_PLAIN);
        const size_t size = vmxDeckSecureSeal(
            &m_channel, plain.data(), take, record.data(), record.size()
        );
        if ((size == 0U) ||
            !m_send(std::span<const uint8_t>(record.data(), size)))
        {
            return false;
        }
        plain = plain.subspan(take);
    }
    return true;
}

vmxDeckSecureState_t
SecureLink::state() const
{
    return vmxDeckSecureGetState(&m_channel);
}

SecureLink::Fingerprint
SecureLink::hostFingerprint() const
{
    Fingerprint out{};
    vmxDeckSecureFingerprint(vmxDeckSecureHostKey(&m_channel), out.data());
    return out;
}

} // namespace vmxdeck::server_transport
