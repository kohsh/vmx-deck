# Targets:
# - vmxdeck_bootloader_board (`vmxdeck::bootloader_board`): the board's flash
#   map, slot and RAM bounds for the bootloader (the family's bl_board.c with
#   the board's include/vmxdeck/bootloader_board/bl_board_params.h). Pure
#   data, shared by the firmware and the host simulator. flash_map.cmake holds
#   the same map for the apps' link (client, the test apps); bl_board.c checks
#   they agree.
# - vmxdeck_bootloader_bsp (`vmxdeck::bootloader_bsp`, firmware only): the
#   board support package for the family's Embr Boot port (the family's
#   bl_bsp.c): clocks, the update button, USB and the LCD.
#
# The family's sources are in src/bootloader/boards/<VMXDECK_BOARD_PACKAGE>/,
# the board's own headers in src/bootloader/boards/<VMXDECK_BOARD>/include/.

# ==== Target Definition =======================================================

add_library(vmxdeck_bootloader_board STATIC
  ${VMXDECK_BOOTLOADER_BOARD_PACKAGE_DIR}/bl_board.c
)
add_library(vmxdeck::bootloader_board ALIAS vmxdeck_bootloader_board)

# ==== Include Directories =====================================================

target_include_directories(vmxdeck_bootloader_board
  PUBLIC
    ${VMXDECK_BOOTLOADER_BOARD_DIR}/include
    ${VMXDECK_BOOTLOADER_BOARD_PACKAGE_DIR}/include
    # The keys every bootloader trusts (vmxdeck/bootloader/bl_keys.h).
    ${CMAKE_CURRENT_SOURCE_DIR}/../include
)

# ==== Link Libraries ==========================================================

target_link_libraries(vmxdeck_bootloader_board
  PUBLIC embr::boot_core
)
# The ESP32 boards program 256 bytes at once, and their state words 4 bytes
# apart: boot_core 2.1.2 programs each state word with its own 4 bytes
# (embrBootSlotStateProgramBytes()); an older one would write a page over the
# next words.
if(VMXDECK_BOOTLOADER_BOARD_PACKAGE_DIR MATCHES "esp32_common$")
  embr_require(boot_core 2.1.2)
endif()

# ==== Compile Features & Options ==============================================

vmxdeck_target_flash_map(vmxdeck_bootloader_board)
target_compile_features(vmxdeck_bootloader_board PUBLIC c_std_11)
vmxdeck_enable_strict_c_warnings(vmxdeck_bootloader_board)

# ==== Board Support Package (firmware) ========================================

if(VMXDECK_TARGET STREQUAL "firmware")
  add_library(vmxdeck_bootloader_bsp STATIC
    ${VMXDECK_BOOTLOADER_BOARD_PACKAGE_DIR}/bl_bsp.c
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
