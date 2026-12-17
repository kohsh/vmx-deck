# Targets:
# - vmxdeck_secure_identity (`vmxdeck::secure_identity`): VMX Deck's secure
#   channel identity and pairing file tags, for Embr Link's channel, pairing
#   and secure transports. C11; built for the host and the web client.

# ==== Sources =================================================================

set(vmxdeck_secure_identity_sources
  secure_identity.c
  include/vmxdeck/secure_identity/secure_identity.h
)

# ==== Target Definition =======================================================

add_library(vmxdeck_secure_identity STATIC ${vmxdeck_secure_identity_sources})
add_library(vmxdeck::secure_identity ALIAS vmxdeck_secure_identity)

# ==== Include Directories =====================================================

target_include_directories(vmxdeck_secure_identity
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# ==== Link Libraries ==========================================================

target_link_libraries(vmxdeck_secure_identity
  PUBLIC embr::link_channel
)

# ==== Compile Features & Options ==============================================

target_compile_features(vmxdeck_secure_identity PUBLIC c_std_11)
vmxdeck_enable_strict_c_warnings(vmxdeck_secure_identity)
