# The bootloader firmware and its test apps (firmware builds only).
#
# - platform (`vmxdeck::bl_platform`): chip, flash and bare-metal USB services
# - bootloader (`vmxdeck_bootloader`): the bootloader image, sectors 0-2
# - test_app (`vmxdeck_test_app_<kind>`): five test apps at 0x08010200

# The bootloader's version, as major << 24 | minor << 16 | patch.
set(VMXDECK_BL_VERSION_MAJOR 0)
set(VMXDECK_BL_VERSION_MINOR 1)
set(VMXDECK_BL_VERSION_PATCH 0)

option(VMXDECK_BL_REQUIRE_BOR
  "The bootloader refuses writes unless BOR is at level 3 (plan D11)" ON)

# ==== Size Optimisation =======================================================

# The bootloader must fit its 44 KB gate in every build type (plan §5.1), so
# everything it links is compiled with -Os (debug info kept). In firmware
# builds these libraries serve only the bootloader and its test apps:
foreach(_target
    monocypher monocypher_ed25519 vmxdeck_firmware_image
    vmxdeck_bootloader_protocol vmxdeck_boot_contract vmxdeck_bootloader_core
    vmxdeck_bootloader_board)
  target_compile_options(${_target} PRIVATE -Os)
endforeach()

# The HAL and the USB driver are shared with the deck's own firmware, whose
# flags stay as they are: the bootloader links -Os copies of them instead.
#
# _vmxdeck_bl_size_copy(<source> <copy> [<from> <to>]...): a static library
# with <source>'s sources, includes, definitions, options and links, compiled
# with -Os, its links to each <from> replaced by <to>.
function(_vmxdeck_bl_size_copy source copy)
  get_target_property(dir ${source} SOURCE_DIR)
  get_target_property(sources ${source} SOURCES)
  set(absolute "")
  foreach(file IN LISTS sources)
    cmake_path(ABSOLUTE_PATH file BASE_DIRECTORY "${dir}")
    list(APPEND absolute "${file}")
  endforeach()
  add_library(${copy} STATIC ${absolute})
  foreach(property
      INCLUDE_DIRECTORIES COMPILE_DEFINITIONS COMPILE_OPTIONS COMPILE_FEATURES
      LINK_LIBRARIES INTERFACE_INCLUDE_DIRECTORIES
      INTERFACE_COMPILE_DEFINITIONS INTERFACE_COMPILE_FEATURES
      INTERFACE_LINK_LIBRARIES)
    get_target_property(value ${source} ${property})
    if(NOT value)
      continue()
    endif()
    set(swaps ${ARGN})
    while(swaps)
      list(POP_FRONT swaps from to)
      list(TRANSFORM value REPLACE "^${from}$" "${to}")
      list(TRANSFORM value REPLACE "^\\$<LINK_ONLY:${from}>$" "$<LINK_ONLY:${to}>")
    endwhile()
    set_property(TARGET ${copy} PROPERTY ${property} "${value}")
  endforeach()
  target_compile_options(${copy} PRIVATE -Os)
endfunction()

_vmxdeck_bl_size_copy(vmxdeck_client_hal vmxdeck_bl_client_hal)
_vmxdeck_bl_size_copy(vmxdeck_driver_serial_usb vmxdeck_bl_serial_usb
  vmxdeck::client_hal vmxdeck_bl_client_hal)
_vmxdeck_bl_size_copy(vmxdeck_driver_st7789 vmxdeck_bl_st7789
  vmxdeck::client_hal vmxdeck_bl_client_hal)

add_subdirectory(platform)
add_subdirectory(bootloader)
add_subdirectory(test_app)
