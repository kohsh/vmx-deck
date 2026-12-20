# Board configuration for Raspberry Pi Pico 2 (RP2350 Hazard3 RISC-V).
# Included by root CMakeLists.txt (cmake/VmxDeckBoard.cmake) before
# VmxDeckEmbr.cmake / toolchain setup.

set(EMBR_RP2350_ISA "riscv" CACHE STRING "RP2350 CPU ISA (arm or riscv)" FORCE)
include("${CMAKE_CURRENT_LIST_DIR}/../rp2350_pico2_common/family.cmake")
