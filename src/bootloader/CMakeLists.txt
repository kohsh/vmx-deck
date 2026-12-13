# The USB bootloader and everything that exercises it, kept apart from the
# deck's main firmware and host apps until its tests are accepted
# (docs/future_work/usb_bootloader_plan.md). Nothing outside src/bootloader/
# and tests/bootloader/ links these targets.
#
# - firmware_image (C11): the image header, CRC, body hash, signatures
# - bootloader_protocol (C11): the frozen wire protocol
# - bootloader_core (C11): the platform-free boot decision and upload logic

# ==== Dependencies (FetchContent / find_package) ==============================

include("${PROJECT_SOURCE_DIR}/cmake/VmxDeckMonocypher.cmake")
vmxdeck_fetch_monocypher()

# ==== Subdirectories ==========================================================

add_subdirectory(firmware_image)
add_subdirectory(bootloader_protocol)
