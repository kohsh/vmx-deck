/**
 * @file FirmwareImageTest.cpp
 * @brief U-* tests: the firmware image header, CRC-32/MPEG-2, the body hash
 *        and Ed25519 checks.
 */

#include "TestKeys.h"

#include <embr/boot/image/crc32.h>
#include <embr/boot/image/image_crypto.h>
#include <embr/boot/image/image_header.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <random>
#include <string>
#include <vector>

using namespace vmxdeck::bltest;

namespace
{

constexpr uint32_t kBoard   = 0x00F411B1U;
constexpr uint32_t kLoad    = 0x08010200U;
constexpr uint32_t kMaxBody = 458240U;

const embrBootImageLimits_t kLimits = {
    .boardId       = kBoard,
    .loadAddress   = kLoad,
    .maxBodySize   = kMaxBody,
    .protocolMinor = 0,
};

/** @brief Reference byte-wise CRC-32/MPEG-2. */
uint32_t
crcMpeg2Bytes
(
    const uint8_t *pData,
    size_t         len
)
{
    uint32_t crc = 0xFFFFFFFFU;
    for (size_t i = 0; i < len; ++i)
    {
        crc ^= static_cast<uint32_t>(pData[i]) << 24U;
        for (int bit = 0; bit < 8; ++bit)
        {
            crc = ((crc & 0x80000000U) != 0U) ? ((crc << 1U) ^ 0x04C11DB7U)
                                              : (crc << 1U);
        }
    }
    return crc;
}

std::vector<uint8_t>
hexBytes
(
    const std::string &hex
)
{
    std::vector<uint8_t> out;
    for (size_t i = 0; i + 1 < hex.size(); i += 2)
    {
        out.push_back(
            static_cast<uint8_t>(std::stoul(hex.substr(i, 2), nullptr, 16))
        );
    }
    return out;
}

std::array<uint8_t, EMBR_BOOT_IMAGE_HEADER_SIZE>
validHeader()
{
    return sealHeader(describeBody(makeBody(4096), kBoard, kLoad), nullptr);
}

} // namespace

// U-03: the CRC unit's algorithm.
TEST(
    FirmwareImageCrc,
    ReferenceMatchesPublishedCheckValue
)
{
    const std::string check = "123456789";
    EXPECT_EQ(
        crcMpeg2Bytes(
            reinterpret_cast<const uint8_t *>(check.data()), check.size()
        ),
        0x0376E6E7U
    );
}

TEST(
    FirmwareImageCrc,
    WordwiseEqualsBytewiseOverBigEndianWords
)
{
    // Fixed seed: a failure reproduces.
    // NOLINTNEXTLINE(bugprone-random-generator-seed)
    std::mt19937 rng(7);
    for (int trial = 0; trial < 50; ++trial)
    {
        std::vector<uint8_t> words(size_t{4} * (1U + (rng() % 64U)));
        for (auto &b : words)
        {
            b = static_cast<uint8_t>(rng());
        }
        std::vector<uint8_t> bigEndian(words.size());
        for (size_t i = 0; i < words.size(); i += 4)
        {
            bigEndian[i]     = words[i + 3];
            bigEndian[i + 1] = words[i + 2];
            bigEndian[i + 2] = words[i + 1];
            bigEndian[i + 3] = words[i];
        }
        EXPECT_EQ(
            embrBootImageCrc32Update(
                EMBR_BOOT_IMAGE_CRC32_INIT, words.data(), words.size()
            ),
            crcMpeg2Bytes(bigEndian.data(), bigEndian.size())
        );
    }
}

TEST(
    FirmwareImageCrc,
    KnownWordVector
)
{
    // The STM32 CRC unit's documented result for one word 0x12345678 after reset.
    EXPECT_EQ(
        embrBootImageCrc32Word(EMBR_BOOT_IMAGE_CRC32_INIT, 0x12345678U),
        0xDF8A8A2BU
    );
}

