# Targets:
# - vmxdeck_bootloader_board (`vmxdeck::bootloader_board`): the Adafruit
#   ESP32-S3 Feather's flash map, state sector, and slot.
# - vmxdeck_bootloader_bsp (`vmxdeck::bootloader_bsp`, firmware only): board
#   support package for Embr Boot's ESP-IDF port, and the boot configuration
#   (embrBootEspidfConfigure()) shared with the 2nd-stage bootloader
#   (board.cmake: EMBR_ESPIDF_BOOTLOADER_SOURCES).

# ==== Sources =================================================================

set(vmxdeck_bootloader_board_sources
  bl_board.c
  include/vmxdeck/bootloader_board/bl_board.h
  include/vmxdeck/bootloader_board/bl_platform.h
  include/vmxdeck/bootloader_board/bl_usb_identity.h
)

# ==== Target Definition =======================================================

add_library(vmxdeck_bootloader_board STATIC ${vmxdeck_bootloader_board_sources})
add_library(vmxdeck::bootloader_board ALIAS vmxdeck_bootloader_board)

# ==== Include Directories =====================================================

target_include_directories(vmxdeck_bootloader_board
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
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
    VMXDECK_FLASH_BOARD_ID=${VMXDECK_FLASH_BOARD_ID}UL
    VMXDECK_FLASH_INFO_BLOCK_ADDRESS=${VMXDECK_FLASH_INFO_BLOCK_ADDRESS}UL
    VMXDECK_FLASH_STATE_ADDRESS=${VMXDECK_FLASH_STATE_ADDRESS}UL
)

target_compile_features(vmxdeck_bootloader_board PUBLIC c_std_11)
vmxdeck_enable_strict_c_warnings(vmxdeck_bootloader_board)

# ==== Board Support Package (firmware) ========================================

if(VMXDECK_TARGET STREQUAL "firmware")
  add_library(vmxdeck_bootloader_bsp STATIC
    bl_bsp.c
    include/vmxdeck/bootloader_board/bl_bsp.h
    include/vmxdeck/bootloader_board/bl_app_platform.h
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
