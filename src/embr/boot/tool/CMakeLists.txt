# Targets:
# - embr_boot_tool: the bootloader's test host. Makes signing keys and .embr
#   packages, and drives a bootloader (info, update, reboot, the 1200-baud
#   touch) over a serial port or a TCP socket (Renode). Host only.

# ==== Sources =================================================================

set(embr_boot_tool_sources
  main.cpp
)

# ==== Target Definition =======================================================

add_executable(embr_boot_tool ${embr_boot_tool_sources})

# ==== Link Libraries ==========================================================

target_link_libraries(embr_boot_tool
  PRIVATE vmxdeck::bootloader_board
  PRIVATE embr::boot_update
  PRIVATE CLI11::CLI11
)

# ==== Compile Features & Options ==============================================

target_compile_features(embr_boot_tool PRIVATE cxx_std_20)
vmxdeck_enable_strict_cxx_warnings(embr_boot_tool)
