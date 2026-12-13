# The USB bootloader and everything that exercises it, kept apart from the
# deck's main firmware and host apps until its tests are accepted
# (docs/future_work/usb_bootloader_plan.md). Nothing outside src/bootloader/
# and tests/bootloader/ links these targets.
#
# - firmware_image (C11): the image header, CRC, body hash, signatures
# - bootloader_protocol (C11): the frozen wire protocol
# - boot_contract (C11): the mailbox and slot words the bootloader and apps share
# - bootloader_core (C11): the platform-free boot decision and upload logic
# - boards/<board> (C11): the board's flash map for the bootloader
# - firmware_update (C++20, host): packages, the protocol client and the updater
# - fwtool (host): the test host CLI over those
# - firmware (firmware builds): the bootloader image and its test apps

# ==== Dependencies (FetchContent / find_package) ==============================

include("${PROJECT_SOURCE_DIR}/cmake/VmxDeckMonocypher.cmake")
vmxdeck_fetch_monocypher()

# ==== Subdirectories ==========================================================

add_subdirectory(firmware_image)
add_subdirectory(bootloader_protocol)
add_subdirectory(boot_contract)
add_subdirectory(bootloader_core)
add_subdirectory(boards/${VMXDECK_BOARD})
if(VMXDECK_TARGET STREQUAL "host")
  add_subdirectory(firmware_update)
  add_subdirectory(fwtool)
elseif(VMXDECK_TARGET STREQUAL "firmware")
  add_subdirectory(firmware)
endif()
