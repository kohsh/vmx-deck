# ==== Options & Cache Variables ===============================================

# VMXDECK_BOARD is declared in the root CMakeLists.txt.
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/boards/${VMXDECK_BOARD}/CMakeLists.txt")
  message(FATAL_ERROR "Unsupported VMXDECK_BOARD '${VMXDECK_BOARD}' (missing src/client/boards/${VMXDECK_BOARD}/CMakeLists.txt)")
endif()

# ==== Dependencies (FetchContent / find_package) ==============================

# Active board support package (`vmxdeck::board`).
add_subdirectory("boards/${VMXDECK_BOARD}")

# ==== Sources =================================================================

set(vmxdeck_client_app_sources
  main.c
  system_context.c
  tasks/task_protocol.c
  tasks/task_input.c
  tasks/task_display.c
  tasks/task_health.c
)

# ==== Target Definition =======================================================

# The deck's app, client.elf, links into the bootloader's app slot (the
# bootloader board's flash_map.cmake); the bootloader starts it. With
# EMBR_BOOT_TOOL naming a host build's embr_boot_tool, it is also packed and
# signed into client.embr, the package the bootloader installs.
# The firmware's version as packages carry it (major << 24 | minor << 16 |
# patch), reported to hosts in CLIENT_INFO.
math(EXPR vmxdeck_client_firmware_version
  "(${PROJECT_VERSION_MAJOR} << 24) | (${PROJECT_VERSION_MINOR} << 16) | ${PROJECT_VERSION_PATCH}"
  OUTPUT_FORMAT HEXADECIMAL
)

function(vmxdeck_add_client_image target)
  add_executable(${target}
    ${vmxdeck_client_app_sources}
    board.h
    system_context.h
    tasks/task_protocol.h
    tasks/task_input.h
    tasks/task_display.h
    tasks/task_health.h
  )

  target_include_directories(${target}
    PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}
  )

  # Application links ONLY against portable interfaces, the active board
  # package (`vmxdeck::board`), and factory-selected backends
  # (`embr::hal_backend`, `embr::os_backend`) — zero MCU vendor or RTOS
  # headers leak in.
  target_link_libraries(${target}
    PRIVATE
      vmxdeck::board
      vmxdeck::board_spec
      vmxdeck::wire_protocol
      vmxdeck::client_core
      embr::drv
      embr::hal_backend
      embr::os_backend
      embr::boot_app
      ${VMXDECK_EMBR_BOARD_TARGET}
  )
  if(EMBR_HAL_BACKEND STREQUAL "espidf")
    # An ESP-IDF app (the slot's body, in the ota_0 partition):
    # esptool elf2image writes <target>.bin beside the ELF.
    target_link_libraries(${target} PRIVATE ${VMXDECK_BOOT_APP_PORT_TARGET})
    embr_espidf_add_app(${target})
    # ESP-IDF's linker scripts give the app an RWX segment (IRAM code and
    # data share one region): not this app's to fix.
    target_link_options(${target} PRIVATE -Wl,--no-warn-rwx-segments)
  endif()

  target_compile_features(${target} PRIVATE c_std_11)
  target_compile_definitions(${target}
    PRIVATE
      VMXDECK_FIRMWARE_VERSION=${vmxdeck_client_firmware_version}U
  )
  vmxdeck_enable_fatal_link_warnings(${target})

  vmxdeck_print_size_of_target(${target})

  # The raw .bin beside the ELF: what embr_boot_tool packs.
  if(NOT EMBR_HAL_BACKEND STREQUAL "espidf")
    vmxdeck_generate_binary_file(${target})
  endif()
  if(COMMAND pico_add_extra_outputs)
    pico_add_extra_outputs(${target})
  endif()
endfunction()

vmxdeck_enable_strict_c_warnings_on_sources(${vmxdeck_client_app_sources})

include("${PROJECT_SOURCE_DIR}/src/bootloader/boards/${VMXDECK_BOARD}/flash_map.cmake")
vmxdeck_add_client_image(client)
embr_boot_app_link(client
  SLOT_ADDRESS  ${VMXDECK_FLASH_SLOT_ADDRESS}
  SLOT_SIZE     ${VMXDECK_FLASH_SLOT_SIZE}
  RAM_ADDRESS   ${VMXDECK_FLASH_RAM_ADDRESS}
  RAM_SIZE      ${VMXDECK_FLASH_RAM_SIZE}
  # The body follows the slot's 0x200-byte header on every board (on
  # ESP-IDF, at the start of the ota_0 partition).
  HEADER_OFFSET 0x200
)
# Development builds sign with the bootloader's test key (key ID 0); the
# release workflow names the release key (key ID 1) here
# (docs/topics/releasing.md).
set(VMXDECK_FIRMWARE_SIGNING_KEY
  "${PROJECT_SOURCE_DIR}/tests/bootloader/keys/test_signing_seed.hex"
  CACHE FILEPATH "Seed file client.embr is signed with")
set(VMXDECK_FIRMWARE_SIGNING_KEY_ID 0 CACHE STRING
  "The bootloader key ID of VMXDECK_FIRMWARE_SIGNING_KEY (0 test, 1 release)")
embr_boot_app_package(client
  BOARD_ID ${VMXDECK_FLASH_BOARD_ID}
  VERSION  ${PROJECT_VERSION}
  KEY      "${VMXDECK_FIRMWARE_SIGNING_KEY}"
  KEY_ID   ${VMXDECK_FIRMWARE_SIGNING_KEY_ID}
  OUTPUT   "${CMAKE_CURRENT_BINARY_DIR}/client.embr"
)
