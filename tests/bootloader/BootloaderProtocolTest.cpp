/**
 * @file BootloaderProtocolTest.cpp
 * @brief P-* and C-06 tests: bootloader frame encoding and decoding, INFO,
 *        and the frozen wire constants.
 */

#include <embr/boot/protocol/bl_frame.h>
#include <embr/boot/protocol/bl_info.h>
#include <embr/boot/protocol/bl_protocol.h>
#include <vmxdeck/bootloader_board/bl_usb_identity.h>
#include <vmxdeck/wire_protocol/usb_identity.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <random>
#include <string>
#include <vector>

namespace
{

struct Received
{
    uint8_t              type = 0;
    uint8_t              seq  = 0;
    std::vector<uint8_t> payload;
};

class Collector
{
  public:
    Collector()
    {
        embrBootDecoderInit(&decoder);
    }

    void feed(
        const std::vector<uint8_t> &bytes
    )
    {
        embrBootDecoderFeed(
            &decoder, bytes.data(), bytes.size(), &Collector::onFrame, this
        );
    }

    std::vector<Received> frames;
    embrBootDecoder_t     decoder{};

  private:
    static void onFrame(
        const embrBootFrame_t *pFrame,
        void                  *pUser
    )
    {
        auto *self = static_cast<Collector *>(pUser);
        self->frames.push_back(
            {
                .type    = pFrame->type,
                .seq     = pFrame->seq,
                .payload = std::vector<uint8_t>(
                    pFrame->pPayload, pFrame->pPayload + pFrame->payloadLen
                ),
            }
        );
    }
};

std::vector<uint8_t>
encode
(
    uint8_t                     type,
    uint8_t                     seq,
    const std::vector<uint8_t> &payload
)
{
    std::vector<uint8_t> out(EMBR_BOOT_MAX_ENCODED_FRAME);
    size_t               len = 0;
    EXPECT_TRUE(embrBootFrameEncode(
        type, seq, payload.data(), static_cast<uint16_t>(payload.size()),
        out.data(), out.size(), &len
    ));
    out.resize(len);
    return out;
}

} // namespace

// P-01.
TEST(
    BootloaderFrame,
    RoundTripEveryCommandAndSize
)
{
    // Fixed seed: a failure reproduces.
    // NOLINTNEXTLINE(bugprone-random-generator-seed)
    std::mt19937 rng(5);
    for (uint8_t const type : std::initializer_list<uint8_t>{
             0x01,
             0x02,
             0x03,
             0x04,
             0x06,
             0x07,
             0x08,
             0x81,
             0x83,
             0x86,
         })
    {
        for (size_t const size : {
                 size_t{0},
                 size_t{1},
                 size_t{253},
                 size_t{254},
                 size_t{255},
                 size_t{1028},
                 size_t{EMBR_BOOT_MAX_PAYLOAD},
             })
        {
            std::vector<uint8_t> payload(size);
            for (auto &b : payload)
            {
                b = static_cast<uint8_t>(rng() % 3 == 0 ? 0 : rng());
            }
            const auto bytes =
                encode(type, static_cast<uint8_t>(size), payload);
            EXPECT_EQ(bytes.back(), 0);
            EXPECT_EQ(std::count(bytes.begin(), bytes.end(), 0), 1);
            Collector c;
            c.feed(bytes);
            ASSERT_EQ(c.frames.size(), 1U);
            EXPECT_EQ(c.frames[0].type, type);
            EXPECT_EQ(c.frames[0].seq, static_cast<uint8_t>(size));
            EXPECT_EQ(c.frames[0].payload, payload);
        }
    }
}

// P-02.
TEST(
    BootloaderFrame,
    PayloadOverMaximumRefused
)
{
    std::vector<uint8_t> payload(EMBR_BOOT_MAX_PAYLOAD + 1U);
    std::vector<uint8_t> out(EMBR_BOOT_MAX_ENCODED_FRAME + 16U);
    size_t               len = 0;
    EXPECT_FALSE(embrBootFrameEncode(
        1, 0, payload.data(), static_cast<uint16_t>(payload.size()), out.data(),
        out.size(), &len
    ));
}

TEST(
    BootloaderFrame,
    OutputBufferTooSmallRefused
)
{
    std::vector<uint8_t> payload(100, 7);
    std::vector<uint8_t> out(50);
    size_t               len = 0;
    EXPECT_FALSE(embrBootFrameEncode(
        1, 0, payload.data(), 100, out.data(), out.size(), &len
    ));
}

