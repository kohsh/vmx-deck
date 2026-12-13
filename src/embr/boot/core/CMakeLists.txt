# Targets:
# - embr_boot_core (`embr::boot_core`): the platform-free
#   bootloader: the boot decision and update mode behind a small HAL
#   (bl_hal.h), so the same code runs on the STM32F4 and in the host
#   simulator. C11, no allocation.

# ==== Sources =================================================================

set(embr_boot_core_sources
  bl_boot.c
  bl_session.c
  bl_slot.c
  include/embr/boot/core/bl_boot.h
  include/embr/boot/core/bl_hal.h
  include/embr/boot/core/bl_layout.h
  include/embr/boot/core/bl_session.h
  include/embr/boot/core/bl_slot.h
)

# ==== Target Definition =======================================================

add_library(embr_boot_core STATIC ${embr_boot_core_sources})
add_library(embr::boot_core ALIAS embr_boot_core)

# ==== Include Directories =====================================================

target_include_directories(embr_boot_core
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# ==== Link Libraries ==========================================================

target_link_libraries(embr_boot_core
  PUBLIC
    embr::boot_contract
    embr::boot_protocol
    embr::boot_image
)

# ==== Compile Features & Options ==============================================

target_compile_features(embr_boot_core PUBLIC c_std_11)
vmxdeck_enable_strict_c_warnings(embr_boot_core)
