# VMX Deck-specific bootloader host integration tests: USB identity checks
# (`VXD-` / `VXB-`), `DeckFirmwareUpdate` wiring onto `embr::boot::DeviceUpdater`
# on Embr's simulated board (`embr::boot_sim`) with the deck's layout,
# `ClientHost::updateFirmware()` (D08), and `server --list-ports` /
# `--update-firmware` (`PortListing`, `FirmwareUpdateCommand`).
# Generic Embr Boot core, protocol, image, power-cut, transport, and
# `DeviceUpdater` tests live in Embr (`embr_boot_tests`).

# ==== Sources =================================================================

set(vmxdeck_bootloader_test_sources
  DeckFirmwareUpdateTest.cpp
  FirmwareUpdateCommandTest.cpp
  SimHelpers.h
  TestKeys.h
)

# ==== Target Definition =======================================================

add_executable(vmxdeck_bootloader_tests ${vmxdeck_bootloader_test_sources})

# ==== Link Libraries ==========================================================

# embr::boot_update (signing test packages, with Monocypher's Ed25519) comes
# through embr::boot_sim, which links it publicly: naming it here as well lists
# the archive twice, which Apple's ld turns into an error.
target_link_libraries(vmxdeck_bootloader_tests
  PRIVATE vmxdeck_server_app
  PRIVATE vmxdeck::bootloader_board
  PRIVATE vmxdeck::host_service
  PRIVATE vmx::mock
  PRIVATE embr::boot_sim
  PRIVATE GTest::gtest_main
)

# usb_identity.h only: wire_protocol's archive already comes, once, through
# host_service, and listing it again is a duplicate-library link warning.
# src/server holds the private headers of vmxdeck_server_app (as in
# tests/CMakeLists.txt).
target_include_directories(vmxdeck_bootloader_tests
  PRIVATE ${PROJECT_SOURCE_DIR}/src/server
  PRIVATE $<TARGET_PROPERTY:vmxdeck::wire_protocol,INTERFACE_INCLUDE_DIRECTORIES>
)

# ==== Compile Features & Options ==============================================

target_compile_features(vmxdeck_bootloader_tests PRIVATE cxx_std_20)
vmxdeck_enable_strict_cxx_warnings(vmxdeck_bootloader_tests BASIC)

# ==== Tests / Install / Custom Commands =======================================

# A sanitizer build on a loaded CI runner can take longer than the default
# 5 s to list its tests.
gtest_discover_tests(vmxdeck_bootloader_tests
  DISCOVERY_TIMEOUT 60
  PROPERTIES
    LABELS "bootloader"
    TIMEOUT 600
)
