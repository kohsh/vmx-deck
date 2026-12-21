# The Raspberry Pi Pico 2 (RP2350) family: what its two boards
# (rp2350_pico2_arm, rp2350_pico2_riscv) share. Included at the end of their
# board.cmake, which sets EMBR_RP2350_ISA.

set(VMXDECK_BOARD_PACKAGE "rp2350_pico2_common")
set(VMXDECK_BOARD_SOURCES board_boot.c board_config.c board_irqs.c)
set(VMXDECK_BOARD_HAL_BACKEND "rp2350")
set(VMXDECK_BOARD_OS_BACKEND "freertos")
set(VMXDECK_BOARD_CONFIG_DIR "${CMAKE_CURRENT_LIST_DIR}/config")
set(VMXDECK_EMBR_BOARD_TARGET "embr::board_rp2350_pico2")
set(VMXDECK_BOOT_APP_PORT_TARGET "embr::boot_app_rp2350")
set(VMXDECK_BOOT_PORT_TARGET "embr::boot_port_rp2350")
set(VMXDECK_BOOT_PORT_DISPLAY_TARGET "embr::boot_port_rp2350_display")
set(VMXDECK_MCU_LINK_TARGETS "embr::board_rp2350_pico2")
# Each ISA links the bootloader its own way (src/bootloader/boards/<board>/).
set(VMXDECK_BOOTLOADER_LINKER_SCRIPT
  "${CMAKE_CURRENT_LIST_DIR}/../../../bootloader/boards/rp2350_pico2_common/bootloader.ld"
)
