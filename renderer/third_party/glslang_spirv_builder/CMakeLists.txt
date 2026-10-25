# glslang SPIR-V builder (spv::Builder) only, vendored from glslang f4f1d8a3 (the
# revision ReXGlue 7eb0faf pins as thirdparty/glslang). BSD-3 et al., see LICENSE.txt
# and NOTICE.md. No GLSL/HLSL front end, no SpvPostProcess (needs the glslang AST).
add_library(skate3_glslang_spirv_builder STATIC
  SPIRV/SpvBuilder.cpp
  SPIRV/InReadableOrder.cpp
  SPIRV/Logger.cpp)
target_include_directories(skate3_glslang_spirv_builder SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(skate3_glslang_spirv_builder PUBLIC cxx_std_20)
if(MSVC)
  target_compile_options(skate3_glslang_spirv_builder PRIVATE /W3 /wd4244 /wd4267 /wd4996 /bigobj /utf-8)
  target_compile_definitions(skate3_glslang_spirv_builder PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(skate3_glslang_spirv_builder PRIVATE -w)
endif()
