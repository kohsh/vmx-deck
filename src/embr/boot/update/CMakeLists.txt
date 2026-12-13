# Targets:
# - embr_boot_update (`embr::boot_update`): the host side of
#   firmware updates: Package / PackageBuilder (.embr files, Ed25519
#   signing), BootloaderClient (typed protocol v1 requests over a
#   ByteTransport), StreamTransport (a serial port or TCP socket) and Updater
#   (the whole update procedure). Host only.

# ==== Sources =================================================================

set(embr_boot_update_sources
  BootloaderClient.cpp
  Package.cpp
  PackageBuilder.cpp
  StreamTransport.cpp
  Updater.cpp
  include/embr/boot/update/BootloaderClient.h
  include/embr/boot/update/ByteTransport.h
  include/embr/boot/update/Package.h
  include/embr/boot/update/PackageBuilder.h
  include/embr/boot/update/StreamTransport.h
  include/embr/boot/update/Updater.h
)

# ==== Target Definition =======================================================

add_library(embr_boot_update STATIC ${embr_boot_update_sources})
add_library(embr::boot_update ALIAS embr_boot_update)

# ==== Include Directories =====================================================

target_include_directories(embr_boot_update
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# ==== Link Libraries ==========================================================

target_link_libraries(embr_boot_update
  PUBLIC embr::boot_protocol embr::boot_image monocypher_ed25519
  PRIVATE asio_standalone
)

# ==== Compile Features & Options ==============================================

target_compile_features(embr_boot_update PUBLIC cxx_std_20)
vmxdeck_enable_strict_cxx_warnings(embr_boot_update)
