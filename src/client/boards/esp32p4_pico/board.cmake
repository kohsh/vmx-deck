# Board configuration for the Waveshare ESP32-P4-Pico (ESP32-P4, ESP-IDF).
# Included by root CMakeLists.txt (cmake/VmxDeckBoard.cmake) before
# VmxDeckEmbr.cmake / toolchain setup.

set(IDF_TARGET "esp32p4")
# ESP-IDF's flash functions go deep: confirming an update takes 340 words of the health
# task's stack, and the line it logs then takes more than the other boards' 384.
set(VMXDECK_BOARD_TASK_STACK_SCALE 2)
include("${CMAKE_CURRENT_LIST_DIR}/../esp32_common/family.cmake")
