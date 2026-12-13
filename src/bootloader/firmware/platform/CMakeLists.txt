# Targets:
# - vmxdeck_bl_platform (`vmxdeck::bl_platform`): STM32F411 chip, flash and
#   bare-metal USB CDC services for the bootloader and its test apps.

# ==== Sources =================================================================

set(vmxdeck_bl_platform_sources
  bl_chip.c
  bl_display.c
  bl_flash.c
  bl_os.c
  bl_usb.c
  include/vmxdeck/bl_platform/bl_chip.h
  include/vmxdeck/bl_platform/bl_display.h
  include/vmxdeck/bl_platform/bl_flash.h
  include/vmxdeck/bl_platform/bl_os.h
  include/vmxdeck/bl_platform/bl_usb.h
)

# ==== Target Definition =======================================================

add_library(vmxdeck_bl_platform STATIC ${vmxdeck_bl_platform_sources})
add_library(vmxdeck::bl_platform ALIAS vmxdeck_bl_platform)

# The newlib stubs belong in each executable, not the archive (bl_syscalls.c).
target_sources(vmxdeck_bl_platform
  INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/bl_syscalls.c)

# ==== Include Directories =====================================================

target_include_directories(vmxdeck_bl_platform
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# ==== Link Libraries ==========================================================

target_link_libraries(vmxdeck_bl_platform
  PUBLIC
    vmxdeck::bootloader_board
    CMSIS::STM32::F4
    STM32::F411xE
  PRIVATE
    vmxdeck_bl_client_hal
    vmxdeck::client_os_if
    vmxdeck_bl_serial_usb
    vmxdeck_bl_st7789
)

# ==== Compile Features & Options ==============================================

target_compile_features(vmxdeck_bl_platform PUBLIC c_std_11)
target_compile_options(vmxdeck_bl_platform PRIVATE -Os)
vmxdeck_enable_strict_c_warnings(vmxdeck_bl_platform)
