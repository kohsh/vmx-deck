# Targets:
# - vmxdeck_bootloader: the bootloader image for flash sectors 0-2, with
#   vmxdeck_bootloader.bin and .hex beside the ELF. Everything but the reset
#   handler runs from RAM (bootloader.ld). VMXDECK_BL_DISPLAY (ON for the
#   Black Pill) chooses whether it drives the deck's LCD.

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

math(EXPR _vmxdeck_bl_version
  "(${VMXDECK_BL_VERSION_MAJOR} << 24) | (${VMXDECK_BL_VERSION_MINOR} << 16) | ${VMXDECK_BL_VERSION_PATCH}"
  OUTPUT_FORMAT HEXADECIMAL)
# The info block's words before its CRC (boot_contract/info_block.h): magic,
# version, protocol 1.0, capabilities (ED25519 | RESUME | CONSENT |
# CRASH_REPORT), board ID, two reserved words. main.c's initialiser must match.
_vmxdeck_crc32_mpeg2_words(_vmxdeck_bl_info_crc
  0x4C424D45 ${_vmxdeck_bl_version} 0x00010000 0x2B 0x0F411B01 0 0)

# ==== Target Definition =======================================================

add_executable(vmxdeck_bootloader main.c bl_screen.h)

# The screen, if this build has one (VMXDECK_BL_DISPLAY): the display port
# and its text, or the same calls doing nothing, with no display code linked.
if(VMXDECK_BL_DISPLAY)
  target_sources(vmxdeck_bootloader PRIVATE bl_screen.c)
  target_link_libraries(vmxdeck_bootloader
    PRIVATE embr::boot_port_stm32f4_display)
else()
  target_sources(vmxdeck_bootloader PRIVATE bl_screen_none.c)
endif()

# ==== Link Libraries ==========================================================

target_link_libraries(vmxdeck_bootloader
  PRIVATE
    vmxdeck::bootloader_bsp
    CMSIS::STM32::F411xE
    STM32::NoSys
)
stm32_add_linker_script(vmxdeck_bootloader PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/bootloader.ld)

# ==== Compile Features & Options ==============================================

target_compile_definitions(vmxdeck_bootloader
  PRIVATE
    VMXDECK_BL_VERSION=${_vmxdeck_bl_version}U
    VMXDECK_BL_INFO_CRC=${_vmxdeck_bl_info_crc}U
    VMXDECK_BL_REQUIRE_BOR=$<BOOL:${VMXDECK_BL_REQUIRE_BOR}>
)
target_compile_options(vmxdeck_bootloader PRIVATE -Os)
target_compile_features(vmxdeck_bootloader PRIVATE c_std_11)
vmxdeck_enable_strict_c_warnings(vmxdeck_bootloader)
vmxdeck_enable_fatal_link_warnings(vmxdeck_bootloader)
# Code runs from RAM by design, so its load segment is writable and executable.
target_link_options(vmxdeck_bootloader PRIVATE -Wl,--no-warn-rwx-segments)

# ==== Tests / Install / Custom Commands =======================================

stm32_print_size_of_target(vmxdeck_bootloader)
stm32_generate_binary_file(vmxdeck_bootloader)
stm32_generate_hex_file(vmxdeck_bootloader)
