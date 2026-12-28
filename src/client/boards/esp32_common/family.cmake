# The ESP32 (ESP-IDF) family: what its boards (esp32p4_pico,
# esp32s3_feather) share. Included at the end of their board.cmake, which sets
# IDF_TARGET and VMXDECK_BOARD_TASK_STACK_SCALE; the board's pins are in its
# board_params.h, its flash map and sdkconfig defaults in
# src/bootloader/boards/<board>/.

set(VMXDECK_BOARD_PACKAGE "esp32_common")
set(VMXDECK_BOARD_SOURCES app_main.c board_boot.c board_config.c board_irqs.c)
set(VMXDECK_BOARD_HAL_BACKEND "espidf")
set(VMXDECK_BOARD_OS_BACKEND "espidf")
set(VMXDECK_BOARD_CONFIG_DIR "")
# Each task's share of the time, for the Diagnostics page.
set(EMBR_OS_CPU_STATS ON)
set(VMXDECK_BOARD_CORES 2)
set(VMXDECK_EMBR_BOARD_TARGET "")
set(VMXDECK_BOOT_APP_PORT_TARGET "embr::boot_app_espidf")
set(VMXDECK_BOOT_PORT_TARGET "embr::boot_port_espidf")
set(VMXDECK_BOOT_PORT_DISPLAY_TARGET "")
set(VMXDECK_MCU_LINK_TARGETS "")
set(VMXDECK_BOOTLOADER_LINKER_SCRIPT "")

# ESP-IDF (Embr's cmake/EmbrEspIdf.cmake): the board's sdkconfig defaults, the
# family's partition table, and the boot configuration compiled into ESP-IDF's
# 2nd-stage bootloader (Embr Boot's boot decision): the family's bl_bsp.c and
# bl_board.c with the board's bl_board_params.h.
get_filename_component(_vmxdeck_bl_boards "${CMAKE_CURRENT_LIST_DIR}/../../../bootloader/boards" ABSOLUTE)
set(EMBR_ESPIDF_BOARD_SDKCONFIG "${_vmxdeck_bl_boards}/${VMXDECK_BOARD}/sdkconfig.defaults")
set(EMBR_ESPIDF_PARTITIONS_CSV "${_vmxdeck_bl_boards}/esp32_common/partitions.csv")
set(EMBR_ESPIDF_BOOTLOADER_SOURCES
  "${_vmxdeck_bl_boards}/esp32_common/bl_bsp.c"
  "${_vmxdeck_bl_boards}/esp32_common/bl_board.c"
)
set(EMBR_ESPIDF_BOOTLOADER_INCLUDE_DIRS
  "${_vmxdeck_bl_boards}/${VMXDECK_BOARD}/include"
  "${_vmxdeck_bl_boards}/esp32_common/include"
  "${_vmxdeck_bl_boards}/../include"
)
unset(_vmxdeck_bl_boards)
