# Board configuration for the Adafruit ESP32-S3 Feather (ESP32-S3, ESP-IDF).
# Included by root CMakeLists.txt before VmxDeckEmbr.cmake / toolchain setup.

set(VMXDECK_BOARD_HAL_BACKEND "espidf")
set(VMXDECK_BOARD_OS_BACKEND "espidf")
set(IDF_TARGET "esp32s3")
set(VMXDECK_BOARD_CONFIG_DIR "")
set(VMXDECK_BOARD_ID 0xE5325301)
set(VMXDECK_BOARD_RELEASE_TAG "esp32s3-feather")
set(VMXDECK_EMBR_BOARD_TARGET "")
set(VMXDECK_BOOT_APP_PORT_TARGET "embr::boot_app_espidf")
set(VMXDECK_BOOT_PORT_TARGET "embr::boot_port_espidf")
set(VMXDECK_BOOT_PORT_DISPLAY_TARGET "")
set(VMXDECK_MCU_LINK_TARGETS "")
set(VMXDECK_BOOTLOADER_LINKER_SCRIPT "")

# ESP-IDF (Embr's cmake/EmbrEspIdf.cmake): the board's sdkconfig defaults and
# partition table, and the boot configuration compiled into ESP-IDF's
# 2nd-stage bootloader (Embr Boot's boot decision).
set(_vmxdeck_bl_board "${CMAKE_CURRENT_LIST_DIR}/../../../bootloader/boards/esp32s3_feather")
get_filename_component(_vmxdeck_bl_board "${_vmxdeck_bl_board}" ABSOLUTE)
set(EMBR_ESPIDF_BOARD_SDKCONFIG "${_vmxdeck_bl_board}/sdkconfig.defaults")
set(EMBR_ESPIDF_PARTITIONS_CSV "${_vmxdeck_bl_board}/partitions.csv")
set(EMBR_ESPIDF_BOOTLOADER_SOURCES
  "${_vmxdeck_bl_board}/bl_bsp.c"
  "${_vmxdeck_bl_board}/bl_board.c"
)
set(EMBR_ESPIDF_BOOTLOADER_INCLUDE_DIRS "${_vmxdeck_bl_board}/include")
unset(_vmxdeck_bl_board)
