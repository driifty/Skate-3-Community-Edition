# Renderer-owned targets. Dependencies and flags stay scoped to these targets;
# skate3_core's strict floating-point/warning options are inherited unchanged.
find_package(Vulkan 1.3 REQUIRED COMPONENTS glslc)

# CPU-side scene preparation: camera, collision vertex packing, gizmos, PNG.
# No GPU/Vulkan dependency so it can be unit tested headless.
add_library(skate3_render_scene STATIC
  src/camera.cpp
  src/collision_mesh.cpp
  src/gizmos.cpp
  src/png_writer.cpp
  src/render_resolution.cpp
  src/visual_map.cpp
  src/debug_draw.cpp
  src/snapshot.cpp
  src/shadows.cpp
  src/visibility.cpp)
target_include_directories(skate3_render_scene PUBLIC include)
target_link_libraries(skate3_render_scene PUBLIC skate3_core skate3_assets)

set(SKATE3_SHADER_SOURCES
  shaders/collision.vert shaders/collision.frag
  shaders/lines.vert shaders/lines.frag
  shaders/map.vert
  shaders/shadow_caster.vert shaders/shadow_quad.vert shaders/shadow_alias.frag shaders/shadow_post.frag
  shaders/ui.vert shaders/ui.frag
  shaders/ribbon.vert shaders/ribbon.frag shaders/ribbon_spline.frag shaders/ribbon_mark.frag shaders/ribbon_spline.vert shaders/particle.frag
  shaders/font_label.vert shaders/font_label.frag
  shaders/blur.vert shaders/blur.frag shaders/bloom.frag shaders/present.frag
  shaders/park_mask.frag shaders/park_edge.frag shaders/blur_masked.frag shaders/fisheye.frag
  shaders/park_postfx.frag shaders/park_char_mark.frag
  shaders/shadow_caster_alpha.vert shaders/shadow_caster_alpha.frag)
set(SKATE3_SHADER_OUT "${CMAKE_CURRENT_BINARY_DIR}/shaders")
set(SKATE3_SHADER_HEADERS)
set(SKATE3_NATIVE_CHARACTER_INC "${CMAKE_CURRENT_SOURCE_DIR}/../src/generated/character_native.glsl")
set(SKATE3_NATIVE_CHARACTER_FLAGS)
if(EXISTS "${SKATE3_NATIVE_CHARACTER_INC}")
  list(APPEND SKATE3_NATIVE_CHARACTER_FLAGS -DSKATE3_NATIVE_CHARACTER=1 -I "${CMAKE_CURRENT_SOURCE_DIR}/../src/generated")
  set(SKATE3_NATIVE_CHARACTER_DEPENDENCY "${SKATE3_NATIVE_CHARACTER_INC}")
else()
  message(STATUS "Native character equations unavailable: generate private character_native.glsl with tools/generate_character_shader.py")
endif()
# Translated TU3 shadow blur/convert programs (tools/generate_shadow_shader.py, private).
set(SKATE3_NATIVE_SHADOW_INC "${CMAKE_CURRENT_SOURCE_DIR}/../src/generated/shadow_native.glsl")
if(EXISTS "${SKATE3_NATIVE_SHADOW_INC}")
  list(APPEND SKATE3_NATIVE_CHARACTER_FLAGS -DSKATE3_NATIVE_SHADOW=1 -I "${CMAKE_CURRENT_SOURCE_DIR}/../src/generated")
  list(APPEND SKATE3_NATIVE_CHARACTER_DEPENDENCY "${SKATE3_NATIVE_SHADOW_INC}")
else()
  message(STATUS "Native shadow blur unavailable: generate private shadow_native.glsl with tools/generate_shadow_shader.py")
endif()
set(SKATE3_NATIVE_WORLD_INC "${CMAKE_CURRENT_SOURCE_DIR}/../src/generated/world_native.glsl")
if(EXISTS "${SKATE3_NATIVE_WORLD_INC}")
  list(APPEND SKATE3_NATIVE_CHARACTER_FLAGS -DSKATE3_NATIVE_WORLD=1 -I "${CMAKE_CURRENT_SOURCE_DIR}/../src/generated")
  list(APPEND SKATE3_NATIVE_CHARACTER_DEPENDENCY "${SKATE3_NATIVE_WORLD_INC}")
else()
  message(STATUS "Native world equations unavailable: generate private world_native.glsl with tools/generate_world_shader.py")
endif()
foreach(shader IN LISTS SKATE3_SHADER_SOURCES)
  get_filename_component(name "${shader}" NAME)
  set(out "${SKATE3_SHADER_OUT}/${name}.spv.inc")
  add_custom_command(
    OUTPUT "${out}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${SKATE3_SHADER_OUT}"
    COMMAND Vulkan::glslc --target-env=vulkan1.3 -O -Werror -mfmt=c ${SKATE3_NATIVE_CHARACTER_FLAGS}
            "${CMAKE_CURRENT_SOURCE_DIR}/${shader}" -o "${out}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${shader}" ${SKATE3_NATIVE_CHARACTER_DEPENDENCY}
    COMMENT "glslc ${name}"
    VERBATIM)
  list(APPEND SKATE3_SHADER_HEADERS "${out}")
