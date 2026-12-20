# Targets:
# - vmxdeck_bootloader: the bootloader image for flash sectors 0-2, with
#   vmxdeck_bootloader.bin and .hex beside the ELF. Everything but the reset
#   handler runs from RAM (bootloader.ld). VMXDECK_BL_DISPLAY (ON for the
#   Black Pill) chooses whether it drives the deck's LCD. On ESP-IDF it is
#   update mode, the `factory` app (main_espidf.c), with
#   vmxdeck_bootloader-full.bin: a fresh board's whole flash.

# ==== Info Block CRC ==========================================================

# CRC-32/MPEG-2 over 32-bit words, as embrBootImageCrc32Word() computes it.
function(_vmxdeck_crc32_mpeg2_words out_var)
  set(crc 4294967295)
  foreach(word IN LISTS ARGN)
    math(EXPR crc "${crc} ^ ${word}")
    foreach(bit RANGE 31)
      math(EXPR top "${crc} & 2147483648")
      math(EXPR crc "(${crc} << 1) & 4294967295")
      if(top)
        math(EXPR crc "${crc} ^ 79764919")
      endif()
    endforeach()
  endforeach()
  math(EXPR crc "${crc}" OUTPUT_FORMAT HEXADECIMAL)
  set(${out_var} "${crc}" PARENT_SCOPE)
endfunction()

include("${PROJECT_SOURCE_DIR}/src/bootloader/boards/${VMXDECK_BOARD}/flash_map.cmake")

math(EXPR _vmxdeck_bl_version
  "(${VMXDECK_BL_VERSION_MAJOR} << 24) | (${VMXDECK_BL_VERSION_MINOR} << 16) | ${VMXDECK_BL_VERSION_PATCH}"
  OUTPUT_FORMAT HEXADECIMAL)
# The info block's words before its CRC (boot_contract/info_block.h): magic,
# version, protocol 1.0, capabilities (ED25519 | RESUME | CONSENT |
# CRASH_REPORT), board ID, two reserved words. main.c's initialiser must match.
_vmxdeck_crc32_mpeg2_words(_vmxdeck_bl_info_crc
  0x4C424D45 ${_vmxdeck_bl_version} 0x00010000 0x2B ${VMXDECK_FLASH_BOARD_ID} 0 0)

# ==== ESP-IDF (update mode as the factory app) ================================

if(EMBR_HAL_BACKEND STREQUAL "espidf")
  # The boot decision runs in ESP-IDF's 2nd-stage bootloader (Embr's
  # src/boot/port/espidf/idf, with the board's embrBootEspidfConfigure()).
  # Update mode is the `factory` app: vmxdeck_bootloader.
  add_executable(vmxdeck_bootloader main_espidf.c bl_screen.h bl_screen_none.c)
  target_link_libraries(vmxdeck_bootloader PRIVATE vmxdeck::bootloader_bsp)
  embr_espidf_add_app(vmxdeck_bootloader)
  target_compile_definitions(vmxdeck_bootloader
    PRIVATE
      VMXDECK_BL_VERSION=${_vmxdeck_bl_version}U
  )
  target_compile_options(vmxdeck_bootloader PRIVATE -Os)
  target_compile_features(vmxdeck_bootloader PRIVATE c_std_11)
  vmxdeck_enable_strict_c_warnings_on_sources(main_espidf.c bl_screen_none.c)

  # The info block, for the bl_info partition (bl_board.h).
  set(_vmxdeck_bl_info "${CMAKE_CURRENT_BINARY_DIR}/vmxdeck_bl_info.bin")
  idf_build_get_property(_vmxdeck_python PYTHON)
  add_custom_command(
    OUTPUT "${_vmxdeck_bl_info}"
    COMMAND ${_vmxdeck_python} -c
            "import struct,sys; open(sys.argv[1],'wb').write(struct.pack('<8I',0x4C424D45,${_vmxdeck_bl_version},0x00010000,0x2B,${VMXDECK_FLASH_BOARD_ID},0,0,${_vmxdeck_bl_info_crc}))"
            "${_vmxdeck_bl_info}"
    COMMENT "Generating vmxdeck_bl_info.bin"
    VERBATIM
  )
  add_custom_target(vmxdeck_bl_info ALL DEPENDS "${_vmxdeck_bl_info}")

  # A fresh board's whole flash (16 MB on the ESP32-P4, 4 MB on the ESP32-S3): ESP-IDF's bootloader, the partition
  # table, the info block and update mode (no app). tools/firmware/
  # full_image.py installs a package in its slot.
  set(_vmxdeck_full "${CMAKE_CURRENT_BINARY_DIR}/vmxdeck_bootloader-full.bin")
  add_custom_command(
    OUTPUT "${_vmxdeck_full}"
    COMMAND ${_vmxdeck_python} "${IDF_PATH}/components/esptool_py/esptool/esptool.py"
            --chip ${IDF_TARGET} merge_bin --fill-flash-size ${VMXDECK_ESP_FLASH_SIZE} -o "${_vmxdeck_full}"
            ${VMXDECK_FLASH_ESP_BOOTLOADER_OFFSET} "${CMAKE_BINARY_DIR}/bootloader/bootloader.bin"
            0x10000 "${CMAKE_BINARY_DIR}/partition_table/partition-table.bin"
            0x17000 "${_vmxdeck_bl_info}"
            0x20000 "$<TARGET_FILE_DIR:vmxdeck_bootloader>/vmxdeck_bootloader.bin"
    # bootloader and partition_table_bin are custom targets, which order the
    # build but add no file dependency: name their outputs too, so a rebuilt
    # bootloader regenerates the merged image.
    DEPENDS vmxdeck_bootloader vmxdeck_bl_info "${_vmxdeck_bl_info}"
            bootloader "${CMAKE_BINARY_DIR}/bootloader/bootloader.bin"
            partition_table_bin "${CMAKE_BINARY_DIR}/partition_table/partition-table.bin"
    COMMENT "Generating vmxdeck_bootloader-full.bin"
    VERBATIM
  )
  add_custom_target(vmxdeck_bootloader_full ALL DEPENDS "${_vmxdeck_full}")
  return()
