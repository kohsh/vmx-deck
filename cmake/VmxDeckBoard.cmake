# The deck's board packages: loading the selected board before project(), and
# the flash map's compile definitions the board packages share.
#
# A board is two directories, each holding only what is the board's own:
# - src/client/boards/<board>/: board.cmake (backends, Embr targets, chip) and
#   board_params.h (pins, clocks, IDs) where the family's sources need them;
# - src/bootloader/boards/<board>/: flash_map.cmake, the bootloader's
#   per-board headers (include/), and the board's linker script, partition
#   table or sdkconfig where it has one.
# Its family's package (VMXDECK_BOARD_PACKAGE, e.g. stm32_common) holds the
# sources: src/client/boards/<package>/ (family.cmake, the board library's
# sources) and src/bootloader/boards/<package>/. src/client/boards/ and
# src/bootloader/boards/ build them into vmxdeck::board and
# vmxdeck::bootloader_board.

include_guard(GLOBAL)

# Loads VMXDECK_BOARD from the root CMakeLists.txt, before Embr's toolchain
# recipes: its board.cmake (which includes its family.cmake) and its
# flash_map.cmake, in the caller's scope. Sets VMXDECK_BOARD_DIR,
# VMXDECK_BOOTLOADER_BOARD_DIR, VMXDECK_BOARD_PACKAGE_DIR and
# VMXDECK_BOOTLOADER_BOARD_PACKAGE_DIR.
macro(vmxdeck_load_board)
  set(VMXDECK_BOARD_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/client/boards/${VMXDECK_BOARD}")
  set(VMXDECK_BOOTLOADER_BOARD_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/bootloader/boards/${VMXDECK_BOARD}")
  if(NOT EXISTS "${VMXDECK_BOARD_DIR}/board.cmake")
    message(FATAL_ERROR
      "Unsupported VMXDECK_BOARD '${VMXDECK_BOARD}' "
      "(missing src/client/boards/${VMXDECK_BOARD}/board.cmake)")
  endif()
  include("${VMXDECK_BOARD_DIR}/board.cmake")
  include("${VMXDECK_BOOTLOADER_BOARD_DIR}/flash_map.cmake")
  if(NOT VMXDECK_BOARD_PACKAGE)
    message(FATAL_ERROR "src/client/boards/${VMXDECK_BOARD}/board.cmake sets no VMXDECK_BOARD_PACKAGE")
  endif()
  set(VMXDECK_BOARD_PACKAGE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/client/boards/${VMXDECK_BOARD_PACKAGE}")
  set(VMXDECK_BOOTLOADER_BOARD_PACKAGE_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/src/bootloader/boards/${VMXDECK_BOARD_PACKAGE}")
endmacro()

# Sets <var> to the board's flash map (flash_map.cmake) as
# `VMXDECK_FLASH_<NAME>=<value>UL` definitions, each the map sets.
function(vmxdeck_flash_map_definitions var)
  set(definitions "")
  foreach(name SLOT_ADDRESS SLOT_SIZE RAM_ADDRESS RAM_SIZE INFO_BLOCK_ADDRESS STATE_ADDRESS BOARD_ID)
    if(DEFINED VMXDECK_FLASH_${name})
      list(APPEND definitions VMXDECK_FLASH_${name}=${VMXDECK_FLASH_${name}}UL)
    endif()
  endforeach()
  set(${var} "${definitions}" PARENT_SCOPE)
endfunction()

# Gives <target> the board's flash map as PRIVATE definitions
# (vmxdeck_flash_map_definitions()).
function(vmxdeck_target_flash_map target)
  vmxdeck_flash_map_definitions(definitions)
  if(definitions)
    target_compile_definitions(${target} PRIVATE ${definitions})
  endif()
endfunction()
