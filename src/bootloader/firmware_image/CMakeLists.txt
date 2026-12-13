# Targets:
# - vmxdeck_firmware_image (`vmxdeck::firmware_image`): the firmware image
#   header, the CRC-32 the STM32 CRC unit computes, the body hash and the
#   Ed25519 check. C11, no allocation; host and firmware.

# ==== Sources =================================================================

set(vmxdeck_firmware_image_sources
  crc32.c
  image_crypto.c
  image_header.c
  include/vmxdeck/firmware_image/crc32.h
  include/vmxdeck/firmware_image/image_crypto.h
  include/vmxdeck/firmware_image/image_header.h
)

# ==== Target Definition =======================================================

add_library(vmxdeck_firmware_image STATIC ${vmxdeck_firmware_image_sources})
add_library(vmxdeck::firmware_image ALIAS vmxdeck_firmware_image)

# ==== Include Directories =====================================================

target_include_directories(vmxdeck_firmware_image
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# ==== Link Libraries ==========================================================

target_link_libraries(vmxdeck_firmware_image
  PRIVATE monocypher_ed25519
)

# ==== Compile Features & Options ==============================================

target_compile_features(vmxdeck_firmware_image PUBLIC c_std_11)
vmxdeck_enable_strict_c_warnings(vmxdeck_firmware_image)
