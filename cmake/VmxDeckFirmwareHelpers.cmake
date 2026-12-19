# Portable post-build firmware artifact helpers (replacement for stm32-cmake's
# target generators so all MCU toolchains share the same CMakeLists.txt).

include_guard(GLOBAL)

function(vmxdeck_generate_binary_file target)
  if(CMAKE_OBJCOPY)
    add_custom_command(
      TARGET ${target}
      POST_BUILD
      COMMAND "${CMAKE_OBJCOPY}" -O binary
              "$<TARGET_FILE:${target}>"
              "${CMAKE_CURRENT_BINARY_DIR}/${target}.bin"
      BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/${target}.bin"
      COMMENT "Generating ${target}.bin"
      VERBATIM
    )
  endif()
endfunction()

function(vmxdeck_generate_hex_file target)
  if(CMAKE_OBJCOPY)
    add_custom_command(
      TARGET ${target}
      POST_BUILD
      COMMAND "${CMAKE_OBJCOPY}" -O ihex
              "$<TARGET_FILE:${target}>"
              "${CMAKE_CURRENT_BINARY_DIR}/${target}.hex"
      BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/${target}.hex"
      COMMENT "Generating ${target}.hex"
      VERBATIM
    )
  endif()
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
