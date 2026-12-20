# Adafruit ESP32-S3 Feather (ESP32-S3, ESP-IDF) Board Support Package (BSP).

# ==== Sources =================================================================

set(vmxdeck_board_strict_sources
  ${CMAKE_CURRENT_SOURCE_DIR}/app_main.c
  ${CMAKE_CURRENT_SOURCE_DIR}/board_boot.c
  ${CMAKE_CURRENT_SOURCE_DIR}/board_config.c
  ${CMAKE_CURRENT_SOURCE_DIR}/board_irqs.c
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
    ${CMAKE_CURRENT_SOURCE_DIR}/../..
)

# ==== Link Libraries ==========================================================

target_link_libraries(vmxdeck_board
  PRIVATE
    embr::hal_backend
    embr::drv
    ${VMXDECK_BOOT_APP_PORT_TARGET}
)

# The bootloader board's flash map: where board_boot.c finds the slot, the
# info block and the state sector.
include(${PROJECT_SOURCE_DIR}/src/bootloader/boards/${VMXDECK_BOARD}/flash_map.cmake)
target_compile_definitions(vmxdeck_board
  PRIVATE
    VMXDECK_FLASH_SLOT_ADDRESS=${VMXDECK_FLASH_SLOT_ADDRESS}UL
    VMXDECK_FLASH_INFO_BLOCK_ADDRESS=${VMXDECK_FLASH_INFO_BLOCK_ADDRESS}UL
    VMXDECK_FLASH_STATE_ADDRESS=${VMXDECK_FLASH_STATE_ADDRESS}UL
)

# ESP-IDF's drivers, logging and interrupt entry run on the calling task's
# stack, and the Xtensa windowed ABI spills register windows onto it: six
# times the deck's FreeRTOS stacks (system_context.h; four overflowed the
# health task's flash reads).
target_compile_definitions(vmxdeck_board
  INTERFACE
    VMXDECK_BOARD_TASK_STACK_SCALE=6U
)

# ==== Compile Features & Options ==============================================

target_compile_features(vmxdeck_board PRIVATE c_std_11)
vmxdeck_enable_strict_c_warnings_on_sources(${vmxdeck_board_strict_sources})
