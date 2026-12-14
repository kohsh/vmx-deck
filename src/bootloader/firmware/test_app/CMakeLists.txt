# Targets:
# - vmxdeck_test_app_<kind> for kind good, nusb, hang, crsh, late: test apps
#   linked at 0x08010200 for the bootloader's slot, each with a .bin beside
#   the ELF for `embr_boot_tool pack`.

include("${PROJECT_SOURCE_DIR}/src/bootloader/boards/${VMXDECK_BOARD}/flash_map.cmake")

set(_vmxdeck_test_app_kinds good nusb hang crsh late)

foreach(kind IN LISTS _vmxdeck_test_app_kinds)
  list(FIND _vmxdeck_test_app_kinds ${kind} index)
  math(EXPR kind_id "${index} + 1")
  set(target vmxdeck_test_app_${kind})

  add_executable(${target} main.c)
  target_link_libraries(${target}
    PRIVATE
      vmxdeck::bootloader_bsp
      CMSIS::STM32::F411xE
      STM32::NoSys
  )
  embr_boot_app_link(${target}
    SLOT_ADDRESS ${VMXDECK_FLASH_SLOT_ADDRESS}
    SLOT_SIZE    ${VMXDECK_FLASH_SLOT_SIZE}
    RAM_ADDRESS  ${VMXDECK_FLASH_RAM_ADDRESS}
    RAM_SIZE     ${VMXDECK_FLASH_RAM_SIZE}
    HEAP_SIZE    0
    STACK_SIZE   0x1000
  )
  target_compile_definitions(${target} PRIVATE VMXDECK_TEST_APP_KIND=${kind_id})
  target_compile_features(${target} PRIVATE c_std_11)
  vmxdeck_enable_strict_c_warnings(${target})
  vmxdeck_enable_fatal_link_warnings(${target})
  stm32_print_size_of_target(${target})
  stm32_generate_binary_file(${target})
endforeach()