endif()

# ==== Target Definition =======================================================

add_executable(vmxdeck_bootloader main.c bl_screen.h)

# The screen, if this build has one (VMXDECK_BL_DISPLAY): the display port
# and its text, or the same calls doing nothing, with no display code linked.
set(_vmxdeck_bl_strict_sources main.c)
if(VMXDECK_BL_DISPLAY AND VMXDECK_BOOT_PORT_DISPLAY_TARGET)
  list(APPEND _vmxdeck_bl_strict_sources bl_screen.c)
  target_sources(vmxdeck_bootloader PRIVATE bl_screen.c)
  target_link_libraries(vmxdeck_bootloader
    PRIVATE ${VMXDECK_BOOT_PORT_DISPLAY_TARGET})
else()
  list(APPEND _vmxdeck_bl_strict_sources bl_screen_none.c)
  target_sources(vmxdeck_bootloader PRIVATE bl_screen_none.c)
endif()

# ==== Link Libraries ==========================================================

target_link_libraries(vmxdeck_bootloader
  PRIVATE
    vmxdeck::bootloader_bsp
    ${VMXDECK_MCU_LINK_TARGETS}
)
if(VMXDECK_BOOTLOADER_LINKER_SCRIPT)
  if(COMMAND pico_set_linker_script)
    pico_set_linker_script(
      vmxdeck_bootloader "${VMXDECK_BOOTLOADER_LINKER_SCRIPT}")
  else()
    target_link_options(vmxdeck_bootloader PRIVATE
      -T "${VMXDECK_BOOTLOADER_LINKER_SCRIPT}")
    set_property(TARGET vmxdeck_bootloader APPEND PROPERTY
      LINK_DEPENDS "${VMXDECK_BOOTLOADER_LINKER_SCRIPT}")
  endif()
  set_target_properties(vmxdeck_bootloader PROPERTIES
    EMBR_OWN_LINKER_SCRIPT ON)
endif()

# ==== Compile Features & Options ==============================================

target_compile_definitions(vmxdeck_bootloader
  PRIVATE
    VMXDECK_BL_VERSION=${_vmxdeck_bl_version}U
    VMXDECK_BL_INFO_CRC=${_vmxdeck_bl_info_crc}U
    VMXDECK_BL_REQUIRE_BOR=$<BOOL:${VMXDECK_BL_REQUIRE_BOR}>
)
target_compile_options(vmxdeck_bootloader PRIVATE -Os)
target_compile_features(vmxdeck_bootloader PRIVATE c_std_11)
vmxdeck_enable_strict_c_warnings_on_sources(${_vmxdeck_bl_strict_sources})
vmxdeck_enable_fatal_link_warnings(vmxdeck_bootloader)
if(COMMAND pico_enable_stdio_uart)
  pico_enable_stdio_uart(vmxdeck_bootloader 0)
  pico_enable_stdio_usb(vmxdeck_bootloader 0)
  pico_set_printf_implementation(vmxdeck_bootloader none)
endif()
# Code runs from RAM by design, so its load segment is writable and executable.
target_link_options(vmxdeck_bootloader PRIVATE -Wl,--no-warn-rwx-segments)

# ==== Tests / Install / Custom Commands =======================================

vmxdeck_print_size_of_target(vmxdeck_bootloader)
vmxdeck_generate_binary_file(vmxdeck_bootloader)
vmxdeck_generate_hex_file(vmxdeck_bootloader)
if(COMMAND pico_add_extra_outputs)
  pico_add_extra_outputs(vmxdeck_bootloader)
endif()
