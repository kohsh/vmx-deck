# Targets:
# - vmxdeck_client_auth (`vmxdeck::client_auth`): PairingStore, the host's
#   pairing codes and paired clients (tokens kept as SHA-256 hashes), with
#   the SHA-256 and OS random generator it needs; HostKey, the host's
#   long-term secure-channel key, kept in a file.

# ==== Sources =================================================================

set(vmxdeck_client_auth_sources
  Hex.cpp
  HostKey.cpp
  PairingStore.cpp
  PairingTypes.cpp
  Sha256.cpp
  include/vmxdeck/client_auth/Hex.h
  include/vmxdeck/client_auth/HostKey.h
  include/vmxdeck/client_auth/PairingStore.h
  include/vmxdeck/client_auth/PairingTypes.h
  include/vmxdeck/client_auth/SecureRandom.h
  include/vmxdeck/client_auth/Sha256.h
)

# The OS random generator: one source per platform.
if (WIN32)
  list(APPEND vmxdeck_client_auth_sources SecureRandom_windows.cpp)
  set(vmxdeck_client_auth_platform_libs bcrypt)
else()
  list(APPEND vmxdeck_client_auth_sources SecureRandom_posix.cpp)
  set(vmxdeck_client_auth_platform_libs "")
endif()

# ==== Target Definition =======================================================

add_library(vmxdeck_client_auth STATIC ${vmxdeck_client_auth_sources})
add_library(vmxdeck::client_auth ALIAS vmxdeck_client_auth)

# ==== Include Directories =====================================================

target_include_directories(vmxdeck_client_auth
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# ==== Link Libraries ==========================================================

target_link_libraries(vmxdeck_client_auth
  PUBLIC vmxdeck::wire_protocol
  PRIVATE vmxdeck::secure_channel
  PRIVATE ${vmxdeck_client_auth_platform_libs}
)

# ==== Compile Features & Options ==============================================

target_compile_features(vmxdeck_client_auth PUBLIC cxx_std_20)
vmxdeck_enable_strict_cxx_warnings(vmxdeck_client_auth)
