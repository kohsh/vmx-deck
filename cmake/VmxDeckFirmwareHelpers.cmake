# Portable post-build firmware artifact helpers (replacement for stm32-cmake's
# target generators so all MCU toolchains share the same CMakeLists.txt).

include_guard(GLOBAL)

# The images beside a firmware ELF: <target>.bin (what embr_boot_tool packs)
# and, with HEX, <target>.hex. Where the MCU's SDK writes its own outputs
# (pico-sdk's pico_add_extra_outputs(): .bin, .hex, .uf2 and .dis) they come
# from it, since a second rule for the same file is an error under Ninja;
# elsewhere objcopy makes them.
function(vmxdeck_add_firmware_outputs target)
  cmake_parse_arguments(PARSE_ARGV 1 arg "HEX" "" "")
  if(COMMAND pico_add_extra_outputs)
    pico_add_extra_outputs(${target})
    return()
  endif()
  if(NOT CMAKE_OBJCOPY)
    return()
  endif()
  set(formats binary bin)
  if(arg_HEX)
    list(APPEND formats ihex hex)
  endif()
  while(formats)
    list(POP_FRONT formats format extension)
    add_custom_command(
      TARGET ${target}
      POST_BUILD
      COMMAND "${CMAKE_OBJCOPY}" -O ${format}
              "$<TARGET_FILE:${target}>"
              "${CMAKE_CURRENT_BINARY_DIR}/${target}.${extension}"
      BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/${target}.${extension}"
      COMMENT "Generating ${target}.${extension}"
      VERBATIM
    )
  endwhile()
endfunction()

function(vmxdeck_print_size_of_target target)
  if(COMMAND stm32_print_size_of_target)
    stm32_print_size_of_target(${target})
  elseif(CMAKE_SIZE)
    add_custom_target(${target}_always_display_size
      ALL
      COMMAND "${CMAKE_SIZE}" "$<TARGET_FILE:${target}>"
      COMMENT "Target sizes (${target}):"
      DEPENDS ${target}
      VERBATIM
    )
  endif()
endfunction()