TEST(
    FirmwareImageCrc,
    ChunkedEqualsWhole
)
{
    const auto body = makeBody(1024);
    uint32_t   crc  = EMBR_BOOT_IMAGE_CRC32_INIT;
    for (size_t i = 0; i < body.size(); i += 12)
    {
        crc = embrBootImageCrc32Update(
            crc, &body[i], std::min<size_t>(12, body.size() - i)
        );
    }
    EXPECT_EQ(
        crc, embrBootImageCrc32Update(
                 EMBR_BOOT_IMAGE_CRC32_INIT, body.data(), body.size()
             )
    );
}

// U-01, U-02: the body hash is SHA-512 truncated to 32 bytes.
TEST(
    FirmwareImageHash,
    Sha512AbcPrefix
)
{
    const std::string   abc = "abc";
    embrBootImageHash_t hash;
    embrBootImageHashInit(&hash);
    embrBootImageHashUpdate(
        &hash, reinterpret_cast<const uint8_t *>(abc.data()), abc.size()
    );
    std::array<uint8_t, 32> out{};
    embrBootImageHashFinal(&hash, out.data());
    const auto expected = hexBytes(
        "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a"
    );
    EXPECT_EQ(std::vector<uint8_t>(out.begin(), out.end()), expected);
}

TEST(
    FirmwareImageHash,
    Sha512EmptyPrefix
)
{
    embrBootImageHash_t hash;
    embrBootImageHashInit(&hash);
    std::array<uint8_t, 32> out{};
    embrBootImageHashFinal(&hash, out.data());
    const auto expected = hexBytes(
        "cf83e1357eefb8bdf1542850d66d8007d620e4050b5715dc83f4a921d36ce9ce"
    );
    EXPECT_EQ(std::vector<uint8_t>(out.begin(), out.end()), expected);
}

TEST(
    FirmwareImageHash,
    RandomChunksEqualOneCall
)
{
    const auto          body = makeBody(100000, 3);
    embrBootImageHash_t whole;
    embrBootImageHashInit(&whole);
    embrBootImageHashUpdate(&whole, body.data(), body.size());
    std::array<uint8_t, 32> expected{};
    embrBootImageHashFinal(&whole, expected.data());

    // Fixed seed: a failure reproduces.
    // NOLINTNEXTLINE(bugprone-random-generator-seed)
    std::mt19937        rng(11);
    embrBootImageHash_t chunked;
    embrBootImageHashInit(&chunked);
    for (size_t pos = 0; pos < body.size();)
    {
        const size_t n =
            std::min<size_t>(1 + (rng() % 4096), body.size() - pos);
        embrBootImageHashUpdate(&chunked, &body[pos], n);
        pos += n;
    }
    std::array<uint8_t, 32> got{};
    embrBootImageHashFinal(&chunked, got.data());
    EXPECT_EQ(got, expected);
}

// U-04: round trip.
TEST(
    FirmwareImageHeader,
    RoundTrip
)
{
    embrBootImageHeader_t in = describeBody(makeBody(256), kBoard, kLoad);
    in.minProtocolMinor      = 3;
    in.flags                 = EMBR_BOOT_IMAGE_FLAG_DEBUG;
    in.gitSha[0]             = 0xAB;
    in.keyId                 = 1;
    in.signature[63]         = 0x5A;
    in.headerCrc             = 0x11223344U;
    std::array<uint8_t, 256> raw{};
    embrBootImageHeaderEncode(&in, raw.data());
    embrBootImageHeader_t out{};
    embrBootImageHeaderDecode(raw.data(), &out);
    std::array<uint8_t, EMBR_BOOT_IMAGE_HEADER_SIZE> again{};
    embrBootImageHeaderEncode(&out, again.data());
    EXPECT_EQ(again, raw) << "decode then encode gives the same bytes";
    EXPECT_EQ(out.headerCrc, in.headerCrc);
    EXPECT_EQ(out.signature[63], in.signature[63]);
    EXPECT_EQ(embrBootImageReadU32(raw.data()), EMBR_BOOT_IMAGE_MAGIC);
    EXPECT_EQ(raw[0], 'E');
    EXPECT_EQ(raw[3], 'W');
    EXPECT_EQ(raw[EMBR_BOOT_IMAGE_OFF_RESERVED_A], 0xFF);
    EXPECT_EQ(raw[EMBR_BOOT_IMAGE_OFF_RESERVED_C], 0xFF);
}

