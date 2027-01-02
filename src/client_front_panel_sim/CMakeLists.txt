# Targets:
# - vmxdeck_client_front_panel_sim_core (`vmxdeck::client_front_panel_sim`): SDL2-free
#   VMX Deck panel spec (board geometry, two-knob definitions, sidebar labels
#   and CLI validation) on Embr's embr::sim_panel and embr::boot_bench digital
#   twin drop-ins, always built on host so it is unit-tested on every preset.
# - vmxdeck_client_front_panel_sim_app: the SDL2 window, its event loop and the
#   drawing, apart from main() so that the tests run them without a display.
# - client_front_panel_sim: the desktop application, main() on that library.

# ==== Dependencies (FetchContent / find_package) ==============================

find_package(Threads REQUIRED)

# SDL2 for the interactive desktop application (the core library needs none).
# Reuse an existing system SDL2 installation when available; otherwise fetch
# SDL2 automatically via CMake FetchContent so client_front_panel_sim always
# builds on Linux, macOS, and Windows without manual dependency installation.
find_package(SDL2 QUIET)

if(NOT SDL2_FOUND)
  include(FetchContent)

  set(_vmxdeck_sdl2_version "2.32.10")
  set(_vmxdeck_fc_ts_args "")
  if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.24")
    set(_vmxdeck_fc_ts_args DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  endif()

  if(WIN32)
    message(STATUS "SDL2 not found locally; fetching prebuilt SDL2 ${_vmxdeck_sdl2_version} (VC) via FetchContent.")
    FetchContent_Declare(
      sdl2_prebuilt
      URL "https://github.com/libsdl-org/SDL/releases/download/release-${_vmxdeck_sdl2_version}/SDL2-devel-${_vmxdeck_sdl2_version}-VC.zip"
      ${_vmxdeck_fc_ts_args}
    )
    vmxdeck_make_third_party_available(sdl2_prebuilt)

    find_package(SDL2 REQUIRED CONFIG
      PATHS
        "${sdl2_prebuilt_SOURCE_DIR}/cmake"
        "${sdl2_prebuilt_SOURCE_DIR}"
      NO_DEFAULT_PATH
    )
  else()
    # Without these headers SDL2 builds all the same, but knows no display: the
    # panel would run without ever showing a window. X11 also covers Wayland
    # desktops, through XWayland.
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
      find_path(VMXDECK_X11_INCLUDE_DIR X11/Xlib.h)
      find_path(VMXDECK_XEXT_INCLUDE_DIR X11/extensions/Xext.h)
      if(NOT VMXDECK_X11_INCLUDE_DIR OR NOT VMXDECK_XEXT_INCLUDE_DIR)
        message(FATAL_ERROR
          "The front-panel simulator needs X11's headers to show a window. Install "
          "libx11-dev and libxext-dev (Debian, Ubuntu), libX11-devel and "
          "libXext-devel (Fedora) or libx11 and libxext (Arch), or configure with "
          "-DVMXDECK_BUILD_CLIENT_FRONT_PANEL_SIM=OFF to build without it.")
      endif()
    endif()

    message(STATUS "SDL2 not found locally; fetching and building static SDL2 ${_vmxdeck_sdl2_version} via FetchContent.")
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
    set(SDL2_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
    set(SDL_AUDIO OFF CACHE BOOL "" FORCE)
    set(SDL_HAPTIC OFF CACHE BOOL "" FORCE)
    set(SDL_JOYSTICK OFF CACHE BOOL "" FORCE)
    set(SDL_SENSOR OFF CACHE BOOL "" FORCE)
    set(SDL_DISKAUDIO OFF CACHE BOOL "" FORCE)
    set(SDL_DUMMYAUDIO OFF CACHE BOOL "" FORCE)
    set(SDL_HIDAPI OFF CACHE BOOL "" FORCE)
    set(SDL_VIRTUAL_JOYSTICK OFF CACHE BOOL "" FORCE)
    set(SDL_VULKAN OFF CACHE BOOL "" FORCE)
    set(SDL_OPENGLES OFF CACHE BOOL "" FORCE)
    set(SDL_DIRECTX OFF CACHE BOOL "" FORCE)
    # Its ccache block asks for CMake < 3.10, a deprecation warning (an error
    # with our presets).
    set(SDL_CCACHE OFF CACHE BOOL "" FORCE)

    FetchContent_Declare(
      sdl2
      URL "https://github.com/libsdl-org/SDL/releases/download/release-${_vmxdeck_sdl2_version}/SDL2-${_vmxdeck_sdl2_version}.tar.gz"
      ${_vmxdeck_fc_ts_args}
    )
    vmxdeck_make_third_party_available(sdl2)
    vmxdeck_silence_third_party_warnings(SDL2-static SDL2main)

    if(TARGET SDL2-static)
      get_target_property(_vmxdeck_sdl2_inc SDL2-static INTERFACE_INCLUDE_DIRECTORIES)
      if(_vmxdeck_sdl2_inc)
        set_target_properties(SDL2-static PROPERTIES
          INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${_vmxdeck_sdl2_inc}"
        )
      endif()
    endif()
  endif()
endif()

if(TARGET SDL2::SDL2)
  set(_vmxdeck_sdl2_target SDL2::SDL2)
elseif(TARGET SDL2::SDL2-static)
  set(_vmxdeck_sdl2_target SDL2::SDL2-static)
else()
  message(FATAL_ERROR "SDL2 target (SDL2::SDL2 or SDL2::SDL2-static) not available.")
endif()

# ==== Sources =================================================================

set(vmxdeck_client_front_panel_sim_core_sources
  DeckPanelSpec.cpp
  include/vmxdeck/client_front_panel_sim/DeckPanelSpec.h
)

set(vmxdeck_client_front_panel_sim_app_sources
  DeckPanelApp.cpp
  DeckPanelApp.h
  DeckPanelRenderer.cpp
  DeckPanelRenderer.h
  SdlDraw.cpp
  SdlDraw.h
)

# ==== Target Definition =======================================================

add_library(vmxdeck_client_front_panel_sim_core STATIC
  ${vmxdeck_client_front_panel_sim_core_sources}
)
add_library(vmxdeck::client_front_panel_sim ALIAS vmxdeck_client_front_panel_sim_core)

add_library(vmxdeck_client_front_panel_sim_app STATIC
  ${vmxdeck_client_front_panel_sim_app_sources}
)

add_executable(client_front_panel_sim
  main.cpp
)

# ==== Include Directories =====================================================

target_include_directories(vmxdeck_client_front_panel_sim_core
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# The app library's headers are private to this directory; the tests reach them
# through its include path.
target_include_directories(vmxdeck_client_front_panel_sim_app
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# ==== Link Libraries ==========================================================

target_link_libraries(vmxdeck_client_front_panel_sim_core
  PUBLIC
    vmxdeck::board_spec
    embr::sim_panel
    embr::boot_bench
  PRIVATE
    Threads::Threads
)

target_link_libraries(vmxdeck_client_front_panel_sim_app
  PUBLIC
    vmxdeck::client_front_panel_sim
    ${_vmxdeck_sdl2_target}
)

target_link_libraries(client_front_panel_sim
  PRIVATE
    vmxdeck_client_front_panel_sim_app
)

if(TARGET SDL2::SDL2main)
  target_link_libraries(client_front_panel_sim PRIVATE SDL2::SDL2main)
endif()

# ==== Compile Features & Options ==============================================

target_compile_features(vmxdeck_client_front_panel_sim_core PUBLIC cxx_std_20)
vmxdeck_enable_strict_cxx_warnings(vmxdeck_client_front_panel_sim_core)

target_compile_features(vmxdeck_client_front_panel_sim_app PUBLIC cxx_std_20)
vmxdeck_enable_strict_cxx_warnings(vmxdeck_client_front_panel_sim_app)

# BASIC: SDL's main() redefinition is a free function without a prior
# declaration.
target_compile_features(client_front_panel_sim PRIVATE cxx_std_20)
vmxdeck_enable_strict_cxx_warnings(client_front_panel_sim BASIC)

# ==== Tests / Install / Custom Commands =======================================

if(WIN32)
  add_custom_command(TARGET client_front_panel_sim POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E
      $<IF:$<BOOL:$<TARGET_RUNTIME_DLLS:client_front_panel_sim>>,copy_if_different,true>
      $<TARGET_RUNTIME_DLLS:client_front_panel_sim>
      $<TARGET_FILE_DIR:client_front_panel_sim>
    COMMAND_EXPAND_LISTS
    COMMENT "Copying runtime DLLs (SDL2.dll) next to client_front_panel_sim"
  )
endif()
