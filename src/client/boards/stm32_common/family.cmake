# The STM32 family: what its boards (stm32f411ce_blackpill,
# stm32g474ce_weact) share. Included at the end of their board.cmake, which
# sets VMXDECK_BOARD_HAL_BACKEND (the chip's Embr backend, stm32f4 or
# stm32g4), VMXDECK_EMBR_BOARD_TARGET and VMXDECK_MCU_LINK_TARGETS; the
# board's other values are in its board_params.h.

set(VMXDECK_BOARD_PACKAGE "stm32_common")
set(VMXDECK_BOARD_SOURCES board_boot.c board_config.c board_irqs.c)
set(VMXDECK_BOARD_OS_BACKEND "freertos")
# FreeRTOSConfig.h, and each chip's ST HAL configuration (stm32f4xx_hal_conf.h,
# stm32g4xx_hal_conf.h).
set(VMXDECK_BOARD_CONFIG_DIR "${CMAKE_CURRENT_LIST_DIR}/config")
set(VMXDECK_BOOT_APP_PORT_TARGET "embr::boot_app_${VMXDECK_BOARD_HAL_BACKEND}")
set(VMXDECK_BOOT_PORT_TARGET "embr::boot_port_${VMXDECK_BOARD_HAL_BACKEND}")
set(VMXDECK_BOOT_PORT_DISPLAY_TARGET "embr::boot_port_${VMXDECK_BOARD_HAL_BACKEND}_display")
set(VMXDECK_BOOTLOADER_LINKER_SCRIPT
  "${CMAKE_CURRENT_LIST_DIR}/../../../bootloader/boards/stm32_common/bootloader.ld"
)