TEST(
    FirmwareImageHeader,
    ValidHeaderPasses
)
{
    const auto raw = validHeader();
    EXPECT_EQ(
        embrBootImageHeaderCheck(raw.data(), &kLimits, true),
        EMBR_BOOT_IMAGE_HEADER_OK
    );
}

// U-05: each wrong field gets its own reason.
TEST(
    FirmwareImageHeader,
    EachWrongFieldHasItsReason
)
{
    struct Case
    {
        void (*mutate)(embrBootImageHeader_t &);
        embrBootImageHeaderVerdict_t verdict;
    };
    const Case cases[] = {
        {
            .mutate  = [](embrBootImageHeader_t &h) { h.headerVersion = 0; },
            .verdict = EMBR_BOOT_IMAGE_HEADER_BAD_VERSION,
        },
        {
            .mutate  = [](embrBootImageHeader_t &h) { h.headerVersion = 2; },
            .verdict = EMBR_BOOT_IMAGE_HEADER_BAD_VERSION,
        },
        {
            .mutate  = [](embrBootImageHeader_t &h) { h.headerSize = 255; },
            .verdict = EMBR_BOOT_IMAGE_HEADER_BAD_SIZE,
        },
        {
            .mutate  = [](embrBootImageHeader_t &h) { h.boardId ^= 1U; },
            .verdict = EMBR_BOOT_IMAGE_HEADER_WRONG_BOARD,
        },
        {
            .mutate  = [](embrBootImageHeader_t &h) { h.loadAddress += 4U; },
            .verdict = EMBR_BOOT_IMAGE_HEADER_BAD_LOAD_ADDRESS,
        },
        {
            .mutate  = [](embrBootImageHeader_t &h) { h.bodySize = 0; },
            .verdict = EMBR_BOOT_IMAGE_HEADER_BODY_EMPTY,
        },
        {
            .mutate = [](embrBootImageHeader_t &h)
            { h.bodySize = kMaxBody + 4U; },
            .verdict = EMBR_BOOT_IMAGE_HEADER_BODY_TOO_LARGE,
        },
        {
            .mutate  = [](embrBootImageHeader_t &h) { h.bodySize = 1001; },
            .verdict = EMBR_BOOT_IMAGE_HEADER_BODY_UNALIGNED,
        },
        {
            .mutate  = [](embrBootImageHeader_t &h) { h.minProtocolMinor = 1; },
            .verdict = EMBR_BOOT_IMAGE_HEADER_NEEDS_NEWER_BOOTLOADER,
        },
        {
            .mutate  = [](embrBootImageHeader_t &h) { h.signatureScheme = 7; },
            .verdict = EMBR_BOOT_IMAGE_HEADER_UNKNOWN_SIGNATURE_SCHEME,
        },
    };
    for (const auto &c : cases)
    {
        embrBootImageHeader_t header =
            describeBody(makeBody(4096), kBoard, kLoad);
        c.mutate(header);
        std::array<uint8_t, 256> raw{};
        embrBootImageHeaderEncode(&header, raw.data());
        embrBootImageHeaderSeal(raw.data());
        EXPECT_EQ(
            embrBootImageHeaderCheck(raw.data(), &kLimits, true), c.verdict
        );
    }
}

