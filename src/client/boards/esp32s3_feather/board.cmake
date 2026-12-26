# Board configuration for the Adafruit ESP32-S3 Feather (ESP32-S3, ESP-IDF).
# Included by root CMakeLists.txt (cmake/VmxDeckBoard.cmake) before
# VmxDeckEmbr.cmake / toolchain setup.

set(IDF_TARGET "esp32s3")
# The Xtensa windowed ABI spills register windows onto the task's stack, and
# ESP-IDF's drivers, logging and interrupt entry run there too: twice the other
# boards' stacks (system_context.h; the same overflowed the health task's flash
# reads).
set(VMXDECK_BOARD_TASK_STACK_SCALE 2)
include("${CMAKE_CURRENT_LIST_DIR}/../esp32_common/family.cmake")
