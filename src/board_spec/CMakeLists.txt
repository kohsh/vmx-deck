# `vmxdeck::board_spec`: header-only display geometry of the active board package.
#
# Toolchain-agnostic INTERFACE library, registered for both host and firmware
# builds. It exposes `<vmxdeck/board/spec.h>` (the deck's panel, the same on
# every board) and nothing else: no HAL, OS or driver headers, so host targets
# such as `client_front_panel_sim` can size themselves from the panel without
# depending on firmware code.

# ==== Target Definition =======================================================

add_library(vmxdeck_board_spec INTERFACE)
add_library(vmxdeck::board_spec ALIAS vmxdeck_board_spec)

# ==== Include Directories =====================================================

target_include_directories(vmxdeck_board_spec
  INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
