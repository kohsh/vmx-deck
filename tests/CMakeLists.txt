# ==== Dependencies (FetchContent / find_package) ==============================

include(FetchContent)
include(GoogleTest)

set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(BUILD_GMOCK ON CACHE BOOL "" FORCE)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_Declare(
  googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG        52eb8108c5bdec04579160ae17225d66034bd723 # v1.17.0
)
vmxdeck_make_third_party_available(googletest)

# ==== Sources =================================================================

set(vmxdeck_unit_test_sources
  unit/FrameTest.cpp
  unit/CodecTest.cpp
  unit/EndpointRecorder.h
  unit/MockWireClient.h
  unit/DesktopServiceTest.cpp
  unit/HostConfigTest.cpp
  unit/MixerModelTest.cpp
  unit/ServerSessionTest.cpp
  unit/ServerWireGoldenTest.cpp
  unit/VmxBridgeSharingTest.cpp
  unit/PortAccessTest.cpp
  unit/ServerOptionsTest.cpp
  unit/AppCoreTest.cpp
  unit/BoardCatalogTest.cpp
  unit/ClientCoreTest.cpp
  unit/ClientUiGoldenTest.cpp
  unit/ClientUiTest.cpp
  unit/CpuStatsTest.cpp
  unit/PerfStatsTest.cpp
  unit/WebAssetsTest.cpp
  unit/WebClientTest.cpp
  unit/WebListenerTest.cpp
  unit/WebOriginPolicyTest.cpp
  support/WebSocketTestClient.cpp
  support/WebSocketTestClient.h
)

if (VMXDECK_BUILD_SERVER_TEST_CLIENT)
  list(APPEND vmxdeck_unit_test_sources
    unit/ClientHostTest.cpp
    unit/ClientModelTest.cpp
    unit/InteractiveViewTest.cpp
    unit/TestClientOptionsTest.cpp
  )
  # Snapshot directory for InteractiveViewTest; silence MSVC CRT deprecation
  # for std::getenv("VMXDECK_UPDATE_SNAPSHOTS") without adding platform #ifs.
  set_source_files_properties(unit/InteractiveViewTest.cpp
    PROPERTIES
      COMPILE_DEFINITIONS "VMXDECK_SNAPSHOTS_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/unit/snapshots\""
  )
  if (MSVC)
    set_property(SOURCE unit/InteractiveViewTest.cpp APPEND
      PROPERTY COMPILE_DEFINITIONS _CRT_SECURE_NO_WARNINGS
    )
  endif()
endif()

if (VMXDECK_BUILD_CLIENT_FRONT_PANEL_SIM)
  list(APPEND vmxdeck_unit_test_sources unit/ClientFrontPanelSimTest.cpp)
endif()

if (WIN32)
  list(APPEND vmxdeck_unit_test_sources unit/ShutdownSignalTest_windows.cpp)
endif()

