/**
 * @file bl_board_params.h
 * @ingroup vmxdeck_bootloader_board
 * @brief RP2350 Hazard3 RISC-V board ID and architecture selector.
 */
#pragma once

/** @brief Board ID images must carry for Pico 2 RISC-V. */
#define VMXDECK_BL_BOARD_ID 0x23500501UL

/** @brief Bootloader target architecture for vector validation. */
#define VMXDECK_BL_ARCH EMBR_BOOT_ARCH_RISCV
