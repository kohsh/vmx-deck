/**
 * @file bl_board_params.h
 * @ingroup vmxdeck_bootloader_board
 * @brief The STM32F411CE Black Pill's own bootloader values: its board ID,
 *        its flash sectors and app slot, and its clocks, LCD DMA and USB pin
 *        function for the STM32F4 port (the rest is stm32_common's).
 */
#pragma once

/* ==== Defines ============================================================= */

/** @brief Board ID images must carry. */
#define VMXDECK_BL_BOARD_ID 0x0F411B01UL

/** @brief Number of flash sectors. */
#define VMXDECK_BL_SECTOR_COUNT 8U
/** @brief The flash sectors: four of 16 KB, one of 64 KB, three of 128 KB. */
#define VMXDECK_BL_SECTORS                                                      \
    {                                                                           \
        {0U, 0x08000000UL, 16UL * 1024UL},  {1U, 0x08004000UL, 16UL * 1024UL},  \
        {2U, 0x08008000UL, 16UL * 1024UL},  {3U, 0x0800C000UL, 16UL * 1024UL},  \
        {4U, 0x08010000UL, 64UL * 1024UL},  {5U, 0x08020000UL, 128UL * 1024UL}, \
        {6U, 0x08040000UL, 128UL * 1024UL}, {7U, 0x08060000UL, 128UL * 1024UL}, \
    }

/** @brief The app slot: sectors 4–7. */
#define VMXDECK_BL_SLOT_ADDRESS 0x08010000UL
/** @brief The app slot's size. */
#define VMXDECK_BL_SLOT_SIZE (448UL * 1024UL)
/** @brief The first sector of the slot. */
#define VMXDECK_BL_SLOT_FIRST_SECTOR 4U

/** @brief Flash programs in words (no ECC): state words 4 bytes apart. */
#define VMXDECK_BL_PROGRAM_GRANULE 4U
/** @brief No flash ECC to keep from double-writing. */
#define VMXDECK_BL_STRICT_ECC false

/** @brief SPI1 at PCLK2 / 4 (BR = 1). */
#define VMXDECK_BL_LCD_SPI_BAUD_RATE 1U
/** @brief The LCD's TX DMA: DMA2 stream 3 channel 3 (SPI1_TX). */
#define VMXDECK_BL_LCD_DMA .pDmaStream = DMA2_Stream3, .dmaChannel = 3U
/** @brief 25 MHz crystal: 96 MHz SYSCLK, 48 MHz USB and APB1. */
#define VMXDECK_BL_CLOCK                                                       \
    {                                                                          \
        .pllM         = 25U,                                                   \
        .pllN         = 192U,                                                  \
        .pllP         = 2U,                                                    \
        .pllQ         = 4U,                                                    \
        .apb1Div      = 2U,                                                    \
        .flashLatency = 3U,                                                    \
        .sysclkHz     = 96000000UL,                                            \
    }
/** @brief USB's pins' alternate function: OTG FS on AF10. */
#define VMXDECK_BL_USB_AF 10U
