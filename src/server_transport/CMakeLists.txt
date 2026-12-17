# Targets:
# - vmxdeck_server_transport (`vmxdeck::server_transport`): the secure
#   channel's transports, SecureHostTransport and SecureClientTransport,
#   around any Embr Link transport (`embr::link::ITransport`). Host only.

# ==== Sources =================================================================

set(vmxdeck_server_transport_sources
  OrderedSender.cpp
  OrderedSender.h
  SecureClientTransport.cpp
  SecureHostTransport.cpp
  SecureLink.cpp
  SecureLink.h
  include/vmxdeck/server_transport/SecureClientTransport.h
  include/vmxdeck/server_transport/SecureHostTransport.h
)

# ==== Target Definition =======================================================

add_library(vmxdeck_server_transport STATIC ${vmxdeck_server_transport_sources})
add_library(vmxdeck::server_transport ALIAS vmxdeck_server_transport)

# ==== Include Directories =====================================================

target_include_directories(vmxdeck_server_transport
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# ==== Link Libraries ==========================================================

target_link_libraries(vmxdeck_server_transport
  PUBLIC embr::link_transport
  PUBLIC vmxdeck::client_auth
  PRIVATE vmxdeck::secure_channel
)

# ==== Compile Features & Options ==============================================

target_compile_features(vmxdeck_server_transport PUBLIC cxx_std_20)
vmxdeck_enable_strict_cxx_warnings(vmxdeck_server_transport)
