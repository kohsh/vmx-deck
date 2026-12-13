# Targets:
# - vmxdeck_fwtool: the bootloader's test host. Makes signing keys and .vxfw
#   packages, and drives a bootloader (info, update, reboot, the 1200-baud
#   touch) over a serial port or a TCP socket (Renode). Host only.

# ==== Sources =================================================================

set(vmxdeck_fwtool_sources
  main.cpp
)

# ==== Target Definition =======================================================

add_executable(vmxdeck_fwtool ${vmxdeck_fwtool_sources})

# ==== Link Libraries ==========================================================

target_link_libraries(vmxdeck_fwtool
  PRIVATE vmxdeck::bootloader_board
  PRIVATE vmxdeck::firmware_update
  PRIVATE CLI11::CLI11
)

# ==== Compile Features & Options ==============================================

target_compile_features(vmxdeck_fwtool PRIVATE cxx_std_20)
vmxdeck_enable_strict_cxx_warnings(vmxdeck_fwtool)
