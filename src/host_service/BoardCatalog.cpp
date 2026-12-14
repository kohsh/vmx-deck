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