TEST(
    FirmwareImageHeader,
    LargestBodyAccepted
)
{
    embrBootImageHeader_t header = describeBody(makeBody(16), kBoard, kLoad);
    header.bodySize              = kMaxBody;
    std::array<uint8_t, 256> raw{};
    embrBootImageHeaderEncode(&header, raw.data());
    embrBootImageHeaderSeal(raw.data());
    EXPECT_EQ(
        embrBootImageHeaderCheck(raw.data(), &kLimits, true),
        EMBR_BOOT_IMAGE_HEADER_OK
    );
}

TEST(
    FirmwareImageHeader,
    MagicCheckedOnlyWhenAsked
)
{
    auto raw = validHeader();
    raw[0]   = 0xFF;
    EXPECT_EQ(
        embrBootImageHeaderCheck(raw.data(), &kLimits, true),
        EMBR_BOOT_IMAGE_HEADER_BAD_MAGIC
    );
    EXPECT_EQ(
        embrBootImageHeaderCheck(raw.data(), &kLimits, false),
        EMBR_BOOT_IMAGE_HEADER_OK
    );
}

// U-06: every single-bit flip is rejected.
TEST(
    FirmwareImageHeader,
    EverySingleBitFlipRejected
)
{
    const auto good = validHeader();
    for (size_t bit = 0; bit < size_t{256} * 8U; ++bit)
    {
        auto raw       = good;
        raw[bit / 8U] ^= static_cast<uint8_t>(1U << (bit % 8U));
        EXPECT_NE(
            embrBootImageHeaderCheck(raw.data(), &kLimits, true),
            EMBR_BOOT_IMAGE_HEADER_OK
        ) << "bit "
          << bit;
    }
}

// U-07.
TEST(
    FirmwareImageHeader,
    MinProtocolMinorAgainstBootloader
)
{
    for (uint16_t const need : std::initializer_list<uint16_t>{0, 1, 2})
    {
        embrBootImageHeader_t header =
            describeBody(makeBody(64), kBoard, kLoad);
        header.minProtocolMinor = need;
        std::array<uint8_t, 256> raw{};
        embrBootImageHeaderEncode(&header, raw.data());
        embrBootImageHeaderSeal(raw.data());
        const embrBootImageLimits_t limits = {
            .boardId       = kBoard,
            .loadAddress   = kLoad,
            .maxBodySize   = kMaxBody,
            .protocolMinor = 1,
        };
        EXPECT_EQ(
            embrBootImageHeaderCheck(raw.data(), &limits, true),
            need > 1 ? EMBR_BOOT_IMAGE_HEADER_NEEDS_NEWER_BOOTLOADER
                     : EMBR_BOOT_IMAGE_HEADER_OK
        );
    }
}

// U-08: unknown flags and reserved bytes are accepted but covered by the CRC.
TEST(
    FirmwareImageHeader,
    ReservedBytesAcceptedAndCovered
)
{
    embrBootImageHeader_t header = describeBody(makeBody(64), kBoard, kLoad);
    header.flags                 = 0xFFFE;
    std::array<uint8_t, 256> raw{};
    embrBootImageHeaderEncode(&header, raw.data());
    raw[EMBR_BOOT_IMAGE_OFF_RESERVED_A + 3] = 0x12;
    raw[EMBR_BOOT_IMAGE_OFF_RESERVED_C]     = 0x34;
    embrBootImageHeaderSeal(raw.data());
    EXPECT_EQ(
        embrBootImageHeaderCheck(raw.data(), &kLimits, true),
        EMBR_BOOT_IMAGE_HEADER_OK
    );
    raw[EMBR_BOOT_IMAGE_OFF_RESERVED_C] = 0x35;
    EXPECT_EQ(
        embrBootImageHeaderCheck(raw.data(), &kLimits, true),
        EMBR_BOOT_IMAGE_HEADER_BAD_CRC
    );
}

