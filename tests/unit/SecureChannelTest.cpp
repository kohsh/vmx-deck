/**
 * @file SecureChannelTest.cpp
 * @brief Unit tests for the secure channel: the C channel, the host key and
 *        the secure transports around an in-memory link.
 */

/* ==== Library Includes ==================================================== */
#include "EndpointRecorder.h"

#include <gtest/gtest.h>
#include <vmxdeck/client_auth/HostKey.h>
#include <vmxdeck/secure_channel/secure_channel.h>
#include <vmxdeck/server_transport/InMemoryTransport.h>
#include <vmxdeck/server_transport/SecureClientTransport.h>
#include <vmxdeck/server_transport/SecureHostTransport.h>

/* ==== Standard Library Includes =========================================== */
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace
{

using vmxdeck::client_auth::HostKey;
using vmxdeck::server_transport::InMemoryTransport;
using vmxdeck::server_transport::SecureClientTransport;
using vmxdeck::server_transport::SecureHostTransport;
using vmxdeck::testing::EndpointRecorder;

using Bytes = std::vector<uint8_t>;

/* ==== Static Function Implementations ===================================== */

/** @brief 32 bytes of @p fill: a key or random input for tests. */
std::array<uint8_t, VMXDECK_SECURE_KEY_SIZE>
filled
(
    uint8_t fill
)
{
    std::array<uint8_t, VMXDECK_SECURE_KEY_SIZE> out{};
    out.fill(fill);
    return out;
}

void
append
(
    const uint8_t *pData,
    size_t         len,
    void          *pUserData
)
{
    auto *pOut = static_cast<Bytes *>(pUserData);
    pOut->insert(pOut->end(), pData, pData + len);
}

/** @brief Both ends of a channel in memory, the handshake done. */
struct ChannelPair
{
    vmxDeckSecureChannel_t client{};
    vmxDeckSecureChannel_t host{};

    ChannelPair()
    {
        const auto hostSecret   = filled(0x11U);
        const auto hostRandom   = filled(0x22U);
        const auto clientRandom = filled(0x33U);
        vmxDeckSecureInitHost(&host, hostSecret.data(), hostRandom.data());
        vmxDeckSecureInitClient(&client, clientRandom.data());

        std::array<uint8_t, VMXDECK_SECURE_CLIENT_HELLO_SIZE> hello{};
        vmxDeckSecureClientHello(&client, hello.data());
        Bytes reply;
        EXPECT_EQ(
            vmxDeckSecureFeed(
                &host, hello.data(), hello.size(), nullptr, append, &reply
            ),
            VMXDECK_SECURE_ESTABLISHED
        );
        EXPECT_EQ(reply.size(), VMXDECK_SECURE_HOST_HELLO_SIZE);
        EXPECT_EQ(
            vmxDeckSecureFeed(
                &client, reply.data(), reply.size(), nullptr, nullptr, nullptr
            ),
            VMXDECK_SECURE_ESTABLISHED
        );
    }

    /** @brief Seals @p plain from @p from. */
    static Bytes seal(
        vmxDeckSecureChannel_t &from,
        const Bytes            &plain
    )
    {
        Bytes record(plain.size() + VMXDECK_SECURE_RECORD_OVERHEAD);
        record.resize(vmxDeckSecureSeal(
            &from, plain.data(), plain.size(), record.data(), record.size()
        ));
        return record;
    }

    /** @brief Feeds @p wire to @p to, @p chunk bytes at a time. */
    static Bytes open(
        vmxDeckSecureChannel_t &to,
        const Bytes            &wire,
        vmxDeckSecureState_t   &state,
        size_t                  chunk = 4096U
    )
    {
        Bytes plain;
        for (size_t at = 0U; at < wire.size(); at += chunk)
        {
            state = vmxDeckSecureFeed(
                &to, &wire[at], std::min(chunk, wire.size() - at), append,
                nullptr, &plain
            );
        }
        return plain;
    }
};

/** @brief A host and a client, each wrapped, on an in-memory link. */
struct SecurePair
{
    std::shared_ptr<InMemoryTransport>                     pHostInner;
    std::shared_ptr<InMemoryTransport>                     pClientInner;
    std::shared_ptr<SecureHostTransport>                   pHost;
    std::shared_ptr<vmxdeck::server_transport::ITransport> pClient;
    EndpointRecorder                                       hostRec;
    EndpointRecorder                                       clientRec;

    SecurePair(
        const std::shared_ptr<const HostKey> &pKey,
        bool                                  bRequireSecure,
        bool                                  bClientSecure,
        const std::string                    &pin = {}
    )
    {
        std::tie(pHostInner, pClientInner) = InMemoryTransport::createPair();
        pHost = std::make_shared<SecureHostTransport>(
            pHostInner, pKey, bRequireSecure
        );
        if (bClientSecure)
        {
            pClient =
                std::make_shared<SecureClientTransport>(pClientInner, pin);
        }
        else
        {
            pClient = pClientInner;
        }
        pHost->setCallbacks(hostRec.makeCallbacks());
        pClient->setCallbacks(clientRec.makeCallbacks());
    }

    /** @brief Starts both ends: the in-memory link connects (and the
     *         handshake runs) at once. */
    void start() const
    {
        EXPECT_TRUE(pHost->start());
        EXPECT_TRUE(pClient->start());
    }

    ~SecurePair()
    {
        pClient->stop();
        pHost->stop();
    }
    SecurePair(const SecurePair &)            = delete;
    SecurePair &operator=(const SecurePair &) = delete;
};

/* ==== Tests =============================================================== */

TEST(
    SecureChannelTest,
    RecordsRoundTripBothWaysInAnyChunks
)
{
    ChannelPair          pair;
    vmxDeckSecureState_t state = VMXDECK_SECURE_FAILED;

    const Bytes toHost = {0x01U, 0x02U, 0x00U, 0x03U};
    Bytes       wire   = ChannelPair::seal(pair.client, toHost);
    const Bytes more   = ChannelPair::seal(pair.client, {0xAAU});
    wire.insert(wire.end(), more.begin(), more.end());
    EXPECT_EQ(
        ChannelPair::open(pair.host, wire, state, 1U),
        (Bytes{0x01U, 0x02U, 0x00U, 0x03U, 0xAAU})
    );
    EXPECT_EQ(state, VMXDECK_SECURE_ESTABLISHED);

    const Bytes big(VMXDECK_SECURE_MAX_PLAIN, 0x5AU);
    EXPECT_EQ(
        ChannelPair::open(
            pair.client, ChannelPair::seal(pair.host, big), state
        ),
        big
    );
    EXPECT_EQ(state, VMXDECK_SECURE_ESTABLISHED);
    // Encrypted: the plaintext does not appear on the wire.
    const Bytes sealed = ChannelPair::seal(pair.host, Bytes(16U, 0x00U));
    EXPECT_NE(
        Bytes(sealed.begin() + VMXDECK_SECURE_RECORD_OVERHEAD, sealed.end()),
        Bytes(16U, 0x00U)
    );
}

TEST(
    SecureChannelTest,
    BothEndsAgreeOnTheHostKey
)
{
    const ChannelPair pair;
    const auto        pKey = HostKey::fromSecret(filled(0x11U));
    EXPECT_EQ(
        Bytes(
            vmxDeckSecureHostKey(&pair.client),
            vmxDeckSecureHostKey(&pair.client) + VMXDECK_SECURE_KEY_SIZE
        ),
        Bytes(pKey->publicKey().begin(), pKey->publicKey().end())
    );
    EXPECT_EQ(pKey->fingerprint().size(), 2U * VMXDECK_SECURE_FINGERPRINT_SIZE);
}

TEST(
    SecureChannelTest,
    AlteredReplayedOrReorderedRecordsFail
)
{
    vmxDeckSecureState_t state = VMXDECK_SECURE_ESTABLISHED;
    {
        ChannelPair pair;
        Bytes       record  = ChannelPair::seal(pair.client, {1U, 2U, 3U});
        record.back()      ^= 0x01U;
        EXPECT_TRUE(ChannelPair::open(pair.host, record, state).empty());
        EXPECT_EQ(state, VMXDECK_SECURE_FAILED);
        // Failed for good.
        EXPECT_EQ(
            vmxDeckSecureSeal(
                &pair.host, record.data(), 1U, record.data(), 64U
            ),
            0U
        );
    }
    {
        ChannelPair pair;
        const Bytes record = ChannelPair::seal(pair.client, {1U});
        EXPECT_EQ(ChannelPair::open(pair.host, record, state), Bytes{1U});
        EXPECT_TRUE(ChannelPair::open(pair.host, record, state).empty());
        EXPECT_EQ(state, VMXDECK_SECURE_FAILED);
    }
    {
        ChannelPair pair;
        const Bytes first  = ChannelPair::seal(pair.client, {1U});
        const Bytes second = ChannelPair::seal(pair.client, {2U});
        EXPECT_TRUE(ChannelPair::open(pair.host, second, state).empty());
        EXPECT_EQ(state, VMXDECK_SECURE_FAILED);
    }
    {
        ChannelPair pair;
        Bytes       tooLong = {0xFFU, 0xFFU};
        tooLong.resize(64U, 0U);
        (void)ChannelPair::open(pair.host, tooLong, state);
        EXPECT_EQ(state, VMXDECK_SECURE_FAILED);
    }
}

TEST(
    SecureChannelTest,
    ABadHelloOrWeakKeyFails
)
{
    const auto secret = filled(0x11U);
    const auto random = filled(0x22U);

    vmxDeckSecureChannel_t host{};
    vmxDeckSecureInitHost(&host, secret.data(), random.data());
    Bytes hello(VMXDECK_SECURE_CLIENT_HELLO_SIZE, 0x00U);
    hello[2] = 'X'; // not the magic
    EXPECT_EQ(
        vmxDeckSecureFeed(
            &host, hello.data(), hello.size(), nullptr, nullptr, nullptr
        ),
        VMXDECK_SECURE_FAILED
    );

    // The magic with an all-zero (small-order) key: refused, no reply.
    vmxDeckSecureInitHost(&host, secret.data(), random.data());
    std::copy_n(vmxDeckSecureMagic, VMXDECK_SECURE_MAGIC_SIZE, hello.begin());
    Bytes reply;
    EXPECT_EQ(
        vmxDeckSecureFeed(
            &host, hello.data(), hello.size(), nullptr, append, &reply
        ),
        VMXDECK_SECURE_FAILED
    );
    EXPECT_TRUE(reply.empty());
}

TEST(
    SecureChannelTest,
    TheHostKeyIsKeptInItsFile
)
{
    const auto file =
        std::filesystem::temp_directory_path() / "vmxdeck-host-key-test.txt";
    std::filesystem::remove(file);

    std::string error;
    const auto  pFirst = HostKey::loadOrCreate(file, error);
    ASSERT_NE(pFirst, nullptr) << error;
    EXPECT_TRUE(error.empty());
    const auto pAgain = HostKey::loadOrCreate(file, error);
    ASSERT_NE(pAgain, nullptr);
    EXPECT_EQ(pAgain->fingerprint(), pFirst->fingerprint());
    EXPECT_EQ(pAgain->secret(), pFirst->secret());

    // A key for one run only differs every time.
    EXPECT_NE(
        HostKey::loadOrCreate({}, error)->fingerprint(),
        HostKey::loadOrCreate({}, error)->fingerprint()
    );

    // A damaged file is reported, never replaced.
    {
        std::ofstream out(file, std::ios::trunc);
        out << "not a key\n";
    }
    EXPECT_EQ(HostKey::loadOrCreate(file, error), nullptr);
    EXPECT_FALSE(error.empty());
    std::ifstream in(file);
    std::string   line;
    std::getline(in, line);
    EXPECT_EQ(line, "not a key");
    in.close();
    std::filesystem::remove(file);
}

TEST(
    SecureTransportTest,
    ASecureClientAndHostTalkInPlainFramesAbove
)
{
    const auto pKey = HostKey::fromSecret(filled(0x44U));
    SecurePair pair(pKey, true, true, pKey->fingerprint());
    pair.pHostInner->setMaxReceiveChunkSize(3U);

    // The host's session may speak before the client's mode is known.
    const Bytes early = {0x10U, 0x20U};
    EXPECT_TRUE(pair.pHost->send(early));
    pair.start();

    ASSERT_TRUE(pair.clientRec.waitConnects(1));
    EXPECT_TRUE(pair.pClient->isConnected());
    EXPECT_TRUE(pair.pHost->isEncrypted());
    EXPECT_EQ(pair.clientRec.copyReceived(), early);

    const Bytes up = {0x01U, 0x00U, 0x02U};
    EXPECT_TRUE(pair.pClient->send(up));
    EXPECT_EQ(pair.hostRec.copyReceived(), up);
    const Bytes down(3000U, 0x7EU); // more than one record
    EXPECT_TRUE(pair.pHost->send(down));
    Bytes expected = early;
    expected.insert(expected.end(), down.begin(), down.end());
    EXPECT_EQ(pair.clientRec.copyReceived(), expected);
    EXPECT_NE(
        pair.pClient->endpointDescription().find(pKey->fingerprint()),
        std::string::npos
    );
}

TEST(
    SecureTransportTest,
    AClientPinnedToAnotherKeyGetsNothing
)
{
    const auto pKey   = HostKey::fromSecret(filled(0x44U));
    const auto pOther = HostKey::fromSecret(filled(0x55U));
    SecurePair pair(pKey, true, true, pOther->fingerprint());
    EXPECT_TRUE(pair.pHost->send(Bytes{0x99U}));
    pair.start();

    EXPECT_EQ(pair.clientRec.connectCount, 0);
    EXPECT_EQ(pair.clientRec.disconnectCount, 1);
    EXPECT_NE(
        pair.clientRec.lastDisconnectReason.find(pKey->fingerprint()),
        std::string::npos
    );
    EXPECT_TRUE(pair.clientRec.copyReceived().empty());
    EXPECT_FALSE(pair.pClient->send(Bytes{0x01U}));
    EXPECT_TRUE(pair.hostRec.copyReceived().empty());
}

TEST(
    SecureTransportTest,
    APlainClientIsRefusedOnlyWhenEncryptionIsRequired
)
{
    const auto  pKey  = HostKey::fromSecret(filled(0x44U));
    const Bytes frame = {0x03U, 0x01U, 0x02U, 0x00U};
    {
        SecurePair pair(pKey, true, false);
        EXPECT_TRUE(pair.pHost->send(Bytes{0x42U}));
        pair.start();
        EXPECT_TRUE(pair.pClient->send(frame));
        EXPECT_EQ(pair.hostRec.disconnectCount, 1);
        EXPECT_FALSE(pair.pHost->isConnected());
        EXPECT_TRUE(pair.hostRec.copyReceived().empty());
        EXPECT_TRUE(pair.clientRec.copyReceived().empty()); // nothing held
                                                            // leaks
    }
    {
        SecurePair pair(pKey, false, false);
        EXPECT_TRUE(pair.pHost->send(Bytes{0x42U}));
        pair.start();
        EXPECT_TRUE(pair.pClient->send(frame));
        EXPECT_EQ(pair.hostRec.disconnectCount, 0);
        EXPECT_EQ(pair.hostRec.copyReceived(), frame);
        EXPECT_EQ(pair.clientRec.copyReceived(), Bytes{0x42U});
        EXPECT_FALSE(pair.pHost->isEncrypted());
    }
}

} // namespace
