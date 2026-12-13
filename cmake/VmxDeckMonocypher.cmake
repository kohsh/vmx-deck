# vmxdeck_fetch_monocypher()
#   Fetches Monocypher (BSD-2-Clause or CC0) once and defines two static
#   libraries every toolchain can build:
#   - monocypher: X25519, XChaCha20-Poly1305, BLAKE2b, EdDSA (the core file)
#   - monocypher_ed25519: the optional SHA-512 and standard Ed25519
#     (RFC 8032), used to sign and check firmware images
#   SOURCE_SUBDIR keeps Monocypher's own makefile build out.
macro(vmxdeck_fetch_monocypher)
  include(FetchContent)
  FetchContent_Declare(
    monocypher
    GIT_REPOSITORY https://github.com/LoupVaillant/Monocypher.git
    GIT_TAG        4.0.2
    GIT_SHALLOW    TRUE
    SOURCE_SUBDIR  do-not-build
  )
  vmxdeck_make_third_party_available(monocypher)
  if(NOT TARGET monocypher)
    add_library(monocypher STATIC ${monocypher_SOURCE_DIR}/src/monocypher.c)
    target_include_directories(monocypher SYSTEM PUBLIC ${monocypher_SOURCE_DIR}/src)
    target_compile_features(monocypher PUBLIC c_std_99)
  endif()
  if(NOT TARGET monocypher_ed25519)
    add_library(monocypher_ed25519 STATIC ${monocypher_SOURCE_DIR}/src/optional/monocypher-ed25519.c)
    target_include_directories(monocypher_ed25519 SYSTEM PUBLIC ${monocypher_SOURCE_DIR}/src/optional)
    target_link_libraries(monocypher_ed25519 PUBLIC monocypher)
  endif()
endmacro()
