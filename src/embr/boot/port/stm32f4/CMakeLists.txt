# Targets:
# - embr_boot_port_stm32f4 (`embr::boot_port_stm32f4`): Embr Boot's lite HAL
#   for the STM32F4, on the registers through CMSIS (no ST HAL, no USB
#   stack): chip, flash, clocks, the update button, a USB CDC port and the
#   status screen. Every pin, clock and peripheral comes from the board's
#   embrBootBsp_t, which the product links in.

# ==== Sources =================================================================

set(embr_boot_port_stm32f4_sources
  button.c
  chip.c
  clock.c
  display.c
  flash.c
  lcd.c
  lcd.h
  pin.c
  pin.h
  usb_cdc.c
  include/embr/boot/port/stm32f4/bsp.h
  include/embr/boot/port/stm32f4/button.h
  include/embr/boot/port/stm32f4/chip.h
  include/embr/boot/port/stm32f4/clock.h
  include/embr/boot/port/stm32f4/display.h
  include/embr/boot/port/stm32f4/flash.h
  include/embr/boot/port/stm32f4/usb_cdc.h
)

# ==== Target Definition =======================================================

add_library(embr_boot_port_stm32f4 STATIC ${embr_boot_port_stm32f4_sources})
add_library(embr::boot_port_stm32f4 ALIAS embr_boot_port_stm32f4)

# The newlib stubs go into each executable: as an archive member they would
# come too late for libc's references.
target_sources(embr_boot_port_stm32f4
  INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/syscalls.c)

# ==== Include Directories =====================================================

target_include_directories(embr_boot_port_stm32f4
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# ==== Link Libraries ==========================================================

target_link_libraries(embr_boot_port_stm32f4
  PUBLIC
    embr::boot_core
    embr::boot_contract
    CMSIS::STM32::F4
    STM32::F411xE
)

# ==== Compile Features & Options ==============================================

target_compile_features(embr_boot_port_stm32f4 PUBLIC c_std_11)
target_compile_options(embr_boot_port_stm32f4 PRIVATE -Os)
vmxdeck_enable_strict_c_warnings(embr_boot_port_stm32f4)
