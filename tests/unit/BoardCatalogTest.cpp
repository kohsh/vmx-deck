/**
 * @file BoardCatalogTest.cpp
 * @brief Unit tests for `vmxdeck::host_service::BoardCatalog`.
 */

/* ==== Library Includes ==================================================== */
#include <gtest/gtest.h>
#include <vmxdeck/host_service/BoardCatalog.h>

/* ==== Standard Library Includes =========================================== */
#include <array>
#include <cstdint>
#include <set>
#include <string_view>

namespace
{

using vmxdeck::host_service::boardName;
using vmxdeck::host_service::boardReleaseTag;
using vmxdeck::host_service::kBoardIdBlackPillF411;
using vmxdeck::host_service::kBoardIdEsp32P4Pico;
using vmxdeck::host_service::kBoardIdEsp32S3Feather;
using vmxdeck::host_service::kBoardIdPico2Arm;
using vmxdeck::host_service::kBoardIdPico2Riscv;
using vmxdeck::host_service::kBoardIdWeActG474;

struct ExpectedBoard
{
    uint32_t         id;
    std::string_view name;
    std::string_view tag;
};

constexpr std::array kExpectedBoards{
    ExpectedBoard{
        .id   = kBoardIdBlackPillF411,
        .name = "Black Pill STM32F411CE",
        .tag  = "blackpill-f411",
    },
    ExpectedBoard{
        .id   = kBoardIdWeActG474,
        .name = "WeAct STM32G474CE",
        .tag  = "weact-g474",
    },
    ExpectedBoard{
        .id   = kBoardIdPico2Arm,
        .name = "Pico 2 RP2350 (ARM)",
        .tag  = "pico2-rp2350-arm",
    },
    ExpectedBoard{
        .id   = kBoardIdPico2Riscv,
        .name = "Pico 2 RP2350 (RISC-V)",
        .tag  = "pico2-rp2350-riscv",
    },
    ExpectedBoard{
        .id   = kBoardIdEsp32P4Pico,
        .name = "Waveshare ESP32-P4-Pico",
        .tag  = "esp32p4-pico",
    },
    ExpectedBoard{
        .id   = kBoardIdEsp32S3Feather,
        .name = "Feather ESP32-S3",
        .tag  = "esp32s3-feather",
    },
};

} // namespace

/* ==== Tests =============================================================== */

TEST(
    BoardCatalogTest,
    KnowsAllSixCanonicalBoardsWithDistinctIdsAndTags
)
{
    std::set<uint32_t>         seenIds;
    std::set<std::string_view> seenNames;
    std::set<std::string_view> seenTags;

    for (const auto &board : kExpectedBoards)
    {
        EXPECT_EQ(boardName(board.id), board.name);
        EXPECT_EQ(boardReleaseTag(board.id), board.tag);
        EXPECT_TRUE(seenIds.insert(board.id).second);
        EXPECT_TRUE(seenNames.insert(board.name).second);
        EXPECT_TRUE(seenTags.insert(board.tag).second);
    }

    EXPECT_EQ(seenIds.size(), 6U);
    EXPECT_NE(kBoardIdPico2Arm, kBoardIdPico2Riscv);
}

TEST(
    BoardCatalogTest,
    FormatsUnknownAndZeroBoardIds
)
{
    EXPECT_EQ(boardName(0U), "Unknown");
    EXPECT_TRUE(boardReleaseTag(0U).empty());

    EXPECT_EQ(boardName(0x12345678U), "Board 0x12345678");
    EXPECT_TRUE(boardReleaseTag(0x12345678U).empty());
}
