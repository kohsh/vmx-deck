# The active board package (`vmxdeck::board`): its family's sources
# (src/client/boards/<VMXDECK_BOARD_PACKAGE>/, VMXDECK_BOARD_SOURCES from its
# family.cmake) built with the board's own values (src/client/boards/
# <VMXDECK_BOARD>/board_params.h, where the family has any).
#
# Built as an OBJECT library so weak Cortex-M interrupt vector overrides
# (`board_irqs.c`) are always linked into `client.elf` (newlib runtime stubs
# live in the board's Embr target, VMXDECK_EMBR_BOARD_TARGET).

# ==== Sources =================================================================

# Project-owned sources built with strict warnings.
list(TRANSFORM VMXDECK_BOARD_SOURCES PREPEND "${VMXDECK_BOARD_PACKAGE_DIR}/"
  OUTPUT_VARIABLE vmxdeck_board_strict_sources)

# ==== Target Definition =======================================================

add_library(vmxdeck_board OBJECT
  ${vmxdeck_board_strict_sources}
)
add_library(vmxdeck::board ALIAS vmxdeck_board)

# ==== Include Directories =====================================================

target_include_directories(vmxdeck_board
  PRIVATE
    ${VMXDECK_BOARD_DIR}
    ${VMXDECK_BOARD_PACKAGE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..
)

# Embr's bare board (its fault hook) by its headers only: the executable links
# its objects, and linking them here too would bring the start-up file twice.
if(VMXDECK_EMBR_BOARD_TARGET)
  target_include_directories(vmxdeck_board
    PRIVATE
      $<TARGET_PROPERTY:${VMXDECK_EMBR_BOARD_TARGET},INTERFACE_INCLUDE_DIRECTORIES>
  )
endif()

# ==== Link Libraries ==========================================================

target_link_libraries(vmxdeck_board
  PRIVATE
    embr::hal_backend
    embr::drv
    ${VMXDECK_BOOT_APP_PORT_TARGET}
)

# ==== Compile Features & Options ==============================================

# The bootloader board's flash map: where board_boot.c finds the slot, the
# info block and the mailbox or state sector.
vmxdeck_target_flash_map(vmxdeck_board)

# The deck's FreeRTOS stacks (system_context.h), scaled where the board's
# drivers need more (board.cmake).
if(VMXDECK_BOARD_TASK_STACK_SCALE)
  target_compile_definitions(vmxdeck_board
    INTERFACE
      VMXDECK_BOARD_TASK_STACK_SCALE=${VMXDECK_BOARD_TASK_STACK_SCALE}U
  )
endif()

if(VMXDECK_BOARD_CORES)
  target_compile_definitions(vmxdeck_board INTERFACE VMXDECK_BOARD_CORES=${VMXDECK_BOARD_CORES}U)
endif()

target_compile_features(vmxdeck_board PRIVATE c_std_11)
vmxdeck_enable_strict_c_warnings_on_sources(${vmxdeck_board_strict_sources})
