cmake_minimum_required(VERSION 3.21)

# ==== Options & Cache Variables ===============================================

set(VMXDECK_TARGET "host" CACHE STRING "Build target toolchain (host, firmware or web)")
set_property(CACHE VMXDECK_TARGET PROPERTY STRINGS "host" "firmware" "web")

if(NOT VMXDECK_TARGET MATCHES "^(host|firmware|web)$")
  message(FATAL_ERROR "VMXDECK_TARGET must be 'host', 'firmware' or 'web' (got '${VMXDECK_TARGET}').")
endif()

# Board package (src/client/boards/<VMXDECK_BOARD>). Host builds read only its
# toolchain-agnostic display spec (`vmxdeck::board_spec`).
set(VMXDECK_BOARD "stm32f411ce_blackpill" CACHE STRING "Board package (src/client/boards/<VMXDECK_BOARD>)")

# The USB bootloader set (src/bootloader/): its firmware, test apps and their
# tests, and Embr Boot, which the deck's firmware (embr::boot_app) and host
# apps (embr::boot_update, to update decks) link.
option(VMXDECK_BUILD_BOOTLOADER "Build the USB bootloader, its test apps and its host updater" ON)

if(VMXDECK_TARGET STREQUAL "web")
  option(VMXDECK_BUILD_TESTS       "Build the WebAssembly unit tests (run under Node)" ON)
else()
  option(VMXDECK_BUILD_SERVER_TEST_CLIENT "Build host server_test_client application" ON)
  option(VMXDECK_BUILD_CLIENT_FRONT_PANEL_SIM "Build SDL2 virtual front-panel GUI for Renode emulation" ON)
  option(VMXDECK_BUILD_TESTS       "Build host unit and integration tests" ON)
  option(VMXDECK_BUILD_APP_SDK     "Build the app SDK the native apps link: libvmxdeck_app_core and its headers (macOS), VmxDeckBridge.dll (Windows)" OFF)
  # The host apps and the front panel update decks through embr::boot_update.
  if(NOT VMXDECK_BUILD_BOOTLOADER)
    message(FATAL_ERROR "Host builds need VMXDECK_BUILD_BOOTLOADER: the host apps update decks through Embr Boot")
  endif()
endif()

# ==== Toolchain (must precede project()) ======================================

# Board descriptor first: sets VMXDECK_BOARD_HAL_BACKEND, VMXDECK_BOARD_OS_BACKEND,
# VMXDECK_BOARD_CONFIG_DIR, and target names before Embr's toolchain recipes run.
if(NOT EXISTS "${CMAKE_CURRENT_LIST_DIR}/src/client/boards/${VMXDECK_BOARD}/board.cmake")
  message(FATAL_ERROR
    "Unsupported VMXDECK_BOARD '${VMXDECK_BOARD}' "
    "(missing src/client/boards/${VMXDECK_BOARD}/board.cmake)")
endif()
include("${CMAKE_CURRENT_LIST_DIR}/src/client/boards/${VMXDECK_BOARD}/board.cmake")

# Embr next: its recipes set the firmware toolchain (stm32-cmake, pico-sdk,
# ESP-IDF, etc.) before the project is declared. Visual Studio generators hand
# off to an inner Ninja build instead (Embr's EmbrFirmwareVsBridge.cmake).
include("${CMAKE_CURRENT_LIST_DIR}/cmake/VmxDeckEmbr.cmake")

# Embr's options, from the deck's. The deck builds Embr Boot for its
# bootloader product, its firmware and its hosts' updater, and Embr Link for
# its hosts.
if(VMXDECK_TARGET STREQUAL "firmware")
  set(EMBR_TARGET "firmware" CACHE STRING "" FORCE)
  set(EMBR_HAL_BACKEND "${VMXDECK_BOARD_HAL_BACKEND}" CACHE STRING "HAL backend" FORCE)
  set(EMBR_OS_BACKEND "${VMXDECK_BOARD_OS_BACKEND}" CACHE STRING "OS backend" FORCE)
else()
  set(EMBR_TARGET "host" CACHE STRING "" FORCE)
endif()
if(VMXDECK_TARGET STREQUAL "web")
  set(EMBR_WITH_BOOT OFF CACHE BOOL "" FORCE)
else()
  set(EMBR_WITH_BOOT ${VMXDECK_BUILD_BOOTLOADER} CACHE BOOL "" FORCE)
endif()
# Embr Link: the hosts' TCP and serial byte streams, the secure channel and
# pairing (the web build gets only the channel).
if(VMXDECK_TARGET STREQUAL "host" OR VMXDECK_TARGET STREQUAL "web")
  set(EMBR_WITH_LINK ON CACHE BOOL "" FORCE)
