# Tests of the USB bootloader set (src/bootloader/), in their own executable
# so they stay apart from the deck's unit tests: the image format and
# protocol (U-*, P-*), the boot decision (B-*) and the host updater (H-*)
# on a simulated device running the real core over a strict flash model
# (sim/), and power cuts at every flash operation (X-*). Test IDs follow
# docs/future_work/usb_bootloader_plan.md §7.

# ==== Sources =================================================================

set(vmxdeck_bootloader_test_sources
  BootDecisionTest.cpp
  BootloaderProtocolTest.cpp
  FirmwareImageTest.cpp
  PowerCutTest.cpp
  StreamTransportTest.cpp
  TestKeys.h
  UpdateFlowTest.cpp
  sim/FakeFlash.cpp
  sim/FakeFlash.h
  sim/SimDevice.cpp
  sim/SimDevice.h
  sim/SimHelpers.h
  sim/TcpSimServer.cpp
  sim/TcpSimServer.h
)

# ==== Target Definition =======================================================

add_executable(vmxdeck_bootloader_tests ${vmxdeck_bootloader_test_sources})

# ==== Link Libraries ==========================================================

# Monocypher's Ed25519 (signing test images) comes through
# firmware_update, which signs packages; linking it here again would list the
# archive twice.
target_link_libraries(vmxdeck_bootloader_tests
  PRIVATE vmxdeck::bootloader_board
  PRIVATE vmxdeck::wire_protocol
  PRIVATE embr::boot_update
  PRIVATE asio_standalone
  PRIVATE GTest::gtest_main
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