// U-09: Ed25519.
TEST(
    FirmwareImageSignature,
    Rfc8032TestOne
)
{
    const auto secret = hexBytes(
        "9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60"
    );
    const auto pub = hexBytes(
        "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a"
    );
    const auto sig = hexBytes(
        "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
        "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b"
    );
    std::array<uint8_t, 64> sk{};
    std::array<uint8_t, 32> pk{};
    std::array<uint8_t, 32> seed{};
    std::ranges::copy(secret, seed.begin());
    crypto_ed25519_key_pair(sk.data(), pk.data(), seed.data());
    EXPECT_EQ(std::vector<uint8_t>(pk.begin(), pk.end()), pub);
    EXPECT_EQ(crypto_ed25519_check(sig.data(), pub.data(), nullptr, 0), 0);
}

TEST(
    FirmwareImageSignature,
    SignedHeaderChecksAndTamperingFails
)
{
    const TestKey key(1);
    const TestKey other(2);
    const auto    raw =
        sealHeader(describeBody(makeBody(512), kBoard, kLoad), &key);
    EXPECT_TRUE(embrBootImageSignatureCheck(raw.data(), key.publicKey.data()));
    EXPECT_FALSE(
        embrBootImageSignatureCheck(raw.data(), other.publicKey.data())
    );

    auto badSig                                = raw;
    badSig[EMBR_BOOT_IMAGE_OFF_SIGNATURE + 10] = static_cast<uint8_t>(
        static_cast<uint32_t>(badSig[EMBR_BOOT_IMAGE_OFF_SIGNATURE + 10]) ^
        0x01U
    );
    EXPECT_FALSE(
        embrBootImageSignatureCheck(badSig.data(), key.publicKey.data())
    );

    for (size_t const offset :
         {size_t{4}, size_t{EMBR_BOOT_IMAGE_OFF_BODY_HASH}, size_t{127}})
    {
        auto tampered    = raw;
        tampered[offset] = static_cast<uint8_t>(
            static_cast<uint32_t>(tampered[offset]) ^ 0x80U
        );
        EXPECT_FALSE(
            embrBootImageSignatureCheck(tampered.data(), key.publicKey.data())
        ) << offset;
    }

    auto badKey = key.publicKey;
    badKey[0] = static_cast<uint8_t>(static_cast<uint32_t>(badKey[0]) ^ 0x01U);
    EXPECT_FALSE(embrBootImageSignatureCheck(raw.data(), badKey.data()));
}

TEST(
    FirmwareImageSignature,
    BytesOutsideSignedRangeDoNotAffectIt
)
{
    const TestKey key(1);
    auto raw = sealHeader(describeBody(makeBody(512), kBoard, kLoad), &key);
    raw[0]   = 0;                               // the magic
    raw[EMBR_BOOT_IMAGE_OFF_RESERVED_C] = 0x00; // reserved_c
    raw[EMBR_BOOT_IMAGE_OFF_HEADER_CRC] = static_cast<uint8_t>(
        static_cast<uint32_t>(raw[EMBR_BOOT_IMAGE_OFF_HEADER_CRC]) ^ 0xFFU
    ); // the CRC
    EXPECT_TRUE(embrBootImageSignatureCheck(raw.data(), key.publicKey.data()));
}

// U-12: frozen offsets.
static_assert(EMBR_BOOT_IMAGE_OFF_BOARD_ID == 8U);
static_assert(EMBR_BOOT_IMAGE_OFF_BODY_SIZE == 16U);
static_assert(EMBR_BOOT_IMAGE_OFF_VERSION == 56U);
static_assert(EMBR_BOOT_IMAGE_OFF_SIGNATURE_SCHEME == 128U);
static_assert(EMBR_BOOT_IMAGE_OFF_SIGNATURE == 132U);
static_assert(EMBR_BOOT_IMAGE_OFF_HEADER_CRC == 252U);
static_assert(EMBR_BOOT_IMAGE_MAGIC == 0x57464D45U);