if (NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  list(APPEND vmxdeck_unit_test_sources unit/InstallCommandTest_other.cpp)
endif()

# ==== Target Definition =======================================================

add_executable(vmxdeck_unit_tests
  ${vmxdeck_unit_test_sources}
)

# ==== Include Directories =====================================================

# The app libraries keep their headers private next to their sources (see
# docs/topics/coding_style.md, "Public vs private headers"); tests reach them through
# these explicit paths. Order matters: both directories contain a LocalTime.h.
if (VMXDECK_BUILD_SERVER_TEST_CLIENT)
  target_include_directories(vmxdeck_unit_tests
    PRIVATE ${PROJECT_SOURCE_DIR}/src/server_test_client
  )
endif()

target_include_directories(vmxdeck_unit_tests
  PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/support
  PRIVATE ${PROJECT_SOURCE_DIR}/src/server
)

# ==== Link Libraries ==========================================================

# Most dependent first: then CMake puts each static library on the link line
# once (Apple's linker warns about repeats).
set(vmxdeck_unit_test_libraries
  vmxdeck::app_core
  vmxdeck_server_app
  vmxdeck::mixer_model
  vmxdeck::host_service
  vmxdeck::server_core
  vmx::mock
  vmxdeck::web_client
  vmxdeck::client_core
  vmxdeck::web_assets
  vmxdeck::web_service
)
if (VMXDECK_BUILD_SERVER_TEST_CLIENT)
  list(APPEND vmxdeck_unit_test_libraries
    vmxdeck_server_test_client_app
    vmxdeck::server_test_client
  )
endif()
# The panel brings Embr's firmware bench and the bootloader's update library,
# which needs the wire protocol: they go before it.
if (VMXDECK_BUILD_CLIENT_FRONT_PANEL_SIM)
  list(APPEND vmxdeck_unit_test_libraries
    vmxdeck::client_front_panel_sim
    embr::boot_bench
    embr::sim_panel
    embr::boot_update
    embr::boot_protocol
  )
endif()
list(APPEND vmxdeck_unit_test_libraries
  embr::link_secure
  embr::link_serial
  vmxdeck::secure_identity
  vmxdeck::wire_protocol
  asio_standalone
  embr::sim_test_support
)

target_link_libraries(vmxdeck_unit_tests
  PRIVATE ${vmxdeck_unit_test_libraries}
  PRIVATE GTest::gtest_main
  PRIVATE GTest::gmock
)

if (WIN32)
  target_link_libraries(vmxdeck_unit_tests PRIVATE ws2_32)
endif()

# ==== Compile Features & Options ==============================================

# BASIC: GoogleTest TEST() bodies are free functions without prior
# declarations.
target_compile_features(vmxdeck_unit_tests PRIVATE cxx_std_20)
vmxdeck_enable_strict_cxx_warnings(vmxdeck_unit_tests BASIC)

# ==== Tests / Install / Custom Commands =======================================

# A sanitizer build on a loaded CI runner can take longer than the default
# 5 s to list its tests.
gtest_discover_tests(vmxdeck_unit_tests
  DISCOVERY_TIMEOUT 60
  PROPERTIES
    LABELS "unit"
    TIMEOUT 30
)

# The front-panel simulator's drawing and event loop, without a display: its own
# program, so that only it needs SDL2 (on Windows, SDL2.dll beside it).
if (VMXDECK_BUILD_CLIENT_FRONT_PANEL_SIM)
  add_executable(vmxdeck_front_panel_tests
    support/PanelTestSupport.cpp
    support/PanelTestSupport.h
    unit/DeckPanelAppTest.cpp
    unit/DeckPanelRendererTest.cpp
  )
  target_include_directories(vmxdeck_front_panel_tests
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/support
  )
  target_compile_definitions(vmxdeck_front_panel_tests
    PRIVATE
      VMXDECK_SNAPSHOTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/unit/snapshots"
      $<$<CXX_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>
  )
  target_link_libraries(vmxdeck_front_panel_tests
    PRIVATE
      vmxdeck_client_front_panel_sim_app
      embr::sim_test_support
      GTest::gtest_main
      GTest::gmock
  )
  target_compile_features(vmxdeck_front_panel_tests PRIVATE cxx_std_20)
  vmxdeck_enable_strict_cxx_warnings(vmxdeck_front_panel_tests BASIC)

  # Before the tests are listed, which already runs the program.
  if (WIN32)
    add_custom_command(TARGET vmxdeck_front_panel_tests POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E
        $<IF:$<BOOL:$<TARGET_RUNTIME_DLLS:vmxdeck_front_panel_tests>>,copy_if_different,true>
        $<TARGET_RUNTIME_DLLS:vmxdeck_front_panel_tests>
        $<TARGET_FILE_DIR:vmxdeck_front_panel_tests>
      COMMAND_EXPAND_LISTS
      COMMENT "Copying runtime DLLs (SDL2.dll) next to vmxdeck_front_panel_tests"
    )
  endif()

  gtest_discover_tests(vmxdeck_front_panel_tests
    DISCOVERY_TIMEOUT 60
    PROPERTIES
      LABELS "unit"
      TIMEOUT 30
  )
endif()

# Two-process integration tests (server + server_test_client over TCP / PTY).
if (VMXDECK_BUILD_SERVER_TEST_CLIENT)
  find_package(Python3 COMPONENTS Interpreter)
  if (Python3_FOUND)
    add_test(
      NAME Integration.TwoProcessTcpLifecycle
      COMMAND ${Python3_EXECUTABLE}
              ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_tcp_lifecycle.py
              $<TARGET_FILE:server>
              $<TARGET_FILE:server_test_client>
    )
    set_tests_properties(Integration.TwoProcessTcpLifecycle PROPERTIES
      LABELS "integration"
      TIMEOUT 60
      RUN_SERIAL TRUE
    )

    # A real sound server, private and without a sound card, started by VMX's
    # script. Skipped (77) where it isn't installed.
    if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
      foreach (_sound_server IN ITEMS pipewire pulseaudio)
        add_test(
          NAME Integration.LinuxMixer.${_sound_server}
          COMMAND ${vmx_SOURCE_DIR}/tests/linux/sound_server.sh run
                  ${Python3_EXECUTABLE}
                  ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_linux_mixer.py
                  $<TARGET_FILE:server>
                  $<TARGET_FILE:server_test_client>
        )
        set_tests_properties(Integration.LinuxMixer.${_sound_server} PROPERTIES
          ENVIRONMENT "VMX_TEST_SERVER=${_sound_server};LC_ALL=C"
          LABELS "integration"
          SKIP_RETURN_CODE 77
          TIMEOUT 90
        )
      endforeach()

      add_test(
        NAME Integration.LinuxInstall
        COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_linux_install.py
                $<TARGET_FILE:server>
      )
      set_tests_properties(Integration.LinuxInstall PROPERTIES
        LABELS "integration"
        TIMEOUT 120
      )

      if (TARGET client_front_panel_sim)
        # Without a display it has to say so, not run unseen.
        add_test(
          NAME Integration.PanelNeedsADisplay
          COMMAND ${CMAKE_COMMAND} -E env --unset=DISPLAY
                  --unset=WAYLAND_DISPLAY --unset=SDL_VIDEODRIVER
                  $<TARGET_FILE:client_front_panel_sim> --port 9
        )
        set_tests_properties(Integration.PanelNeedsADisplay PROPERTIES
          PASS_REGULAR_EXPRESSION "No display to show the panel on"
          LABELS "integration"
          TIMEOUT 20
        )
      endif()
    endif()

    if (NOT WIN32)
      add_test(
        NAME Integration.TwoProcessSerialPty
        COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_serial_pty.py
                $<TARGET_FILE:server>
                $<TARGET_FILE:server_test_client>
      )
      set_tests_properties(Integration.TwoProcessSerialPty PROPERTIES
        LABELS "integration"
        TIMEOUT 60
        RUN_SERIAL TRUE
      )
    endif()
  endif()
endif()

# The release and firmware tooling's own tests (CHANGELOG.md upkeep, the
# full image and the one-time install, the bootloader's version check, the
# multi-board release packaging, the board table and the wiring diagrams' pins).
find_package(Python3 COMPONENTS Interpreter)
if (Python3_FOUND)
  add_test(
    NAME Tools.Changelog
    COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_changelog.py
  )
  set_tests_properties(Tools.Changelog PROPERTIES LABELS "unit" TIMEOUT 30)
  add_test(
    NAME Tools.FirmwareTools
    COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_firmware_tools.py
  )
  set_tests_properties(Tools.FirmwareTools PROPERTIES LABELS "unit" TIMEOUT 30)
  add_test(
    NAME Tools.BootloaderVersion
    COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_bootloader_version.py
  )
  set_tests_properties(Tools.BootloaderVersion PROPERTIES LABELS "unit" TIMEOUT 30)
  add_test(
    NAME Tools.ReleasePackage
    COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_release_package.py
  )
  # 8 s on an idle Mac: it packs whole releases, and a busy machine takes several times that.
  set_tests_properties(Tools.ReleasePackage PROPERTIES LABELS "unit" TIMEOUT 120)
  add_test(
    NAME Tools.Boards
    COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_boards.py
  )
  set_tests_properties(Tools.Boards PROPERTIES LABELS "unit" TIMEOUT 30)
  add_test(
    NAME Tools.CoverageReport
    COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_coverage_report.py
  )
  set_tests_properties(Tools.CoverageReport PROPERTIES LABELS "unit" TIMEOUT 30)
endif()

# The web mixer page against a real `server --web` (Node 22+ plays the
# browsers). Skipped (77) when the server was built without the web
# client's .wasm, i.e. the `web` preset was not built first.
find_program(VMXDECK_NODE_EXECUTABLE node)
if (VMXDECK_NODE_EXECUTABLE)
  add_test(
    NAME Integration.WebMixer
    COMMAND ${VMXDECK_NODE_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_web_mixer.mjs
            $<TARGET_FILE:server>
  )
  set_tests_properties(Integration.WebMixer PROPERTIES
    LABELS "integration"
    TIMEOUT 60
    RUN_SERIAL TRUE
    SKIP_RETURN_CODE 77
  )
endif()

# The USB bootloader set's own tests (tests/bootloader/).
if (VMXDECK_BUILD_BOOTLOADER)
  add_subdirectory(bootloader)
endif()

# Fuzz targets (libFuzzer in host-fuzz, corpus replay in normal host presets).
add_subdirectory(fuzz)
