# Board configuration for the Waveshare ESP32-P4-Pico (ESP32-P4, ESP-IDF).
# Included by root CMakeLists.txt (cmake/VmxDeckBoard.cmake) before
# VmxDeckEmbr.cmake / toolchain setup.

set(IDF_TARGET "esp32p4")
# ESP-IDF's drivers, logging and interrupt entry run on the calling task's
# stack: four times the deck's FreeRTOS stacks (system_context.h).
set(VMXDECK_BOARD_TASK_STACK_SCALE 4)
include("${CMAKE_CURRENT_LIST_DIR}/../esp32_common/family.cmake")