// P-03: bad frames are dropped and the decoder resyncs.
TEST(
    BootloaderFrame,
    CorruptFramesDroppedThenResync
)
{
    const auto good = encode(EMBR_BOOT_CMD_STATUS, 9, {1, 2, 3});
    std::vector<std::vector<uint8_t>> bad;
    auto                              flipped = good;
    flipped[3] =
        static_cast<uint8_t>(static_cast<uint32_t>(flipped[3]) ^ 0x01U);
    bad.push_back(flipped);                         // bad CRC
    bad.emplace_back(good.begin() + 2, good.end()); // truncated
    bad.push_back({0x00});                          // empty frame
    bad.push_back({0x05, 0x01, 0x00});              // COBS error
    const std::string at = "AT+CGMI\r\n";
    bad.emplace_back(at.begin(), at.end());
    bad.back().push_back(0);

    Collector c;
    for (const auto &b : bad)
    {
        c.feed(b);
    }
    EXPECT_TRUE(c.frames.empty());
    c.feed(good);
    ASSERT_EQ(c.frames.size(), 1U);
    EXPECT_EQ(c.frames[0].seq, 9);
}

TEST(
    BootloaderFrame,
    RandomBytesNeverDeliverAndResync
)
{
    // Fixed seed: a failure reproduces.
    // NOLINTNEXTLINE(bugprone-random-generator-seed)
    std::mt19937 rng(17);
    Collector    c;
    for (int i = 0; i < 200; ++i)
    {
        std::vector<uint8_t> junk(rng() % 3000);
        for (auto &b : junk)
        {
            b = static_cast<uint8_t>(rng());
        }
        c.feed(junk);
    }
    const size_t before = c.frames.size();
    c.feed({0});
    c.feed(encode(EMBR_BOOT_CMD_GET_INFO, 1, {}));
    EXPECT_EQ(c.frames.size(), before + 1U);
}

TEST(
    BootloaderFrame,
    OversizeFrameSkippedToNextDelimiter
)
{
    Collector                  c;
    std::vector<uint8_t> const big(EMBR_BOOT_MAX_ENCODED_FRAME + 100U, 0x11);
    c.feed(big);
    c.feed({0});
    c.feed(encode(EMBR_BOOT_CMD_ABORT, 3, {}));
    ASSERT_EQ(c.frames.size(), 1U);
    EXPECT_EQ(c.frames[0].type, EMBR_BOOT_CMD_ABORT);
}

// P-04: wrong sync bytes or major version (an app-protocol frame) are ignored.
TEST(
    BootloaderFrame,
    WrongSyncOrMajorIgnored
)
{
    auto const make = [](uint8_t s0, uint8_t major)
    {
        std::vector<uint8_t> raw = {s0, EMBR_BOOT_SYNC1, major, 1, 0, 0, 0, 0};
        uint32_t             crc = 0xFFFF;
        for (uint8_t const byte : raw)
        {
            crc ^= static_cast<uint32_t>(byte) << 8U;
            for (int i = 0; i < 8; ++i)
            {
                crc = ((crc & 0x8000U) != 0U)
                          ? (((crc << 1U) ^ 0x1021U) & 0xFFFFU)
                          : ((crc << 1U) & 0xFFFFU);
            }
        }
        raw.push_back(static_cast<uint8_t>(crc & 0xFFU));
        raw.push_back(static_cast<uint8_t>(crc >> 8U));
        // COBS by hand: no zero bytes except the header's zeros, so encode simply.
        std::vector<uint8_t> const out(raw.size() + 4);
        std::vector<uint8_t>       enc;
        size_t                     code = 0;
        enc.push_back(1);
        for (uint8_t const b : raw)
        {
            if (b == 0)
            {
                code = enc.size();
                enc.push_back(1);
            }
            else
            {
                enc.push_back(b);
                enc[code]++;
            }
        }
        enc.push_back(0);
        return enc;
    };
    Collector c;
    c.feed(make('X', EMBR_BOOT_PROTOCOL_MAJOR));
    c.feed(make(EMBR_BOOT_SYNC0, 2));
    EXPECT_TRUE(c.frames.empty());
    c.feed(make(EMBR_BOOT_SYNC0, EMBR_BOOT_PROTOCOL_MAJOR));
    EXPECT_EQ(c.frames.size(), 1U);
}

TEST(
    BootloaderFrame,
    ByteAtATime
)
{
    const auto bytes =
        encode(EMBR_BOOT_CMD_WRITE, 200, std::vector<uint8_t>(600, 0));
    Collector c;
    for (uint8_t const b : bytes)
    {
        c.feed({b});
    }
    ASSERT_EQ(c.frames.size(), 1U);
    EXPECT_EQ(c.frames[0].payload.size(), 600U);
}

