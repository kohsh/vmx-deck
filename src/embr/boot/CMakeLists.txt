# Embr Boot: a signed, single-slot bootloader. A product supplies its board's
# flash map, its identity and its keys (src/bootloader/ for the VMX Deck).
#
# - image (C11): the image header, CRC, body hash, signatures
# - protocol (C11): the frozen wire protocol
# - contract (C11): the mailbox and slot words the bootloader and apps share
# - core (C11): the platform-free boot decision and upload logic
# - update (C++20, host): packages, the protocol client and the updater
# - tool (host): the command-line host over those
# - port/stm32f4 (firmware): the lite HAL for STM32F4 boards

# ==== Dependencies (FetchContent / find_package) ==============================

include("${PROJECT_SOURCE_DIR}/cmake/VmxDeckMonocypher.cmake")
vmxdeck_fetch_monocypher()

# ==== Subdirectories ==========================================================

add_subdirectory(image)
add_subdirectory(protocol)
add_subdirectory(contract)
add_subdirectory(core)
if(VMXDECK_TARGET STREQUAL "host")
  add_subdirectory(update)
  add_subdirectory(tool)
elseif(VMXDECK_TARGET STREQUAL "firmware")
  add_subdirectory(port/stm32f4)
endif()
