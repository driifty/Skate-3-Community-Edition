cmake_minimum_required(VERSION 3.20)

project(SCEPatchRuntime LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(SCEPatchRuntime SHARED
    src/dllmain.cpp
    src/logger.cpp
    src/logger.h
    src/patch_engine.cpp
    src/patch_engine.h
    src/patch_parser.cpp
    src/patch_parser.h
)

target_compile_definitions(SCEPatchRuntime PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_compile_options(SCEPatchRuntime PRIVATE /W4 /WX /permissive-)

set(RUNTIME_OUTPUT "${CMAKE_CURRENT_SOURCE_DIR}/../../assets/runtime")
set_target_properties(SCEPatchRuntime PROPERTIES
    OUTPUT_NAME "SCEPatchRuntime"
    RUNTIME_OUTPUT_DIRECTORY "${RUNTIME_OUTPUT}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${RUNTIME_OUTPUT}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${RUNTIME_OUTPUT}"
    LIBRARY_OUTPUT_DIRECTORY "${RUNTIME_OUTPUT}"
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib"
)

add_executable(patch_parser_tests
    tests/patch_parser_tests.cpp
    src/patch_parser.cpp
    src/patch_parser.h
)
target_include_directories(patch_parser_tests PRIVATE src)
target_compile_options(patch_parser_tests PRIVATE /W4 /WX /permissive-)

enable_testing()
add_test(NAME patch_parser_tests COMMAND patch_parser_tests)
