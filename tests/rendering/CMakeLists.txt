# Headless renderer/asset tests: no GPU, window or Vulkan device required.
add_executable(skate3_rendering_tests rendering_tests.cpp)
target_link_libraries(skate3_rendering_tests PRIVATE skate3_render_scene)
target_compile_definitions(skate3_rendering_tests PRIVATE
  SKATE3_TEST_DATA="${SKATE3_REPO_ROOT}/tests/data/vertex-modes.rwcmset"
  SKATE3_PRIVATE_UNIVERSITY="${SKATE3_REPO_ROOT}/private/University.s3collision")
add_test(NAME rendering_scene COMMAND skate3_rendering_tests)

add_executable(skate3_asset_tests inflate_tests.cpp skate_map_tests.cpp asset_tests_main.cpp)
target_link_libraries(skate3_asset_tests PRIVATE skate3_assets)
target_compile_definitions(skate3_asset_tests PRIVATE
  SKATE3_PRIVATE_UNIVERSITY_SKATE="${SKATE3_REPO_ROOT}/private/University.skate")
if(MSVC)
  target_compile_options(skate3_asset_tests PRIVATE /W4 /WX /permissive-)
endif()
add_test(NAME asset_loading COMMAND skate3_asset_tests)
add_executable(skate3_visual_material_tests visual_material_tests.cpp)
target_link_libraries(skate3_visual_material_tests PRIVATE skate3_render_scene)
add_test(NAME visual_material_bindings COMMAND skate3_visual_material_tests)
add_executable(skate3_query_debug_tests query_debug_tests.cpp)
target_link_libraries(skate3_query_debug_tests PRIVATE skate3_render_scene)
add_test(NAME query_debug_replay COMMAND skate3_query_debug_tests "${SKATE3_REPO_ROOT}/private/wq-msvc-2026-10-25-uni-input.bin")
