/**
 * @file ClientAuthTest.cpp
 * @brief Unit tests for `vmxdeck::client_auth`: SHA-256 and the pairing store.
 */

/* ==== Library Includes ==================================================== */
#include <gtest/gtest.h>
#include <vmxdeck/client_auth/PairingStore.h>
#include <vmxdeck/client_auth/Sha256.h>

/* ==== Standard Library Includes =========================================== */
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace
{

using namespace std::chrono_literals;
using vmxdeck::client_auth::PairingStore;
using vmxdeck::client_auth::Sha256;

/* ==== Static Function Implementations ===================================== */

std::string
hex
(
    const vmxdeck::client_auth::Sha256Digest &digest
)
{
    std::string out;
    for (const uint8_t b : digest)
    {
        std::array<char, 3U> buf{};
        (void)std::snprintf(buf.data(), buf.size(), "%02x", b);
        out += buf.data();
    }
    return out;
}

std::string
sha256Hex
(
    std::string_view text
)
{
    return hex(
        Sha256::digest(
            std::span<const uint8_t>(
                reinterpret_cast<const uint8_t *>(text.data()), text.size()
            )
        )
    );
}

/** @brief A clock the test moves by hand. */
struct ManualClock
{
    std::chrono::system_clock::time_point now =
        std::chrono::system_clock::time_point(std::chrono::hours(500000));

    PairingStore::Clock fn()
    {
        return [this]
        {
            return now;
        };
    }
};

/** @brief A file path removed again when the test ends. */
struct TempFile
{
    std::filesystem::path path;

    explicit TempFile(
        const std::string &name
    )
    : path(std::filesystem::temp_directory_path() / name)
    {
        std::filesystem::remove(path);
    }
    ~TempFile()
    {
        std::error_code ec;
        std::filesystem::remove(path, ec);
    }
    TempFile(const TempFile &)            = delete;
    TempFile &operator=(const TempFile &) = delete;
};

/** @brief A code other than @p code. */
uint32_t
otherCode
(
    uint32_t code
)
{
    return (code + 1U) % 1000000U;
}

} // namespace

/* ==== Tests =============================================================== */

TEST(
    ClientAuthTest,
    Sha256MatchesNistVectors
)
{
    EXPECT_EQ(
        sha256Hex(""),
        "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"
    );
    EXPECT_EQ(
        sha256Hex("abc"),
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
    );
    EXPECT_EQ(
        sha256Hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
        "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"
    );
    EXPECT_EQ(
        sha256Hex(std::string(1000000U, 'a')),
        "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"
    );
}

TEST(
    ClientAuthTest,
    EqualConstantTimeComparesWholeDigest
)
{
    const auto a = Sha256::digest({});
    auto       b = a;
    EXPECT_TRUE(Sha256::equalConstantTime(a, b));
    b.back() ^= 1U;
    EXPECT_FALSE(Sha256::equalConstantTime(a, b));
}

TEST(
    ClientAuthTest,
    ApprovePairsWithoutACode
)
{
    PairingStore store;
    int          changes = 0;
    store.setChangeCallback([&] { ++changes; });

    const auto pairing = store.approve("Laptop · Chrome");
    ASSERT_TRUE(pairing.has_value());
    EXPECT_EQ(pairing->device.name, "Laptop · Chrome");
    EXPECT_FALSE(store.activeCode().has_value());
    const auto device = store.authenticate(pairing->token);
    ASSERT_TRUE(device.has_value());
    EXPECT_EQ(device->id, pairing->device.id);
    EXPECT_EQ(store.devices().size(), 1U);
    EXPECT_GE(changes, 1);
}

