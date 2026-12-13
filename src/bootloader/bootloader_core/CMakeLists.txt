# Targets:
# - vmxdeck_bootloader_core (`vmxdeck::bootloader_core`): the platform-free
#   bootloader: the boot decision and update mode behind a small HAL
#   (bl_hal.h), so the same code runs on the STM32F4 and in the host
#   simulator. C11, no allocation.

# ==== Sources =================================================================

set(vmxdeck_bootloader_core_sources
  bl_boot.c
  bl_session.c
  bl_slot.c
  include/vmxdeck/bootloader_core/bl_boot.h
  include/vmxdeck/bootloader_core/bl_hal.h
  include/vmxdeck/bootloader_core/bl_layout.h
  include/vmxdeck/bootloader_core/bl_session.h
  include/vmxdeck/bootloader_core/bl_slot.h
)

# ==== Target Definition =======================================================

add_library(vmxdeck_bootloader_core STATIC ${vmxdeck_bootloader_core_sources})
add_library(vmxdeck::bootloader_core ALIAS vmxdeck_bootloader_core)

# ==== Include Directories =====================================================

target_include_directories(vmxdeck_bootloader_core
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# ==== Link Libraries ==========================================================

target_link_libraries(vmxdeck_bootloader_core
  PUBLIC
    vmxdeck::boot_contract
    vmxdeck::bootloader_protocol
    vmxdeck::firmware_image
)

# ==== Compile Features & Options ==============================================

target_compile_features(vmxdeck_bootloader_core PUBLIC c_std_11)
vmxdeck_enable_strict_c_warnings(vmxdeck_bootloader_core)
