# Targets:
# - vmxdeck_firmware_update (`vmxdeck::firmware_update`): the host side of
#   firmware updates: Package / PackageBuilder (.vxfw files, Ed25519
#   signing), BootloaderClient (typed protocol v1 requests over a
#   ByteTransport), StreamTransport (a serial port or TCP socket) and Updater
#   (the whole update procedure). Host only.

# ==== Sources =================================================================

set(vmxdeck_firmware_update_sources
  BootloaderClient.cpp
  Package.cpp
  PackageBuilder.cpp
  StreamTransport.cpp
  Updater.cpp
  include/vmxdeck/firmware_update/BootloaderClient.h
  include/vmxdeck/firmware_update/ByteTransport.h
  include/vmxdeck/firmware_update/Package.h
  include/vmxdeck/firmware_update/PackageBuilder.h
  include/vmxdeck/firmware_update/StreamTransport.h
  include/vmxdeck/firmware_update/Updater.h
)

# ==== Target Definition =======================================================

add_library(vmxdeck_firmware_update STATIC ${vmxdeck_firmware_update_sources})
add_library(vmxdeck::firmware_update ALIAS vmxdeck_firmware_update)

# ==== Include Directories =====================================================

target_include_directories(vmxdeck_firmware_update
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# ==== Link Libraries ==========================================================

target_link_libraries(vmxdeck_firmware_update
  PUBLIC vmxdeck::bootloader_protocol vmxdeck::firmware_image monocypher_ed25519
  PRIVATE asio_standalone
)

# ==== Compile Features & Options ==============================================

target_compile_features(vmxdeck_firmware_update PUBLIC cxx_std_20)
vmxdeck_enable_strict_cxx_warnings(vmxdeck_firmware_update)
