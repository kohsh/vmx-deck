# Targets:
# - vmxdeck_boot_contract (`vmxdeck::boot_contract`): what the bootloader and
#   the apps it starts agree on: the RAM mailbox, the slot's state words and
#   the bootloader info block. C11; host and firmware.

# ==== Sources =================================================================

set(vmxdeck_boot_contract_sources
  boot_contract.c
  include/vmxdeck/boot_contract/info_block.h
  include/vmxdeck/boot_contract/mailbox.h
  include/vmxdeck/boot_contract/slot_layout.h
)

# ==== Target Definition =======================================================

add_library(vmxdeck_boot_contract STATIC ${vmxdeck_boot_contract_sources})
add_library(vmxdeck::boot_contract ALIAS vmxdeck_boot_contract)

# ==== Include Directories =====================================================

target_include_directories(vmxdeck_boot_contract
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# ==== Link Libraries ==========================================================

target_link_libraries(vmxdeck_boot_contract
  PRIVATE vmxdeck::firmware_image
)

# ==== Compile Features & Options ==============================================

target_compile_features(vmxdeck_boot_contract PUBLIC c_std_11)
vmxdeck_enable_strict_c_warnings(vmxdeck_boot_contract)
