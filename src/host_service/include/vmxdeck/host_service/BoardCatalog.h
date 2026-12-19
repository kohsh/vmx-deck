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
 * @brief The board ID a WeAct STM32G474CE deck reports.
 */
inline constexpr uint32_t kBoardIdWeActG474 = 0x04740B01U;

/**
 * @brief The board ID a Pico 2 RP2350 (ARM Cortex-M33) deck reports.
 */
inline constexpr uint32_t kBoardIdPico2Arm = 0x23500A01U;

/**
 * @brief The board ID a Pico 2 RP2350 (Hazard3 RISC-V) deck reports.
 */
inline constexpr uint32_t kBoardIdPico2Riscv = 0x23500501U;

/**
 * @brief The board ID a Waveshare ESP32-P4-Pico deck reports.
 */
inline constexpr uint32_t kBoardIdEsp32P4Pico = 0xE5329401U;

/**
 * @brief The board ID a Feather ESP32-S3 deck reports.
 */
inline constexpr uint32_t kBoardIdEsp32S3Feather = 0xE5325301U;

/**
 * @brief A readable name for @p boardId: the product display name for the
 *        boards the host knows, otherwise "Board 0x…", and "Unknown" for 0
 *        (a deck that didn't say).
 */
[[nodiscard]] std::string boardName(uint32_t boardId);

/**
 * @brief The tag release assets carry for @p boardId's firmware
 *        (`vmxdeck-firmware-<version>-<tag>.embr`, `tools/release/package.py`),
 *        e.g. `"blackpill-f411"`; empty for a board the host doesn't know.
 */
[[nodiscard]] std::string boardReleaseTag(uint32_t boardId);

} // namespace vmxdeck::host_service
