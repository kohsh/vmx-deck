# Targets:
# - embr_boot_contract (`embr::boot_contract`): what the bootloader and
#   the apps it starts agree on: the RAM mailbox, the slot's state words and
#   the bootloader info block. C11; host and firmware.

# ==== Sources =================================================================

set(embr_boot_contract_sources
  boot_contract.c
  include/embr/boot/contract/info_block.h
  include/embr/boot/contract/mailbox.h
  include/embr/boot/contract/slot_layout.h
)

# ==== Target Definition =======================================================

add_library(embr_boot_contract STATIC ${embr_boot_contract_sources})
add_library(embr::boot_contract ALIAS embr_boot_contract)

# ==== Include Directories =====================================================

target_include_directories(embr_boot_contract
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# ==== Link Libraries ==========================================================

target_link_libraries(embr_boot_contract
  PRIVATE embr::boot_image
)

# ==== Compile Features & Options ==============================================

target_compile_features(embr_boot_contract PUBLIC c_std_11)
vmxdeck_enable_strict_c_warnings(embr_boot_contract)