endforeach()
# Map shader variants (docs/rendering/WORLD_MATERIALS.md "Map shader variants"): map.frag is built twice, `world` with only the
# translated world programs (the district, merged skate.Park objects, dropper props) and `character` with only the character programs
# (skater, board, living-world actors, hair); map_world.vert is map.vert without the character fog output for the world pipelines.
# Each map pipeline compiles the variant its draws need: one shader with both program sets made a cold driver compile take minutes.
set(SKATE3_MAP_world_FLAGS -DSKATE3_MAP_SPLIT=1)
set(SKATE3_MAP_world_DEPENDENCY)
if(EXISTS "${SKATE3_NATIVE_WORLD_INC}")
  list(APPEND SKATE3_MAP_world_FLAGS -DSKATE3_NATIVE_WORLD=1 -I "${CMAKE_CURRENT_SOURCE_DIR}/../src/generated")
  list(APPEND SKATE3_MAP_world_DEPENDENCY "${SKATE3_NATIVE_WORLD_INC}")
endif()
set(SKATE3_MAP_character_FLAGS -DSKATE3_MAP_SPLIT=1)
set(SKATE3_MAP_character_DEPENDENCY)
if(EXISTS "${SKATE3_NATIVE_CHARACTER_INC}")
  list(APPEND SKATE3_MAP_character_FLAGS -DSKATE3_NATIVE_CHARACTER=1 -I "${CMAKE_CURRENT_SOURCE_DIR}/../src/generated")
  list(APPEND SKATE3_MAP_character_DEPENDENCY "${SKATE3_NATIVE_CHARACTER_INC}")
endif()
foreach(variant_shader IN ITEMS world:map.frag character:map.frag world:map.vert)
  string(REPLACE ":" ";" variant_shader "${variant_shader}")
  list(GET variant_shader 0 variant)
  list(GET variant_shader 1 shader)
  string(REPLACE "map." "map_${variant}." name "${shader}")
  set(out "${SKATE3_SHADER_OUT}/${name}.spv.inc")
  add_custom_command(
    OUTPUT "${out}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${SKATE3_SHADER_OUT}"
    COMMAND Vulkan::glslc --target-env=vulkan1.3 -O -Werror -mfmt=c ${SKATE3_MAP_${variant}_FLAGS}
            "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${shader}" -o "${out}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${shader}" ${SKATE3_MAP_${variant}_DEPENDENCY}
    COMMENT "glslc ${shader} (${variant} variant)"
    VERBATIM)
  list(APPEND SKATE3_SHADER_HEADERS "${out}")
endforeach()
add_custom_target(skate3_renderer_shaders DEPENDS ${SKATE3_SHADER_HEADERS})

add_library(skate3_renderer STATIC src/vk_renderer.cpp)
if(EXISTS "${SKATE3_NATIVE_CHARACTER_INC}")
  target_compile_definitions(skate3_renderer PUBLIC SKATE3_HAS_NATIVE_CHARACTER=1)
else()
  target_compile_definitions(skate3_renderer PUBLIC SKATE3_HAS_NATIVE_CHARACTER=0)
endif()
if(EXISTS "${SKATE3_NATIVE_SHADOW_INC}")
  target_compile_definitions(skate3_renderer PUBLIC SKATE3_HAS_NATIVE_SHADOW=1)
else()
  target_compile_definitions(skate3_renderer PUBLIC SKATE3_HAS_NATIVE_SHADOW=0)
endif()
if(EXISTS "${SKATE3_NATIVE_WORLD_INC}")
  target_compile_definitions(skate3_renderer PUBLIC SKATE3_HAS_NATIVE_WORLD=1)
else()
  target_compile_definitions(skate3_renderer PUBLIC SKATE3_HAS_NATIVE_WORLD=0)
endif()
add_dependencies(skate3_renderer skate3_renderer_shaders)
target_include_directories(skate3_renderer PRIVATE "${SKATE3_SHADER_OUT}")
target_link_libraries(skate3_renderer PUBLIC skate3_render_scene Vulkan::Vulkan)
target_compile_definitions(skate3_renderer PRIVATE VK_USE_PLATFORM_WIN32_KHR WIN32_LEAN_AND_MEAN NOMINMAX)

# Vendored ReXGlue/Xenia Xenos -> SPIR-V shader translator (BSD-3) and the offline
# translation tool for the user's own shaders_final.big. Output never goes in the repo.
add_subdirectory(third_party/rexglue_shader)
add_executable(skate3_xenos_translate tools/xenos_translate.cpp)
target_link_libraries(skate3_xenos_translate PRIVATE skate3_assets skate3_xenos_translator)
get_filename_component(SKATE3_TRANSLATE_REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
target_compile_definitions(skate3_xenos_translate PRIVATE
  SKATE3_REPO_ROOT="${SKATE3_TRANSLATE_REPO_ROOT}")
if(MSVC)
  target_compile_options(skate3_xenos_translate PRIVATE /W4 /permissive- /utf-8)
endif()
