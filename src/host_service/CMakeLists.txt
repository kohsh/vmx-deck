# Targets:
# - vmxdeck_host_service (`vmxdeck::host_service`): ClientHost, the client side of the
#   host apps and the CLI. Runs the serial (SerialPortWatcher), TCP
#   (TcpListener) and web (WebListener) sources, gives each client its own VmxBridge and
#   ServerSession on the shared vmx mixer, and keeps a pull-style status model
#   of the sources and clients.

# ==== Dependencies (FetchContent / find_package) ==============================

find_package(Threads REQUIRED)

# Nayuki's QR Code generator (MIT): the pairing QR codes. Only its C++ file
# is built; SOURCE_SUBDIR keeps the rest of the repository out.
include(FetchContent)
FetchContent_Declare(
  qrcodegen
  GIT_REPOSITORY https://github.com/nayuki/QR-Code-generator.git
  GIT_TAG        720f62bddb7226106071d4728c292cb1df519ceb # v1.8.0
  SOURCE_SUBDIR  do-not-build
)
vmxdeck_make_third_party_available(qrcodegen)
if (NOT TARGET qrcodegen_cpp)
  add_library(qrcodegen_cpp STATIC ${qrcodegen_SOURCE_DIR}/cpp/qrcodegen.cpp)
  target_include_directories(qrcodegen_cpp SYSTEM PUBLIC ${qrcodegen_SOURCE_DIR}/cpp)
  target_compile_features(qrcodegen_cpp PUBLIC cxx_std_11)
endif()

# ==== Sources =================================================================

set(vmxdeck_host_service_sources
  BoardCatalog.cpp
  ClientHost.cpp
  DeckFirmwareUpdate.cpp
  HostStatusModel.cpp
  HostStatusModel.h
  HostWorker.cpp
  HostWorker.h
  PairingLink.cpp
  include/vmxdeck/host_service/BoardCatalog.h
  include/vmxdeck/host_service/ClientHost.h
  include/vmxdeck/host_service/ClientHostStatus.h
  include/vmxdeck/host_service/ClientHostTypes.h
  include/vmxdeck/host_service/DeckFirmwareUpdate.h
  include/vmxdeck/host_service/PairingLink.h
)

# ==== Target Definition =======================================================

add_library(vmxdeck_host_service STATIC ${vmxdeck_host_service_sources})
add_library(vmxdeck::host_service ALIAS vmxdeck_host_service)

# ==== Include Directories =====================================================

target_include_directories(vmxdeck_host_service
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# ==== Link Libraries ==========================================================

target_link_libraries(vmxdeck_host_service
  PUBLIC vmxdeck::server_core
  PUBLIC embr::link_pairing
  PUBLIC embr::link_secure
  PRIVATE vmxdeck::secure_identity
  PUBLIC embr::link_serial
  PUBLIC vmxdeck::web_service
  PUBLIC embr::boot_update
  PRIVATE vmxdeck::wire_protocol
  PRIVATE qrcodegen_cpp
  PRIVATE asio_standalone
  PRIVATE Threads::Threads
)

# ==== Compile Features & Options ==============================================

target_compile_features(vmxdeck_host_service PUBLIC cxx_std_20)
vmxdeck_enable_strict_cxx_warnings(vmxdeck_host_service)
