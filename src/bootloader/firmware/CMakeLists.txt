# The bootloader firmware and its test apps (firmware builds only).
#
# - bootloader (`vmxdeck_bootloader`): the bootloader image, sectors 0-2
# - test_app (`vmxdeck_test_app_<kind>`): five test apps at 0x08010200

# The bootloader's version, as major << 24 | minor << 16 | patch.
set(VMXDECK_BL_VERSION_MAJOR 0)
set(VMXDECK_BL_VERSION_MINOR 1)
set(VMXDECK_BL_VERSION_PATCH 0)

option(VMXDECK_BL_DISPLAY
  "The bootloader shows its status on the deck's LCD (embr::boot_port_stm32f4_display)" ON)

option(VMXDECK_BL_REQUIRE_BOR
  "The bootloader refuses writes unless BOR is at level 3 (plan D11)" ON)

# ==== Size Optimisation =======================================================

# The bootloader must fit its 44 KB gate in every build type (plan §5.1), so
# everything it links is compiled with -Os (debug info kept). In firmware
# builds these libraries serve only the bootloader and its test apps (the
# port and the BSP set -Os themselves):
foreach(_target
    monocypher monocypher_ed25519 embr_boot_image
    embr_boot_protocol embr_boot_contract embr_boot_core
    vmxdeck_bootloader_board)
  target_compile_options(${_target} PRIVATE -Os)
endforeach()

add_subdirectory(bootloader)
add_subdirectory(test_app)
