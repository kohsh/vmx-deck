# Raspberry Pi Pico 2 (RP2350 Hazard3 RISC-V) Board Support Package (BSP).

# ==== Sources =================================================================

set(vmxdeck_board_strict_sources
  ${CMAKE_CURRENT_SOURCE_DIR}/../rp2350_pico2_common/board_boot.c
  ${CMAKE_CURRENT_SOURCE_DIR}/../rp2350_pico2_common/board_config.c
  ${CMAKE_CURRENT_SOURCE_DIR}/../rp2350_pico2_common/board_irqs.c
)

# ==== Target Definition =======================================================

add_library(vmxdeck_board OBJECT
  ${vmxdeck_board_strict_sources}
)
add_library(vmxdeck::board ALIAS vmxdeck_board)

# ==== Include Directories =====================================================

target_include_directories(vmxdeck_board
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../rp2350_pico2_common
    ${CMAKE_CURRENT_SOURCE_DIR}/../..
)

# ==== Link Libraries ==========================================================

target_link_libraries(vmxdeck_board
  PRIVATE
    embr::hal_backend
    embr::drv
    ${VMXDECK_BOOT_APP_PORT_TARGET}
)

target_include_directories(vmxdeck_board
  PRIVATE
    $<TARGET_PROPERTY:${VMXDECK_EMBR_BOARD_TARGET},INTERFACE_INCLUDE_DIRECTORIES>
)

# The bootloader board's flash map: where board_boot.c finds the slot, the
# info block and the mailbox.
include(${PROJECT_SOURCE_DIR}/src/bootloader/boards/${VMXDECK_BOARD}/flash_map.cmake)
target_compile_definitions(vmxdeck_board
  PRIVATE
    VMXDECK_FLASH_SLOT_ADDRESS=${VMXDECK_FLASH_SLOT_ADDRESS}UL
    VMXDECK_FLASH_RAM_ADDRESS=${VMXDECK_FLASH_RAM_ADDRESS}UL
    VMXDECK_FLASH_RAM_SIZE=${VMXDECK_FLASH_RAM_SIZE}UL
    VMXDECK_FLASH_INFO_BLOCK_ADDRESS=${VMXDECK_FLASH_INFO_BLOCK_ADDRESS}UL
)

# ==== Compile Features & Options ==============================================

target_compile_features(vmxdeck_board PRIVATE c_std_11)
vmxdeck_enable_strict_c_warnings_on_sources(${vmxdeck_board_strict_sources})
