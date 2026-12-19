# Board configuration for Raspberry Pi Pico 2 (RP2350 Hazard3 RISC-V).
# Included by root CMakeLists.txt before VmxDeckEmbr.cmake / toolchain setup.

set(VMXDECK_BOARD_HAL_BACKEND "rp2350")
set(VMXDECK_BOARD_OS_BACKEND "freertos")
set(EMBR_RP2350_ISA "riscv" CACHE STRING "RP2350 CPU ISA (arm or riscv)" FORCE)
set(VMXDECK_BOARD_CONFIG_DIR "${CMAKE_CURRENT_LIST_DIR}/../rp2350_pico2_common/config")
set(VMXDECK_BOARD_ID 0x23500501)
set(VMXDECK_BOARD_RELEASE_TAG "pico2-rp2350-riscv")
set(VMXDECK_EMBR_BOARD_TARGET "embr::board_rp2350_pico2")
set(VMXDECK_BOOT_APP_PORT_TARGET "embr::boot_app_rp2350")
set(VMXDECK_BOOT_PORT_TARGET "embr::boot_port_rp2350")
set(VMXDECK_BOOT_PORT_DISPLAY_TARGET "embr::boot_port_rp2350_display")
set(VMXDECK_MCU_LINK_TARGETS "embr::board_rp2350_pico2")
set(VMXDECK_BOOTLOADER_LINKER_SCRIPT
  "${CMAKE_CURRENT_LIST_DIR}/../../../bootloader/boards/rp2350_pico2_riscv/bootloader.ld"
)
