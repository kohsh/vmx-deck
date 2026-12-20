# Board configuration for the WeAct STM32F411CEU6 Black Pill.
# Included by root CMakeLists.txt (cmake/VmxDeckBoard.cmake) before
# VmxDeckEmbr.cmake / toolchain setup.

set(VMXDECK_BOARD_HAL_BACKEND "stm32f4")
set(VMXDECK_EMBR_BOARD_TARGET "embr::board_stm32f411ce_blackpill")
set(VMXDECK_MCU_LINK_TARGETS CMSIS::STM32::F411xE STM32::NoSys)
include("${CMAKE_CURRENT_LIST_DIR}/../stm32_common/family.cmake")
