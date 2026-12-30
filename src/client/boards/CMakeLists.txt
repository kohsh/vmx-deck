# The active board package (`vmxdeck::board`): its family's sources
# (src/client/boards/<VMXDECK_BOARD_PACKAGE>/, VMXDECK_BOARD_SOURCES from its
# family.cmake) built with the board's own values (src/client/boards/
# <VMXDECK_BOARD>/board_params.h, where the family has any).
#
# An interface library: each client image compiles the sources as its own
# objects, so the weak Cortex-M interrupt vector overrides (`board_irqs.c`) are
# always in `client.elf` (newlib runtime stubs live in the board's Embr target,
# VMXDECK_EMBR_BOARD_TARGET). Not an OBJECT library: CMake's generators put
# another target's objects at different places on the link line (Ninja first,
# Makefiles last), which changed the Pico 2 Arm images between the two.
#
# The sources' own include folders, definitions and strict warnings are
# properties of the source files, in the folder where the client images are
# made (src/client): they reach those files and not the images' own.

# ==== Sources =================================================================

list(TRANSFORM VMXDECK_BOARD_SOURCES PREPEND "${VMXDECK_BOARD_PACKAGE_DIR}/"
  OUTPUT_VARIABLE vmxdeck_board_strict_sources)
set(vmxdeck_board_image_dir "${CMAKE_CURRENT_SOURCE_DIR}/..")

# ==== Target Definition =======================================================

add_library(vmxdeck_board INTERFACE)
add_library(vmxdeck::board ALIAS vmxdeck_board)
target_sources(vmxdeck_board
  INTERFACE
    "$<$<STREQUAL:$<TARGET_PROPERTY:TYPE>,EXECUTABLE>:${vmxdeck_board_strict_sources}>"
)

# ==== The Sources' Include Folders and Definitions ============================

# Embr's bare board (its fault hook) by its headers only: the image links the
# board itself.
set(vmxdeck_board_includes
  ${VMXDECK_BOARD_DIR}
  ${VMXDECK_BOARD_PACKAGE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}/..
)
if(VMXDECK_EMBR_BOARD_TARGET)
  list(APPEND vmxdeck_board_includes
    $<TARGET_PROPERTY:${VMXDECK_EMBR_BOARD_TARGET},INTERFACE_INCLUDE_DIRECTORIES>
  )
endif()

# The bootloader board's flash map: where board_boot.c finds the slot, the
# info block and the mailbox or state sector.
vmxdeck_flash_map_definitions(vmxdeck_board_definitions)

# Embr Boot's app port, for these files alone: the image links it, but its own
# files don't see it.
if(VMXDECK_BOOT_APP_PORT_TARGET)
  list(APPEND vmxdeck_board_includes
    $<TARGET_PROPERTY:${VMXDECK_BOOT_APP_PORT_TARGET},INTERFACE_INCLUDE_DIRECTORIES>
  )
  list(APPEND vmxdeck_board_definitions
    $<TARGET_PROPERTY:${VMXDECK_BOOT_APP_PORT_TARGET},INTERFACE_COMPILE_DEFINITIONS>
  )
endif()

set_source_files_properties(${vmxdeck_board_strict_sources}
  DIRECTORY "${vmxdeck_board_image_dir}"
  PROPERTIES
    INCLUDE_DIRECTORIES "${vmxdeck_board_includes}"
    COMPILE_DEFINITIONS "${vmxdeck_board_definitions}"
)
vmxdeck_enable_strict_c_warnings_on_sources(${vmxdeck_board_strict_sources}
  DIRECTORY "${vmxdeck_board_image_dir}")

# ==== Link Libraries ==========================================================

target_link_libraries(vmxdeck_board
  INTERFACE
    embr::hal_backend
    embr::drv
    $<$<BOOL:${VMXDECK_BOOT_APP_PORT_TARGET}>:$<LINK_ONLY:${VMXDECK_BOOT_APP_PORT_TARGET}>>
)

# ==== Compile Features & Options ==============================================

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

target_compile_features(vmxdeck_board INTERFACE c_std_11)
