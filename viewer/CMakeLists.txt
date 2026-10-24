# Standalone build for the diagnostic map/collision viewer.
#
#   cmake -S viewer -B build-viewer -G "Visual Studio 18 2026" -A x64
#   cmake --build build-viewer --config Release --parallel
#
# skate3_core is consumed as a target. When this directory is built on its own,
# the parent project is added once to provide it; when the root project later
# adds this directory, skate3_core already exists and is not added again.
cmake_minimum_required(VERSION 3.24)
project(skate3_viewer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

get_filename_component(SKATE3_REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
if(NOT TARGET skate3_core)
  add_subdirectory("${SKATE3_REPO_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/skate3_core")
endif()

add_subdirectory("${SKATE3_REPO_ROOT}/assets" "${CMAKE_CURRENT_BINARY_DIR}/assets")
add_subdirectory("${SKATE3_REPO_ROOT}/renderer" "${CMAKE_CURRENT_BINARY_DIR}/renderer")

# Console subsystem on purpose: load/pick diagnostics are printed to stdout.
add_executable(skate3_viewer src/main.cpp src/win32_window.cpp)
target_link_libraries(skate3_viewer PRIVATE skate3_renderer)
target_compile_definitions(skate3_viewer PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory("${SKATE3_REPO_ROOT}/tests/rendering" "${CMAKE_CURRENT_BINARY_DIR}/tests_rendering")
endif()
