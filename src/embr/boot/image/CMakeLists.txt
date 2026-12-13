# Targets:
# - embr_boot_image (`embr::boot_image`): the firmware image
#   header, the CRC-32 the STM32 CRC unit computes, the body hash and the
#   Ed25519 check. C11, no allocation; host and firmware.

# ==== Sources =================================================================

set(embr_boot_image_sources
  crc32.c
  image_crypto.c
  image_header.c
  include/embr/boot/image/crc32.h
  include/embr/boot/image/image_crypto.h
  include/embr/boot/image/image_header.h
)

# ==== Target Definition =======================================================

add_library(embr_boot_image STATIC ${embr_boot_image_sources})
add_library(embr::boot_image ALIAS embr_boot_image)

# ==== Include Directories =====================================================

target_include_directories(embr_boot_image
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# ==== Link Libraries ==========================================================

target_link_libraries(embr_boot_image
  PRIVATE monocypher_ed25519
)

# ==== Compile Features & Options ==============================================

target_compile_features(embr_boot_image PUBLIC c_std_11)
vmxdeck_enable_strict_c_warnings(embr_boot_image)
