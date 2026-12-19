/**
 * @file BoardCatalog.cpp
 * @brief Board IDs to names.
 */

/* ==== Application Includes ================================================ */
#include <vmxdeck/host_service/BoardCatalog.h>

/* ==== Standard Library Includes =========================================== */
#include <array>
#include <cstdio>
#include <string_view>

namespace vmxdeck::host_service
{

namespace
{

struct KnownBoard
{
    uint32_t         id;
    std::string_view name;
    std::string_view releaseTag;
};

constexpr std::array kKnownBoards{
    KnownBoard{
        .id         = kBoardIdBlackPillF411,
        .name       = "Black Pill STM32F411CE",
        .releaseTag = "blackpill-f411",
    },
    KnownBoard{
        .id         = kBoardIdWeActG474,
        .name       = "WeAct STM32G474CE",
        .releaseTag = "weact-g474",
    },
    KnownBoard{
        .id         = kBoardIdPico2Arm,
        .name       = "Pico 2 RP2350 (ARM)",
        .releaseTag = "pico2-rp2350-arm",
    },
    KnownBoard{
        .id         = kBoardIdPico2Riscv,
        .name       = "Pico 2 RP2350 (RISC-V)",
        .releaseTag = "pico2-rp2350-riscv",
    },
    KnownBoard{
        .id         = kBoardIdEsp32P4Pico,
        .name       = "Waveshare ESP32-P4-Pico",
        .releaseTag = "esp32p4-pico",
    },
    KnownBoard{
        .id         = kBoardIdEsp32S3Feather,
        .name       = "Feather ESP32-S3",
        .releaseTag = "esp32s3-feather",
    },
};

} // namespace

std::string
boardName
(
    uint32_t boardId
)
{
    if (boardId == 0U)
    {
        return "Unknown";
    }
    for (const auto &board : kKnownBoards)
    {
        if (board.id == boardId)
        {
            return std::string(board.name);
        }
    }
    std::array<char, 24> text{};
    (void)std::snprintf(
        text.data(), text.size(), "Board 0x%08X", static_cast<unsigned>(boardId)
    );
    return text.data();
}

std::string
boardReleaseTag
(
    uint32_t boardId
)
{
    for (const auto &board : kKnownBoards)
    {
        if (board.id == boardId)
        {
            return std::string(board.releaseTag);
        }
    }
    return {};
}

} // namespace vmxdeck::host_service
