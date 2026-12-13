# Targets:
# - vmxdeck_bootloader_board (`vmxdeck::bootloader_board`): the STM32F411CE
#   Black Pill's flash map, slot and RAM bounds for the bootloader. Pure data,
#   shared by the firmware and the host simulator.

# ==== Sources =================================================================

set(vmxdeck_bootloader_board_sources
  bl_board.c
  include/vmxdeck/bootloader_board/bl_board.h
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

target_compile_features(vmxdeck_bootloader_board PUBLIC c_std_11)
vmxdeck_enable_strict_c_warnings(vmxdeck_bootloader_board)
