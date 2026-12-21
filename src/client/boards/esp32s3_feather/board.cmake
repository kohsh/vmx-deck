# Board configuration for the Adafruit ESP32-S3 Feather (ESP32-S3, ESP-IDF).
# Included by root CMakeLists.txt (cmake/VmxDeckBoard.cmake) before
# VmxDeckEmbr.cmake / toolchain setup.

set(IDF_TARGET "esp32s3")
# ESP-IDF's drivers, logging and interrupt entry run on the calling task's
# stack, and the Xtensa windowed ABI spills register windows onto it: six
# times the deck's FreeRTOS stacks (system_context.h; four overflowed the
# health task's flash reads).
set(VMXDECK_BOARD_TASK_STACK_SCALE 6)
include("${CMAKE_CURRENT_LIST_DIR}/../esp32_common/family.cmake")
