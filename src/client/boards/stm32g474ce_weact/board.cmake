# Board configuration for the WeAct STM32G474CEU6 Core.
# Included by root CMakeLists.txt (cmake/VmxDeckBoard.cmake) before
# VmxDeckEmbr.cmake / toolchain setup.

set(VMXDECK_BOARD_HAL_BACKEND "stm32g4")
set(VMXDECK_EMBR_BOARD_TARGET "embr::board_stm32g474ce_weact")
set(VMXDECK_MCU_LINK_TARGETS CMSIS::STM32::G474xx STM32::NoSys)
include("${CMAKE_CURRENT_LIST_DIR}/../stm32_common/family.cmake")