// P-05, P-06, P-07: INFO.
TEST(
    BootloaderInfo,
    RoundTripWithTlvs
)
{
    embrBootInfo_t in{};
    in.protocolMajor     = 1;
    in.protocolMinor     = 0;
    in.maxPayload        = EMBR_BOOT_MAX_PAYLOAD;
    in.capabilities      = EMBR_BOOT_CAP_ED25519 | EMBR_BOOT_CAP_RESUME;
    in.bootloaderVersion = 0x00010000U;
    in.boardId           = 0xF411B1U;
    in.uid[11]           = 0x42;
    in.slotAddress       = 0x08010000U;
    in.slotSize          = 448U * 1024U;
    in.state             = EMBR_BOOT_STATE_RECEIVING;
    in.entryReason       = EMBR_BOOT_REASON_UNFINISHED;
    in.appStatus         = EMBR_BOOT_APP_UNFINISHED;
    in.uploadStatus      = EMBR_BOOT_UPLOAD_OPEN;
    in.appVersion        = 0x01020003U;
    in.appHashPrefix     = 0xDEADBEEFU;
    in.optionBytes       = 0x00AA0007U;

    std::vector<uint8_t> body(EMBR_BOOT_INFO_PREFIX_SIZE + 64U);
    embrBootInfoEncodePrefix(&in, body.data());
    size_t        len    = EMBR_BOOT_INFO_PREFIX_SIZE;
    const uint8_t keys[] = {0, 1};
    ASSERT_TRUE(embrBootInfoAppendTlv(
        body.data(), body.size(), &len, EMBR_BOOT_TLV_KEY_IDS, keys, 2
    ));
    ASSERT_TRUE(
        embrBootInfoAppendTlv(body.data(), body.size(), &len, 0x7E, nullptr, 0)
    );
    body.resize(len);

    embrBootInfo_t out{};
    ASSERT_TRUE(embrBootInfoDecode(body.data(), body.size(), &out));
    EXPECT_EQ(out.prefixLength, EMBR_BOOT_INFO_PREFIX_SIZE);
    EXPECT_EQ(out.capabilities, in.capabilities);
    EXPECT_EQ(out.uid[11], 0x42);
    EXPECT_EQ(out.slotSize, in.slotSize);
    EXPECT_EQ(out.appHashPrefix, in.appHashPrefix);
    EXPECT_EQ(out.optionBytes, in.optionBytes);

    std::vector<std::pair<uint8_t, size_t>> tlvs;
    EXPECT_TRUE(embrBootInfoForEachTlv(
        body.data(), body.size(),
        [](uint8_t type, const uint8_t *, uint8_t l, void *u)
        {
            static_cast<std::vector<std::pair<uint8_t, size_t>> *>(u)
                ->emplace_back(type, l);
        },
        &tlvs
    ));
    ASSERT_EQ(tlvs.size(), 2U);
    EXPECT_EQ(tlvs[0].first, EMBR_BOOT_TLV_KEY_IDS);
    EXPECT_EQ(tlvs[1].second, 0U);
}

TEST(
    BootloaderInfo,
    LongerPrefixFromAFutureMinorIsAccepted
)
{
    embrBootInfo_t in{};
    in.appVersion = 77;
    std::vector<uint8_t> body(96, 0xEE);
    embrBootInfoEncodePrefix(&in, body.data());
    body[EMBR_BOOT_INFO_PREFIX_LENGTH] = 80;
    body.resize(80);
    const uint8_t tlv[] = {EMBR_BOOT_TLV_CRASH, 5, 1, 0, 0, 0, 8};
    body.insert(body.end(), std::begin(tlv), std::end(tlv));

    embrBootInfo_t out{};
    ASSERT_TRUE(embrBootInfoDecode(body.data(), body.size(), &out));
    EXPECT_EQ(out.appVersion, 77U);
    int count = 0;
    EXPECT_TRUE(embrBootInfoForEachTlv(
        body.data(), body.size(), [](uint8_t, const uint8_t *, uint8_t, void *u)
        { ++*static_cast<int *>(u); }, &count
    ));
    EXPECT_EQ(count, 1);
}

TEST(
    BootloaderInfo,
    TruncatedRejected
)
{
    std::vector<uint8_t> body(EMBR_BOOT_INFO_PREFIX_SIZE);
    embrBootInfo_t const in{};
    embrBootInfoEncodePrefix(&in, body.data());
    embrBootInfo_t out{};
    EXPECT_FALSE(embrBootInfoDecode(body.data(), body.size() - 1U, &out));
    body[EMBR_BOOT_INFO_PREFIX_LENGTH] = 70; // claims more than it has
    EXPECT_FALSE(embrBootInfoDecode(body.data(), body.size(), &out));
    body[EMBR_BOOT_INFO_PREFIX_LENGTH] = 10; // shorter than v1.0's prefix
    EXPECT_FALSE(embrBootInfoDecode(body.data(), body.size(), &out));
}

