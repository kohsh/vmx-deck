# Targets:
# - vmxdeck_bootloader_board (`vmxdeck::bootloader_board`): Pico 2 (RP2350 RISC-V)
#   flash map, dedicated state sector, slot, and RAM bounds.
# - vmxdeck_bootloader_bsp (`vmxdeck::bootloader_bsp`, firmware only): board
#   support package for Embr Boot's RP2350 port.

# ==== Sources =================================================================

set(vmxdeck_bootloader_board_sources
  ${CMAKE_CURRENT_SOURCE_DIR}/../rp2350_pico2_common/bl_board.c
  include/vmxdeck/bootloader_board/bl_board_isa.h
  ${CMAKE_CURRENT_SOURCE_DIR}/../rp2350_pico2_common/include/vmxdeck/bootloader_board/bl_board.h
  ${CMAKE_CURRENT_SOURCE_DIR}/../rp2350_pico2_common/include/vmxdeck/bootloader_board/bl_platform.h
  ${CMAKE_CURRENT_SOURCE_DIR}/../rp2350_pico2_common/include/vmxdeck/bootloader_board/bl_usb_identity.h
)

# ==== Target Definition =======================================================

add_library(vmxdeck_bootloader_board STATIC ${vmxdeck_bootloader_board_sources})
add_library(vmxdeck::bootloader_board ALIAS vmxdeck_bootloader_board)

# ==== Include Directories =====================================================

target_include_directories(vmxdeck_bootloader_board
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../rp2350_pico2_common/include
)

# ==== Link Libraries ==========================================================

target_link_libraries(vmxdeck_bootloader_board
  PUBLIC embr::boot_core
)

# ==== Compile Features & Options ==============================================

include(${CMAKE_CURRENT_SOURCE_DIR}/flash_map.cmake)
target_compile_definitions(vmxdeck_bootloader_board
  PRIVATE
    VMXDECK_FLASH_SLOT_ADDRESS=${VMXDECK_FLASH_SLOT_ADDRESS}UL
    VMXDECK_FLASH_SLOT_SIZE=${VMXDECK_FLASH_SLOT_SIZE}UL
    VMXDECK_FLASH_RAM_ADDRESS=${VMXDECK_FLASH_RAM_ADDRESS}UL
    VMXDECK_FLASH_RAM_SIZE=${VMXDECK_FLASH_RAM_SIZE}UL
    VMXDECK_FLASH_BOARD_ID=${VMXDECK_FLASH_BOARD_ID}UL
    VMXDECK_FLASH_INFO_BLOCK_ADDRESS=${VMXDECK_FLASH_INFO_BLOCK_ADDRESS}UL
)

target_compile_features(vmxdeck_bootloader_board PUBLIC c_std_11)
vmxdeck_enable_strict_c_warnings(vmxdeck_bootloader_board)

# ==== Board Support Package (firmware) ========================================

if(VMXDECK_TARGET STREQUAL "firmware")
  add_library(vmxdeck_bootloader_bsp STATIC
    ${CMAKE_CURRENT_SOURCE_DIR}/../rp2350_pico2_common/bl_bsp.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../rp2350_pico2_common/include/vmxdeck/bootloader_board/bl_bsp.h
  )
  add_library(vmxdeck::bootloader_bsp ALIAS vmxdeck_bootloader_bsp)
  target_link_libraries(vmxdeck_bootloader_bsp
    PUBLIC
      vmxdeck::bootloader_board
      ${VMXDECK_BOOT_PORT_TARGET}
  )
  target_compile_options(vmxdeck_bootloader_bsp PRIVATE -Os)
  vmxdeck_enable_strict_c_warnings(vmxdeck_bootloader_bsp)
endif()
