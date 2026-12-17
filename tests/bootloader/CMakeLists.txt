# VMX Deck-specific bootloader host integration tests: USB identity checks
# (`VXD-` / `VXB-`), `DeckFirmwareUpdate` wiring onto `embr::boot::DeviceUpdater`
# on a simulated deck (`sim/`), and `ClientHost::updateFirmware()` (D08).
# Generic Embr Boot core, protocol, image, power-cut, transport, and
# `DeviceUpdater` tests live in Embr (`embr_boot_tests`).

# ==== Sources =================================================================

set(vmxdeck_bootloader_test_sources
  DeckFirmwareUpdateTest.cpp
  TestKeys.h
  sim/FakeFlash.cpp
  sim/FakeFlash.h
  sim/SimDevice.cpp
  sim/SimDevice.h
  sim/SimHelpers.h
)

# ==== Target Definition =======================================================

add_executable(vmxdeck_bootloader_tests ${vmxdeck_bootloader_test_sources})

# ==== Link Libraries ==========================================================

# Monocypher's Ed25519 (signing test images) comes through
# embr::boot_update, which signs packages; linking it here again would list the
# archive twice.
target_link_libraries(vmxdeck_bootloader_tests
  PRIVATE vmxdeck::bootloader_board
  PRIVATE vmxdeck::host_service
  PRIVATE vmx::mock
  PRIVATE embr::boot_update
  PRIVATE GTest::gtest_main
)

# usb_identity.h only: wire_protocol's archive already comes, once, through
# host_service, and listing it again is a duplicate-library link warning.
target_include_directories(vmxdeck_bootloader_tests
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
