# ==== Options & Cache Variables ===============================================

set(EMBR_BUILD_FUZZERS ${VMXDECK_BUILD_FUZZERS})

# ==== Dependencies (FetchContent / find_package) ==============================

include(EmbrFuzz)

# ==== Target Definition =======================================================

embr_add_fuzzer(df01_decode
  SOURCES df01_decode.cpp
  LIBS vmxdeck::wire_protocol
  CORPUS corpus/df01_decode
)

embr_add_fuzzer(df02_encode
  SOURCES df02_encode.cpp
  LIBS vmxdeck::wire_protocol
  CORPUS corpus/df02_encode
)

embr_add_fuzzer(df03_frames
  SOURCES df03_frames.cpp
  LIBS vmxdeck::wire_protocol
  CORPUS corpus/df03_frames
)

embr_add_fuzzer(df04_session_locked
  SOURCES df04_session_locked.cpp
  LIBS vmxdeck::server_core vmx::mock embr::link_pairing embr::link_transport
  CORPUS corpus/df04_session_locked
)

embr_add_fuzzer(df05_session_open
  SOURCES df05_session_open.cpp
  LIBS vmxdeck::server_core vmx::mock embr::link_pairing embr::link_transport
  CORPUS corpus/df05_session_open
)

embr_add_fuzzer(df06_bridge
  SOURCES df06_bridge.cpp
  LIBS vmxdeck::server_core vmx::mock
  CORPUS corpus/df06_bridge
)

embr_add_fuzzer(df07_origin
  SOURCES df07_origin.cpp
  LIBS vmxdeck::web_service
  CORPUS corpus/df07_origin
)

embr_add_fuzzer(df08_websocket
  SOURCES df08_websocket.cpp
  LIBS vmxdeck::web_service embr::link_transport
  CORPUS corpus/df08_websocket
)

embr_add_fuzzer(df09_client_host
  SOURCES df09_client_host.cpp
  LIBS vmxdeck::host_service vmx::mock vmxdeck::secure_identity embr::link_pairing embr::link_secure embr::link_transport
  CORPUS corpus/df09_client_host
)

embr_add_fuzzer(df10_client_proto
  SOURCES df10_client_proto.cpp
  LIBS vmxdeck::client_core
  CORPUS corpus/df10_client_proto
)

embr_add_fuzzer(df11_client_state
  SOURCES df11_client_state.cpp
  LIBS vmxdeck::client_core
  CORPUS corpus/df11_client_state
)

embr_add_fuzzer(df12_client_ui
  SOURCES df12_client_ui.cpp
  LIBS vmxdeck::client_core vmxdeck::board_spec
  CORPUS corpus/df12_client_ui
)

embr_add_fuzzer(df13_web_client
  SOURCES df13_web_client.cpp
  LIBS vmxdeck::web_client vmxdeck::secure_identity embr::link_pairing
  CORPUS corpus/df13_web_client
)

embr_add_fuzzer(df14_convergence
  SOURCES df14_convergence.cpp
  LIBS vmxdeck::server_core vmxdeck::client_core vmx::mock embr::link_transport
  CORPUS corpus/df14_convergence
)

if(TARGET vmxdeck_server_test_client_app)
  embr_add_fuzzer(df15_options
    SOURCES df15_options.cpp
    LIBS vmxdeck_server_app vmxdeck_server_test_client_app
    CORPUS corpus/df15_options
  )
endif()

embr_add_fuzzer(df16_links_boards
  SOURCES df16_links_boards.cpp
  LIBS vmxdeck::host_service
  CORPUS corpus/df16_links_boards
)

embr_add_fuzzer(df17_app_core
  SOURCES df17_app_core.cpp
  LIBS vmxdeck::app_core
  CORPUS corpus/df17_app_core
)

# ==== Include Directories & Link Libraries ====================================

if(VMXDECK_BUILD_FUZZERS)
  set(_df08_target df08_websocket)
  set(_df15_target df15_options)
else()
  set(_df08_target df08_websocket_replay)
  set(_df15_target df15_options_replay)
endif()

target_include_directories(${_df08_target}
  PRIVATE ${PROJECT_SOURCE_DIR}/src/web_service
)
target_link_libraries(${_df08_target}
  PRIVATE crow_headers
)

if(TARGET ${_df15_target})
  target_include_directories(${_df15_target}
    PRIVATE ${PROJECT_SOURCE_DIR}/src/server
    PRIVATE ${PROJECT_SOURCE_DIR}/src/server_test_client
  )
endif()
