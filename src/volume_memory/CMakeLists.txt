# Targets:
# - vmxdeck_volume_memory (`vmxdeck::volume_memory`): AppVolumeMemory, which
#   remembers each app's volume (AppVolumeStore, a small text file, keyed by
#   appVolumeKey()) and restores it when the app's session appears again.
#   It watches the shared mixer with its own LocalMixerObserver.

# ==== Sources =================================================================

set(vmxdeck_volume_memory_sources
  AppVolumeKey.cpp
  AppVolumeMemory.cpp
  AppVolumeStore.cpp
  include/vmxdeck/volume_memory/AppVolumeKey.h
  include/vmxdeck/volume_memory/AppVolumeMemory.h
  include/vmxdeck/volume_memory/AppVolumeStore.h
)

# ==== Target Definition =======================================================

add_library(vmxdeck_volume_memory STATIC ${vmxdeck_volume_memory_sources})
add_library(vmxdeck::volume_memory ALIAS vmxdeck_volume_memory)

# ==== Include Directories =====================================================

target_include_directories(vmxdeck_volume_memory
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# ==== Link Libraries ==========================================================

target_link_libraries(vmxdeck_volume_memory
  PUBLIC vmxdeck::local_mixer vmxdeck::mixer_host
)

# ==== Compile Features & Options ==============================================

target_compile_features(vmxdeck_volume_memory PUBLIC cxx_std_20)
vmxdeck_enable_strict_cxx_warnings(vmxdeck_volume_memory)
