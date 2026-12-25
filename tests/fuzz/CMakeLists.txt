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

# ==== Include Directories & Link Libraries ====================================

if(VMXDECK_BUILD_FUZZERS)
  set(_df08_target df08_websocket)
else()
  set(_df08_target df08_websocket_replay)
endif()

target_include_directories(${_df08_target}
  PRIVATE ${PROJECT_SOURCE_DIR}/src/web_service
)
target_link_libraries(${_df08_target}
  PRIVATE crow_headers
)