TEST(
    ClientAuthTest,
    PairIssuesTokenThatAuthenticates
)
{
    PairingStore store;
    int          changes = 0;
    store.setChangeCallback([&] { ++changes; });

    const auto code = store.beginPairing();
    ASSERT_TRUE(code.has_value());
    EXPECT_LT(code->code, 1000000U);
    EXPECT_EQ(code->text().size(), 6U);
    ASSERT_TRUE(store.activeCode().has_value());

    const auto pairing = store.pair(code->code, "Phone \x01 Safari");
    ASSERT_TRUE(pairing.has_value());
    EXPECT_EQ(pairing->device.name, "Phone   Safari")
        << "controls become spaces";
    EXPECT_FALSE(store.activeCode().has_value()) << "a code pairs once";
    EXPECT_FALSE(store.pair(code->code, "Again").has_value());

    const auto device = store.authenticate(pairing->token);
    ASSERT_TRUE(device.has_value());
    EXPECT_EQ(device->id, pairing->device.id);
    ASSERT_EQ(store.devices().size(), 1U);
    EXPECT_GE(changes, 2);

    auto wrong  = pairing->token;
    wrong[0]   ^= 0xFFU;
    EXPECT_FALSE(store.authenticate(wrong).has_value());
    EXPECT_FALSE(store.authenticate(std::span<const uint8_t>()).has_value());

    EXPECT_TRUE(store.revoke(pairing->device.id));
    EXPECT_FALSE(store.revoke(pairing->device.id));
    EXPECT_FALSE(store.authenticate(pairing->token).has_value());
    EXPECT_TRUE(store.devices().empty());
}

TEST(
    ClientAuthTest,
    CodeExpiresAndWrongGuessesCancelIt
)
{
    ManualClock  clock;
    PairingStore store({}, clock.fn());

    auto code = store.beginPairing();
    ASSERT_TRUE(code.has_value());
    clock.now += PairingStore::kCodeLifetime + 1s;
    EXPECT_FALSE(store.activeCode().has_value());
    EXPECT_FALSE(store.pair(code->code, "Late").has_value());

    code = store.beginPairing();
    ASSERT_TRUE(code.has_value());
    for (uint32_t i = 0U; i < PairingStore::kMaxCodeAttempts; ++i)
    {
        EXPECT_FALSE(store.pair(otherCode(code->code), "Guess").has_value());
    }
    EXPECT_FALSE(store.activeCode().has_value());
    EXPECT_FALSE(store.pair(code->code, "Right, too late").has_value());

    code = store.beginPairing();
    ASSERT_TRUE(code.has_value());
    store.cancelPairing();
    EXPECT_FALSE(store.pair(code->code, "Cancelled").has_value());
}

TEST(
    ClientAuthTest,
    EmptyNameGetsDefault
)
{
    PairingStore store;
    const auto   code = store.beginPairing();
    ASSERT_TRUE(code.has_value());
    const auto pairing = store.pair(code->code, "");
    ASSERT_TRUE(pairing.has_value());
    EXPECT_EQ(pairing->device.name, "Unnamed device");
}

TEST(
    ClientAuthTest,
    DevicesPersistAcrossStores
)
{
    const TempFile                    file("vmxdeck-pairing-test.txt");
    vmxdeck::client_auth::AccessToken token{};
    std::string                       id;
    {
        PairingStore store(file.path);
        const auto   code = store.beginPairing();
        ASSERT_TRUE(code.has_value());
        const auto pairing = store.pair(code->code, "Laptop · Firefox");
        ASSERT_TRUE(pairing.has_value());
        token = pairing->token;
        id    = pairing->device.id;
        EXPECT_TRUE(store.lastError().empty()) << store.lastError();
    }
    ASSERT_TRUE(std::filesystem::exists(file.path));

    PairingStore reloaded(file.path);
    const auto   devices = reloaded.devices();
    ASSERT_EQ(devices.size(), 1U);
    EXPECT_EQ(devices[0].id, id);
    EXPECT_EQ(devices[0].name, "Laptop · Firefox");
    EXPECT_TRUE(reloaded.authenticate(token).has_value());

    reloaded.revokeAll();
    PairingStore empty(file.path);
    EXPECT_TRUE(empty.devices().empty());
}

TEST(
    ClientAuthTest,
    DeviceCapDropsLeastRecentlySeen
)
{
    ManualClock  clock;
    PairingStore store({}, clock.fn());

    std::optional<vmxdeck::client_auth::Pairing> first;
    for (size_t i = 0U; i <= PairingStore::kMaxDevices; ++i)
    {
        clock.now       += 1s;
        const auto code  = store.beginPairing();
        ASSERT_TRUE(code.has_value());
        const auto pairing = store.pair(code->code, "Device");
        ASSERT_TRUE(pairing.has_value());
        if (i == 0U)
        {
            first = pairing;
        }
    }
    EXPECT_EQ(store.devices().size(), PairingStore::kMaxDevices);
    ASSERT_TRUE(first.has_value());
    EXPECT_FALSE(store.authenticate(first->token).has_value());
}
