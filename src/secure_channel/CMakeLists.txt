# Targets:
# - vmxdeck_secure_channel (`vmxdeck::secure_channel`): the encrypted channel
#   network clients and the host speak (X25519 key agreement, XChaCha20-
#   Poly1305 records), on Monocypher. C11, no allocation; built for the host
#   and the web client.

# ==== Dependencies (FetchContent / find_package) ==============================

# Monocypher (BSD-2-Clause or CC0): X25519, XChaCha20-Poly1305 and BLAKE2b in
# one C file (cmake/VmxDeckMonocypher.cmake).
include("${PROJECT_SOURCE_DIR}/cmake/VmxDeckMonocypher.cmake")
vmxdeck_fetch_monocypher()

# ==== Sources =================================================================

set(vmxdeck_secure_channel_sources
  secure_channel.c
  include/vmxdeck/secure_channel/secure_channel.h
)

# ==== Target Definition =======================================================

add_library(vmxdeck_secure_channel STATIC ${vmxdeck_secure_channel_sources})
add_library(vmxdeck::secure_channel ALIAS vmxdeck_secure_channel)

# ==== Include Directories =====================================================

target_include_directories(vmxdeck_secure_channel
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# ==== Link Libraries ==========================================================

target_link_libraries(vmxdeck_secure_channel
  PRIVATE monocypher
)

# ==== Compile Features & Options ==============================================

target_compile_features(vmxdeck_secure_channel PUBLIC c_std_11)
vmxdeck_enable_strict_c_warnings(vmxdeck_secure_channel)
