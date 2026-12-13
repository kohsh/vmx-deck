# Targets:
# - embr_boot_protocol (`embr::boot_protocol`): the
#   bootloader protocol v1 (frozen codes and layouts), its framing and the
#   INFO response. C11, no allocation; host and firmware.

# ==== Sources =================================================================

set(embr_boot_protocol_sources
  bl_frame.c
  bl_info.c
  include/embr/boot/protocol/bl_frame.h
  include/embr/boot/protocol/bl_info.h
  include/embr/boot/protocol/bl_protocol.h
  include/embr/boot/protocol/bl_usb_identity.h
)

# ==== Target Definition =======================================================

add_library(embr_boot_protocol STATIC ${embr_boot_protocol_sources})
add_library(embr::boot_protocol ALIAS embr_boot_protocol)

# ==== Include Directories =====================================================

target_include_directories(embr_boot_protocol
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# ==== Link Libraries ==========================================================

# COBS and CRC-16 come from the wire protocol; its headers stay private.
target_link_libraries(embr_boot_protocol
  PRIVATE vmxdeck::wire_protocol
)

# ==== Compile Features & Options ==============================================

target_compile_features(embr_boot_protocol PUBLIC c_std_11)
vmxdeck_enable_strict_c_warnings(embr_boot_protocol)
