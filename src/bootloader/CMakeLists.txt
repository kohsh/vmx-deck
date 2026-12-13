# The VMX Deck's USB bootloader, built on Embr Boot (src/embr/boot/), and
# everything that exercises it, kept apart from the deck's main firmware and
# host apps until its tests are accepted
# (docs/future_work/usb_bootloader_plan.md).
#
# - boards/<board> (C11): the board's flash map for the bootloader
# - firmware (firmware builds): the bootloader image and its test apps

# ==== Subdirectories ==========================================================

add_subdirectory(boards/${VMXDECK_BOARD})
if(VMXDECK_TARGET STREQUAL "firmware")
  add_subdirectory(firmware)
endif()
