# Board configuration for WeAct STM32F411CEU6 Black Pill.
# Included by root CMakeLists.txt before VmxDeckEmbr.cmake / toolchain setup.

set(VMXDECK_BOARD_PACKAGE "stm32f411ce_blackpill")
set(VMXDECK_BOARD_SOURCES board_boot.c board_config.c board_irqs.c)
set(VMXDECK_BOARD_HAL_BACKEND "stm32f4")
set(VMXDECK_BOARD_OS_BACKEND "freertos")
set(VMXDECK_BOARD_CONFIG_DIR "${CMAKE_CURRENT_LIST_DIR}/../../config")
set(VMXDECK_EMBR_BOARD_TARGET "embr::board_stm32f411ce_blackpill")
set(VMXDECK_BOOT_APP_PORT_TARGET "embr::boot_app_stm32f4")
set(VMXDECK_BOOT_PORT_TARGET "embr::boot_port_stm32f4")
set(VMXDECK_BOOT_PORT_DISPLAY_TARGET "embr::boot_port_stm32f4_display")
set(VMXDECK_MCU_LINK_TARGETS CMSIS::STM32::F411xE STM32::NoSys)
set(VMXDECK_BOOTLOADER_LINKER_SCRIPT
  "${CMAKE_CURRENT_LIST_DIR}/../../../bootloader/firmware/bootloader/bootloader.ld"
)
