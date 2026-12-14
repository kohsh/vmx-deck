# ==== Dependencies (FetchContent / find_package) ==============================

# Header-only Standalone Asio (asio_standalone), from Embr's recipe: the
# implementations that use it are vmxdeck_server_transport,
# vmxdeck_web_service (through Crow) and the tests' socket helpers. None of
# them exposes it publicly.
include(EmbrHostDeps)
embr_fetch_asio()

find_package(Threads REQUIRED)

# ==== Sources =================================================================

set(vmxdeck_server_transport_sources
  InMemoryTransport.cpp
  OrderedSender.cpp
  OrderedSender.h
  SecureClientTransport.cpp
  SecureHostTransport.cpp
  SecureLink.cpp
  SecureLink.h
  TcpConnectionTransport.cpp
  TcpConnectionTransport.h
  TcpListener.cpp
  TcpServerTransport.cpp
  TcpClientTransport.cpp
  TcpStreamSession.cpp
  TcpStreamSession.h
  SerialDiscovery.cpp
  SerialPortWatcher.cpp
  SerialEnumerator.h
  SerialPortControl.h
  SerialTouch.cpp
  SerialTransport.cpp
  include/vmxdeck/server_transport/ITransport.h
  include/vmxdeck/server_transport/InMemoryTransport.h
  include/vmxdeck/server_transport/SecureClientTransport.h
  include/vmxdeck/server_transport/SecureHostTransport.h
  include/vmxdeck/server_transport/TcpListener.h
  include/vmxdeck/server_transport/TcpServerTransport.h
  include/vmxdeck/server_transport/TcpClientTransport.h
  include/vmxdeck/server_transport/SerialDiscovery.h
  include/vmxdeck/server_transport/SerialTouch.h
  include/vmxdeck/server_transport/SerialPortWatcher.h
  include/vmxdeck/server_transport/SerialTransport.h
)

# Platform-specific serial enumeration and port control: CMake picks one source
# per concern instead of #ifdefs in shared code. The matching system libraries
# are collected here and linked below.
if (WIN32)
  list(APPEND vmxdeck_server_transport_sources
    SerialEnumerator_windows.cpp
    SerialPortControl_windows.cpp
  )
  set(vmxdeck_server_transport_platform_libs setupapi)
elseif (APPLE)
  list(APPEND vmxdeck_server_transport_sources
    SerialEnumerator_macos.cpp
    SerialPortControl_posix.cpp
  )
  set(vmxdeck_server_transport_platform_libs "-framework IOKit" "-framework CoreFoundation")
elseif (UNIX)
  list(APPEND vmxdeck_server_transport_sources
    SerialEnumerator_linux.cpp
    SerialPortControl_posix.cpp
  )
  set(vmxdeck_server_transport_platform_libs "")
else()
  message(FATAL_ERROR "vmxdeck::server_transport: no serial port backend for ${CMAKE_SYSTEM_NAME}")
endif()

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
  PUBLIC vmxdeck::client_auth
  PRIVATE vmxdeck::secure_channel
  PRIVATE asio_standalone
  PRIVATE Threads::Threads
  PRIVATE ${vmxdeck_server_transport_platform_libs}
)

# ==== Compile Features & Options ==============================================

target_compile_features(vmxdeck_server_transport PUBLIC cxx_std_20)
vmxdeck_enable_strict_cxx_warnings(vmxdeck_server_transport)
