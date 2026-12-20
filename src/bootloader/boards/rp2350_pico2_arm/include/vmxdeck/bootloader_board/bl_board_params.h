/**
 * @file bl_board_params.h
 * @ingroup vmxdeck_bootloader_board
 * @brief RP2350 ARM Cortex-M33 board ID and architecture selector.
 */
#pragma once

/** @brief Board ID images must carry for Pico 2 ARM. */
#define VMXDECK_BL_BOARD_ID 0x23500A01UL

/** @brief Bootloader target architecture for vector validation. */
#define VMXDECK_BL_ARCH EMBR_BOOT_ARCH_ARM_CORTEX_M
