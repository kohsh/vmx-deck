# Targets:
# - vmxdeck_mixer_model (`vmxdeck::mixer_model`): MixerModel, the native app
#   UI's own observer of the shared mixer (MixerHost), with a UI-grade model
#   (full names, icons, float volumes) read through a pull API. The model types
#   (MixerModelTypes.h) are public; the state and the vmx adapters are private.

# ==== Dependencies (FetchContent / find_package) ==============================

# vmx is fetched with the shared host dependencies (cmake/VmxDeckHostDeps.cmake).

# ==== Sources =================================================================

set(vmxdeck_mixer_model_sources
  DeviceAdapter.cpp
  DeviceAdapter.h
  MixerModelConversions.h
  MixerModel.cpp
  MixerModelState.cpp
  MixerModelState.h
  MixerAdapter.cpp
  MixerAdapter.h
  SessionAdapter.cpp
  SessionAdapter.h
  include/vmxdeck/mixer_model/MixerModel.h
  include/vmxdeck/mixer_model/MixerModelTypes.h
)

# ==== Target Definition =======================================================

add_library(vmxdeck_mixer_model STATIC ${vmxdeck_mixer_model_sources})
add_library(vmxdeck::mixer_model ALIAS vmxdeck_mixer_model)

# ==== Include Directories =====================================================

target_include_directories(vmxdeck_mixer_model
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# ==== Link Libraries ==========================================================

target_link_libraries(vmxdeck_mixer_model
  PUBLIC vmxdeck::mixer_host
)

# ==== Compile Features & Options ==============================================

target_compile_features(vmxdeck_mixer_model PUBLIC cxx_std_20)
vmxdeck_enable_strict_cxx_warnings(vmxdeck_mixer_model)