else()
  set(EMBR_WITH_LINK OFF CACHE BOOL "" FORCE)
endif()
set(EMBR_BUILD_TESTS OFF CACHE BOOL "" FORCE)
if(DEFINED VMXDECK_BOARD_CONFIG_DIR AND NOT VMXDECK_BOARD_CONFIG_DIR STREQUAL "")
  if(VMXDECK_BOARD_OS_BACKEND STREQUAL "freertos" OR
     EXISTS "${VMXDECK_BOARD_CONFIG_DIR}/FreeRTOSConfig.h")
    set(EMBR_FREERTOS_CONFIG_DIR "${VMXDECK_BOARD_CONFIG_DIR}" CACHE PATH "" FORCE)
  endif()
  if(VMXDECK_BOARD_HAL_BACKEND MATCHES "^stm32")
    set(EMBR_STM32_HAL_CONF_DIR "${VMXDECK_BOARD_CONFIG_DIR}" CACHE PATH "" FORCE)
  endif()
endif()

if(VMXDECK_TARGET STREQUAL "firmware")
  if(CMAKE_GENERATOR MATCHES "Visual Studio")
    include(EmbrFirmwareVsBridge)
    embr_configure_firmware_vs_bridge(vmx-deck
      STAGE src/client/client.elf src/client/client.bin
      SOURCES "${CMAKE_SOURCE_DIR}/src/*.c" "${CMAKE_SOURCE_DIR}/src/*.h"
      FORWARD VMXDECK_
    )
    return()
  endif()

  include(EmbrFirmwareTarget)
  embr_configure_firmware_toolchain()
  set(_vmxdeck_languages ${_embr_languages_fw})

  # On Windows hosts the Arm binutils' ar/ranlib give their temporary files
  # names that parallel runs in one directory can share ("could not create
  # temporary file whilst writing archive"), so archive and link steps run
  # one at a time there. Compiles still run in parallel.
  if(CMAKE_HOST_WIN32)
    set_property(GLOBAL APPEND PROPERTY JOB_POOLS vmxdeck_archive=1)
    set(CMAKE_JOB_POOL_LINK vmxdeck_archive)
  endif()
elseif(VMXDECK_TARGET STREQUAL "web")
  include("${CMAKE_CURRENT_LIST_DIR}/cmake/VmxDeckWebTarget.cmake")
  vmxdeck_configure_web_toolchain()
else()
  set(_vmxdeck_languages C CXX)
endif()

# ==== Project =================================================================

project(
  vmx-deck
  VERSION 0.5.3
  LANGUAGES ${_vmxdeck_languages}
)

if(VMXDECK_TARGET STREQUAL "firmware")
  embr_configure_firmware_target_abi()
elseif(APPLE)
  # Objective-C++ sources (the macOS mixer backend) take the C++ flags, so
  # the sanitizer presets instrument them too.
  set(CMAKE_OBJCXX_FLAGS_INIT "${CMAKE_CXX_FLAGS}")
  enable_language(OBJC OBJCXX)
endif()

# Visual Studio builds a project's files one at a time unless told otherwise
# (Ninja already runs one compiler per file). /MP compiles them in parallel.
if(MSVC AND CMAKE_GENERATOR MATCHES "Visual Studio")
  string(APPEND CMAKE_C_FLAGS " /MP")
  string(APPEND CMAKE_CXX_FLAGS " /MP")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/cmake/VmxDeckWarnings.cmake")
if(VMXDECK_TARGET STREQUAL "firmware")
  include("${CMAKE_CURRENT_LIST_DIR}/cmake/VmxDeckFirmwareHelpers.cmake")
endif()

# ==== Subdirectories ==========================================================

add_subdirectory(src)

# The desktop apps: CMake builds the C++ they link, then drives their own
# toolchains (SwiftPM, dotnet). Their tests (Swift, C#) run under CTest.
if(VMXDECK_TARGET STREQUAL "host" AND VMXDECK_BUILD_APP_SDK)
  enable_testing()
  if(APPLE)
    add_subdirectory(apps/macos)
  elseif(WIN32)
    # The C++/CLI bridge needs the Visual Studio generator (Ninja cannot
    # build /clr:netcore assemblies).
    if(NOT CMAKE_GENERATOR MATCHES "Visual Studio")
      message(FATAL_ERROR "VMXDECK_BUILD_APP_SDK on Windows needs a Visual Studio generator")
    endif()
    add_subdirectory(apps/windows)
  endif()
endif()

if(VMXDECK_TARGET STREQUAL "host" AND VMXDECK_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
if(VMXDECK_TARGET STREQUAL "web" AND VMXDECK_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests/wasm)
endif()
