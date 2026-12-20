# The VMX Deck's USB bootloader, built on Embr Boot (from Embr; design in
# Embr's docs/design/embr_boot_design.md), and everything that exercises it.
#
# - boards (C11): the board's flash map for the bootloader (boards/<board>
#   and its family's boards/<package>)
# - firmware (firmware builds): the bootloader image and its test apps

# ==== Subdirectories ==========================================================

add_subdirectory(boards)
if(VMXDECK_TARGET STREQUAL "firmware")
  add_subdirectory(firmware)
endif()
