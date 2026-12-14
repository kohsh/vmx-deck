/**
 * @file BoardCatalog.h
 * @ingroup vmxdeck_host_service
 * @brief Names for the boards a deck can report (`ClientStatus::boardId`).
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <cstdint>
#include <string>

namespace vmxdeck::host_service
{

/**
 * @brief The board ID a Black Pill STM32F411CE deck reports: its bootloader's
 *        `VMXDECK_BL_BOARD_ID` (`src/bootloader/boards/stm32f411ce_blackpill`).
 */
inline constexpr uint32_t kBoardIdBlackPillF411 = 0x0F411B01U;

/**
 * @brief A readable name for @p boardId: "Black Pill STM32F411CE" for the
 *        boards the host knows, otherwise "Board 0x…", and "Unknown" for 0
 *        (a deck that didn't say).
 */
[[nodiscard]] std::string boardName(uint32_t boardId);

/**
 * @brief The tag release assets carry for @p boardId's firmware
 *        (`vmxdeck-firmware-<version>-<tag>.embr`, `tools/release/package.py`):
 *        "blackpill-f411"; empty for a board the host doesn't know.
 */
[[nodiscard]] std::string boardReleaseTag(uint32_t boardId);

} // namespace vmxdeck::host_service
