# Targets:
# - vmxdeck_bootloader_protocol (`vmxdeck::bootloader_protocol`): the
#   bootloader protocol v1 (frozen codes and layouts), its framing and the
#   INFO response. C11, no allocation; host and firmware.

# ==== Sources =================================================================

set(vmxdeck_bootloader_protocol_sources
  bl_frame.c
  bl_info.c
  include/vmxdeck/bootloader_protocol/bl_frame.h
  include/vmxdeck/bootloader_protocol/bl_info.h
  include/vmxdeck/bootloader_protocol/bl_protocol.h
  include/vmxdeck/bootloader_protocol/bl_usb_identity.h
)

# ==== Target Definition =======================================================

add_library(vmxdeck_bootloader_protocol STATIC ${vmxdeck_bootloader_protocol_sources})
add_library(vmxdeck::bootloader_protocol ALIAS vmxdeck_bootloader_protocol)

# ==== Include Directories =====================================================

target_include_directories(vmxdeck_bootloader_protocol
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# ==== Link Libraries ==========================================================

# COBS and CRC-16 come from the wire protocol; its headers stay private.
target_link_libraries(vmxdeck_bootloader_protocol
  PRIVATE vmxdeck::wire_protocol
)

# ==== Compile Features & Options ==============================================

target_compile_features(vmxdeck_bootloader_protocol PUBLIC c_std_11)
vmxdeck_enable_strict_c_warnings(vmxdeck_bootloader_protocol)
