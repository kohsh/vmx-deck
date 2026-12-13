# Tests of the USB bootloader set (src/bootloader/), in their own executable
# so they stay apart from the deck's unit tests: the image format and
# protocol (U-*, P-*) and, as they land, the core on a strict flash
# simulator, the host updater and power-cut scenarios. Test IDs follow
# docs/future_work/usb_bootloader_plan.md §7.

# ==== Sources =================================================================

set(vmxdeck_bootloader_test_sources
  BootloaderProtocolTest.cpp
  FirmwareImageTest.cpp
  TestKeys.h
)

# ==== Target Definition =======================================================

add_executable(vmxdeck_bootloader_tests ${vmxdeck_bootloader_test_sources})

# ==== Link Libraries ==========================================================

# Monocypher's Ed25519 signs test images (the libraries only check them).
target_link_libraries(vmxdeck_bootloader_tests
  PRIVATE vmxdeck::bootloader_protocol
  PRIVATE vmxdeck::firmware_image
  PRIVATE monocypher_ed25519
  PRIVATE GTest::gtest_main
)

# ==== Compile Features & Options ==============================================

target_compile_features(vmxdeck_bootloader_tests PRIVATE cxx_std_20)
vmxdeck_enable_strict_cxx_warnings(vmxdeck_bootloader_tests BASIC)

# ==== Tests / Install / Custom Commands =======================================

gtest_discover_tests(vmxdeck_bootloader_tests
  PROPERTIES
    LABELS "bootloader"
    TIMEOUT 120
)
