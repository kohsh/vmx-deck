# Targets:
# - vmxdeck_test_app_<kind> for kind good, nusb, hang, crsh, late: test apps
#   linked at 0x08010200 for the bootloader's slot, each with a .bin beside
#   the ELF for `vmxdeck_fwtool pack`.

set(_vmxdeck_test_app_kinds good nusb hang crsh late)

foreach(kind IN LISTS _vmxdeck_test_app_kinds)
  list(FIND _vmxdeck_test_app_kinds ${kind} index)
  math(EXPR kind_id "${index} + 1")
  set(target vmxdeck_test_app_${kind})

  add_executable(${target} main.c)
  target_link_libraries(${target}
    PRIVATE
      vmxdeck::bl_platform
      vmxdeck::boot_contract
      vmxdeck::firmware_image
      CMSIS::STM32::F411xE
      STM32::NoSys
  )
  stm32_add_linker_script(${target} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/test_app.ld)
  target_compile_definitions(${target} PRIVATE VMXDECK_TEST_APP_KIND=${kind_id})
  target_compile_features(${target} PRIVATE c_std_11)
  vmxdeck_enable_strict_c_warnings(${target})
  vmxdeck_enable_fatal_link_warnings(${target})
  stm32_print_size_of_target(${target})
  stm32_generate_binary_file(${target})
endforeach()
