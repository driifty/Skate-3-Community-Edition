# Vendored ReXGlue/Xenia Xenos microcode -> SPIR-V shader translator (BSD-3, see
# LICENSE and NOTICE.md). Standalone: no skate3_core, so none of its /WX or
# /fp:strict options apply; relaxed warnings are scoped to these targets only.
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../glslang_spirv_builder"
                 "${CMAKE_CURRENT_BINARY_DIR}/glslang_spirv_builder")

find_package(Vulkan 1.3 REQUIRED)

add_library(skate3_xenos_translator STATIC
  src/core/string_buffer.cpp
  src/graphics/xenos.cpp
  src/graphics/registers.cpp
  src/graphics/format/ucode.cpp
  src/graphics/pipeline/shader/shader.cpp
  src/graphics/pipeline/shader/spirv.cpp
  src/graphics/pipeline/shader/spirv_builder.cpp
  src/graphics/pipeline/shader/spirv_translator.cpp
  src/graphics/pipeline/shader/spirv_translator_alu.cpp
  src/graphics/pipeline/shader/spirv_translator_fetch.cpp
  src/graphics/pipeline/shader/spirv_translator_memexport.cpp
  src/graphics/pipeline/shader/spirv_translator_rb.cpp
  src/graphics/pipeline/shader/translator.cpp
  src/graphics/pipeline/shader/translator_disasm.cpp)
if(MSVC)
  target_sources(skate3_xenos_translator PRIVATE src/core/math_msvc.cpp)
else()
  target_sources(skate3_xenos_translator PRIVATE src/core/math_gcc.cpp)
endif()
# shim/ first only matters for headers that exist in both trees; none do today.
target_include_directories(skate3_xenos_translator SYSTEM PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/shim"
  "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(skate3_xenos_translator PUBLIC cxx_std_20)
target_link_libraries(skate3_xenos_translator PUBLIC skate3_glslang_spirv_builder Vulkan::Headers)
# ReXGlue is C++23; provide std::byteswap / std::unreachable for this C++20 build.
# PUBLIC because the vendored public headers (rex/types.h, rex/assert.h) need it too.
if(MSVC)
  target_compile_options(skate3_xenos_translator PUBLIC
    "/FI${CMAKE_CURRENT_SOURCE_DIR}/shim/skate3_cxx23_compat.h")
else()
  target_compile_options(skate3_xenos_translator PUBLIC
    -include "${CMAKE_CURRENT_SOURCE_DIR}/shim/skate3_cxx23_compat.h")
endif()
if(MSVC)
  # 4244/4267/4305: narrowing in upstream code; 4100: unused params; 4146: unary minus on unsigned.
  target_compile_options(skate3_xenos_translator PRIVATE
    /W3 /wd4244 /wd4267 /wd4305 /wd4100 /wd4146 /wd4996 /bigobj /utf-8 /Zc:__cplusplus)
  target_compile_definitions(skate3_xenos_translator PRIVATE
    _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(skate3_xenos_translator PRIVATE -w)
endif()
