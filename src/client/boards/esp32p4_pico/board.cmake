# Board configuration for the Waveshare ESP32-P4-Pico (ESP32-P4, ESP-IDF).
# Included by root CMakeLists.txt (cmake/VmxDeckBoard.cmake) before
# VmxDeckEmbr.cmake / toolchain setup.

set(IDF_TARGET "esp32p4")
set(VMXDECK_BOARD_TASK_STACK_SCALE 1)
include("${CMAKE_CURRENT_LIST_DIR}/../esp32_common/family.cmake")
