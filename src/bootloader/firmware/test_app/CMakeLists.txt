# Targets:
# - vmxdeck_test_app_<kind> for kind good, nusb, hang, crsh, late: test apps
#   linked for the bootloader's slot (its body; on ESP-IDF an app for the
#   ota_0 partition), each with a .bin beside the ELF for
#   `embr_boot_tool pack`.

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
      ${VMXDECK_BOOT_APP_PORT_TARGET}
      ${VMXDECK_MCU_LINK_TARGETS}
  )
  if(EMBR_HAL_BACKEND STREQUAL "espidf")
    # An ESP-IDF app for the ota_0 partition: <target>.bin from esptool.
    embr_espidf_add_app(${target})
    target_compile_definitions(${target} PRIVATE VMXDECK_TEST_APP_KIND=${kind_id})
    target_compile_features(${target} PRIVATE c_std_11)
    vmxdeck_enable_strict_c_warnings_on_sources(main.c)
    continue()
  endif()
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
  vmxdeck_enable_strict_c_warnings_on_sources(main.c)
  vmxdeck_enable_fatal_link_warnings(${target})
  if(COMMAND pico_enable_stdio_uart)
    pico_enable_stdio_uart(${target} 0)
    pico_enable_stdio_usb(${target} 0)
    pico_set_printf_implementation(${target} none)
  endif()
  vmxdeck_print_size_of_target(${target})
  vmxdeck_generate_binary_file(${target})
  if(COMMAND pico_add_extra_outputs)
    pico_add_extra_outputs(${target})
  endif()
endforeach()
