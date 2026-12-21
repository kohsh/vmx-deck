/**
 * @file bl_board_params.h
 * @ingroup vmxdeck_bootloader_board
 * @brief The WeAct STM32G474CE Core's own bootloader values: its board ID,
 *        its flash pages and app slot, and its clocks and LCD DMA for the
 *        STM32G4 port (the rest is stm32_common's).
 */
#pragma once

/* ==== Defines ============================================================= */

/** @brief Board ID images must carry. */
#define VMXDECK_BL_BOARD_ID 0x04740B01UL

/** @brief Number of 2 KB flash pages across both banks. */
#define VMXDECK_BL_SECTOR_COUNT 256U

/** @brief One 2 KB page, and runs of 4, 16 and 64 of them. */
#define VMXDECK_BL_G4_PAGE_1(base)                                             \
    {(base), 0x08000000UL + ((uint32_t)(base) * 2048UL), 2048UL}
#define VMXDECK_BL_G4_PAGES_4(base)                                            \
    VMXDECK_BL_G4_PAGE_1((base) + 0U), VMXDECK_BL_G4_PAGE_1((base) + 1U),      \
        VMXDECK_BL_G4_PAGE_1((base) + 2U), VMXDECK_BL_G4_PAGE_1((base) + 3U)
#define VMXDECK_BL_G4_PAGES_16(base)                                           \
    VMXDECK_BL_G4_PAGES_4((base) + 0U), VMXDECK_BL_G4_PAGES_4((base) + 4U),    \
        VMXDECK_BL_G4_PAGES_4((base) + 8U),                                    \
        VMXDECK_BL_G4_PAGES_4((base) + 12U)
#define VMXDECK_BL_G4_PAGES_64(base)                                           \
    VMXDECK_BL_G4_PAGES_16((base) + 0U), VMXDECK_BL_G4_PAGES_16((base) + 16U), \
        VMXDECK_BL_G4_PAGES_16((base) + 32U),                                  \
        VMXDECK_BL_G4_PAGES_16((base) + 48U)
/** @brief The flash pages: 256 of 2 KB. */
#define VMXDECK_BL_SECTORS                                                     \
    {                                                                          \
        VMXDECK_BL_G4_PAGES_64(0U),                                            \
        VMXDECK_BL_G4_PAGES_64(64U),                                           \
        VMXDECK_BL_G4_PAGES_64(128U),                                          \
        VMXDECK_BL_G4_PAGES_64(192U),                                          \
    }

/** @brief The app slot: pages 24–255. */
#define VMXDECK_BL_SLOT_ADDRESS 0x0800C000UL
/** @brief The app slot's size (464 KB). */
#define VMXDECK_BL_SLOT_SIZE (464UL * 1024UL)
/** @brief The first page of the slot. */
#define VMXDECK_BL_SLOT_FIRST_SECTOR 24U

/** @brief Flash programs in ECC double-words: state words 8 bytes apart. */
#define VMXDECK_BL_PROGRAM_GRANULE 8U
/** @brief Flash ECC: a double-word is written once between erases. */
#define VMXDECK_BL_STRICT_ECC true

/** @brief SPI1 at PCLK2 / 8 (BR = 2). */
#define VMXDECK_BL_LCD_SPI_BAUD_RATE 2U
/** @brief The LCD's TX DMA: DMA1 channel 1, DMAMUX1 request 11 (SPI1_TX). */
#define VMXDECK_BL_LCD_DMA .pDmaChannel = DMA1_Channel1, .dmamuxReqId = 11U
/** @brief 8 MHz crystal: 170 MHz SYSCLK, HSI48 + CRS for 48 MHz USB. */
#define VMXDECK_BL_CLOCK                                                       \
    {                                                                          \
        .pllM         = 2U,                                                    \
        .pllN         = 85U,                                                   \
        .pllR         = 2U,                                                    \
        .apb1Div      = 1U,                                                    \
        .apb2Div      = 1U,                                                    \
        .flashLatency = 4U,                                                    \
        .bRange1Boost = true,                                                  \
        .bUseHsi48Usb = true,                                                  \
        .sysclkHz     = 170000000UL,                                           \
    }
/* USB's pins need no alternate function (no VMXDECK_BL_USB_AF). */
