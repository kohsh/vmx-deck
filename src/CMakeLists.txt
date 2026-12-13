# ==== Dependencies (FetchContent / find_package) ==============================

if(VMXDECK_TARGET STREQUAL "host")
  include("${CMAKE_CURRENT_LIST_DIR}/../cmake/VmxDeckHostDeps.cmake")
  vmxdeck_fetch_shared_host_deps()
endif()

# ==== Subdirectories ==========================================================

# Toolchain-agnostic C11 libraries (compiled for host and firmware; the web
# target needs only the protocol, the client core and the secure channel)
add_subdirectory(board_spec)
add_subdirectory(wire_protocol)
add_subdirectory(client_core)
if(VMXDECK_TARGET STREQUAL "web")
  add_subdirectory(secure_channel)
  add_subdirectory(web_client)
  return()
endif()
add_subdirectory(client_hal)
add_subdirectory(client_os)
add_subdirectory(client_drivers)

# The USB bootloader (Embr Boot in src/embr/, the deck's in src/bootloader/),
# its test apps and its host updater, built but not yet linked by the deck's
# own firmware or apps.
if(VMXDECK_BUILD_BOOTLOADER)
  add_subdirectory(embr)
  add_subdirectory(bootloader)
endif()

if(VMXDECK_TARGET STREQUAL "host")
  add_subdirectory(secure_channel)
  add_subdirectory(server_transport)
  add_subdirectory(client_auth)
  add_subdirectory(web_client)
  add_subdirectory(web_service)
  add_subdirectory(web_assets)
  add_subdirectory(mixer_mock)
  add_subdirectory(mixer_host)
  add_subdirectory(local_mixer)
  add_subdirectory(volume_memory)
  add_subdirectory(server)
  add_subdirectory(host_service)
  add_subdirectory(app_core)
  if(VMXDECK_BUILD_SERVER_TEST_CLIENT)
    add_subdirectory(server_test_client)
  endif()
  if(VMXDECK_BUILD_CLIENT_FRONT_PANEL_SIM)
    add_subdirectory(client_front_panel_sim)
  endif()
elseif(VMXDECK_TARGET STREQUAL "firmware")
  add_subdirectory(client)
endif()
