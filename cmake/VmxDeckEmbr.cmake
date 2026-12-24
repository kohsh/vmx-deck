# Embr (https://github.com/kohsh/embr): the deck's firmware modules (codec,
# OS, HAL, drivers, the bare board), Embr Boot, Embr Link, digital-twin
# simulator/test libraries (sim_panel, boot_bench, sim_test_support), and the
# CMake recipes, Renode models, and Python tooling (including embr.workbench)
# they come with.
#
# Included before project(): Embr's source is fetched (populated, not yet
# added) so its toolchain recipes can run first; src/CMakeLists.txt adds it
# with add_subdirectory() once the deck's options have set Embr's.
#
# The source lives in .embr/src (ignored by git), shared by every build
# directory and by the Python tools that need Embr's Renode models
# (sim/embr_paths.py clones the pinned tag there when no build has).
#
# Working on both at once: set EMBR_SOURCE_DIR to a local Embr checkout (or
# pass -DFETCHCONTENT_SOURCE_DIR_EMBR=<path>); the builds and the Python
# tools then use it instead of the pinned tag.

include_guard(GLOBAL)
include(FetchContent)

# The Embr release the deck builds on. A plain variable, not a cache entry,
# so a new pin reaches build directories configured with an older one.
set(VMXDECK_EMBR_TAG "v2.6.2")

if(DEFINED ENV{EMBR_SOURCE_DIR} AND NOT FETCHCONTENT_SOURCE_DIR_EMBR)
  set(FETCHCONTENT_SOURCE_DIR_EMBR "$ENV{EMBR_SOURCE_DIR}")
endif()
# The Visual Studio firmware bridge's inner Ninja build shares this build's
# _deps: it takes the checkout fetched here rather than re-running a fetch
# whose sub-build was made with the other generator.
if(DEFINED VMXDECK_EMBR_INNER_SOURCE_DIR AND NOT FETCHCONTENT_SOURCE_DIR_EMBR
   AND NOT CMAKE_GENERATOR MATCHES "^Visual Studio")
  set(FETCHCONTENT_SOURCE_DIR_EMBR "${VMXDECK_EMBR_INNER_SOURCE_DIR}")
endif()

FetchContent_Declare(
  embr
  GIT_REPOSITORY https://github.com/kohsh/embr.git
  GIT_TAG        ${VMXDECK_EMBR_TAG}
  GIT_SHALLOW    TRUE
  SOURCE_DIR     "${CMAKE_CURRENT_LIST_DIR}/../.embr/src"
  # Populate only: src/CMakeLists.txt adds it after project().
  SOURCE_SUBDIR  do-not-add
)
FetchContent_MakeAvailable(embr)
if(CMAKE_GENERATOR MATCHES "^Visual Studio")
  set(VMXDECK_EMBR_INNER_SOURCE_DIR "${embr_SOURCE_DIR}" CACHE INTERNAL
    "Embr's checkout, for the Visual Studio firmware bridge's inner build")
endif()

list(APPEND CMAKE_MODULE_PATH "${embr_SOURCE_DIR}/cmake")
