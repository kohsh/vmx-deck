# Targets:
# - vmxdeck_bootloader_board (`vmxdeck::bootloader_board`): the STM32F411CE
#   Black Pill's flash map, slot and RAM bounds for the bootloader. Pure data,
#   shared by the firmware and the host simulator.
# - vmxdeck_bootloader_bsp (`vmxdeck::bootloader_bsp`, firmware only): the
#   board support package for Embr Boot's STM32F4 port: clocks, the update
#   button, USB pins and the LCD.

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

# ==== Board Support Package (firmware) ========================================

if(VMXDECK_TARGET STREQUAL "firmware")
  add_library(vmxdeck_bootloader_bsp STATIC
    bl_bsp.c
    include/vmxdeck/bootloader_board/bl_bsp.h
  )
  add_library(vmxdeck::bootloader_bsp ALIAS vmxdeck_bootloader_bsp)
  target_link_libraries(vmxdeck_bootloader_bsp
    PUBLIC
      vmxdeck::bootloader_board
      embr::boot_port_stm32f4
  )
  target_compile_options(vmxdeck_bootloader_bsp PRIVATE -Os)
  vmxdeck_enable_strict_c_warnings(vmxdeck_bootloader_bsp)
endif()