TEST(
    BootloaderInfo,
    TlvPastTheEndStopsWithoutOverread
)
{
    std::vector<uint8_t> body(EMBR_BOOT_INFO_PREFIX_SIZE);
    embrBootInfo_t const in{};
    embrBootInfoEncodePrefix(&in, body.data());
    const uint8_t good[] = {9, 1, 0xAA};
    body.insert(body.end(), std::begin(good), std::end(good));
    body.push_back(10);
    body.push_back(200); // runs past the end
    body.push_back(1);
    int count = 0;
    EXPECT_FALSE(embrBootInfoForEachTlv(
        body.data(), body.size(), [](uint8_t, const uint8_t *, uint8_t, void *u)
        { ++*static_cast<int *>(u); }, &count
    ));
    EXPECT_EQ(count, 1);

    body.resize(EMBR_BOOT_INFO_PREFIX_SIZE + 3U + 1U); // a lone type byte
    count = 0;
    EXPECT_FALSE(embrBootInfoForEachTlv(
        body.data(), body.size(), [](uint8_t, const uint8_t *, uint8_t, void *u)
        { ++*static_cast<int *>(u); }, &count
    ));
    EXPECT_EQ(count, 1);
}

TEST(
    BootloaderInfo,
    AppendTlvRefusesWhenFull
)
{
    std::vector<uint8_t> buf(10);
    size_t               len    = 8;
    const uint8_t        data[] = {1, 2};
    EXPECT_FALSE(
        embrBootInfoAppendTlv(buf.data(), buf.size(), &len, 1, data, 2)
    );
    EXPECT_EQ(len, 8U);
    EXPECT_TRUE(
        embrBootInfoAppendTlv(buf.data(), buf.size(), &len, 1, nullptr, 0)
    );
    EXPECT_EQ(len, 10U);
}

// C-06: wire constants against a frozen table. Any change fails the build.
static_assert(EMBR_BOOT_CMD_GET_INFO == 0x01U);
static_assert(EMBR_BOOT_CMD_BEGIN == 0x02U);
static_assert(EMBR_BOOT_CMD_WRITE == 0x03U);
static_assert(EMBR_BOOT_CMD_FINISH == 0x04U);
static_assert(EMBR_BOOT_CMD_INSTALL_RESERVED == 0x05U);
static_assert(EMBR_BOOT_CMD_STATUS == 0x06U);
static_assert(EMBR_BOOT_CMD_ABORT == 0x07U);
static_assert(EMBR_BOOT_CMD_REBOOT == 0x08U);
static_assert(EMBR_BOOT_ERR_UNSAFE_POWER == 15);
static_assert(EMBR_BOOT_ERR_CONSENT_DENIED == 14);
static_assert(EMBR_BOOT_ERR_NOT_ERASED == 10);
static_assert(EMBR_BOOT_INFO_PREFIX_SIZE == 64U);
static_assert(EMBR_BOOT_INFO_OPTION_BYTES == 60U);
static_assert(EMBR_BOOT_HEADER_SIZE == 8U);

// C-07 (part): the bootloader's strings score 0 in released hosts'
// scoreSerialPort(): no "VXD-" serial, no "VMX Deck" anywhere.
TEST(
    BootloaderUsbIdentity,
    StringsAvoidReleasedHostMatches
)
{
    const std::string manufacturer = VMXDECK_BL_USB_MANUFACTURER_STR;
    const std::string product      = VMXDECK_BL_USB_PRODUCT_STR;
    const std::string serial       = VMXDECK_BL_USB_SERIAL_PREFIX_STR;
    EXPECT_EQ(manufacturer.find("VMX Deck"), std::string::npos);
    EXPECT_EQ(product.find("VMX Deck"), std::string::npos);
    EXPECT_EQ(product.find("VMX Deck Audio Controller"), std::string::npos);
    EXPECT_NE(serial.rfind("VXD-", 0), 0U);
}

// Hosts follow a deck into its bootloader by the copy in usb_identity.h.
TEST(
    BootloaderUsbIdentity,
    HostCopyMatchesTheBootloader
)
{
    EXPECT_STREQ(
        VMXDECK_USB_BOOTLOADER_MANUFACTURER_STR, VMXDECK_BL_USB_MANUFACTURER_STR
    );
    EXPECT_STREQ(
        VMXDECK_USB_BOOTLOADER_PRODUCT_STR, VMXDECK_BL_USB_PRODUCT_STR
    );
    EXPECT_STREQ(
        VMXDECK_USB_BOOTLOADER_SERIAL_PREFIX_STR,
        VMXDECK_BL_USB_SERIAL_PREFIX_STR
    );
}
