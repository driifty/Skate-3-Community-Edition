# Headless renderer/asset tests: no GPU, window or Vulkan device required.
add_executable(skate3_rendering_tests rendering_tests.cpp)
target_link_libraries(skate3_rendering_tests PRIVATE skate3_render_scene)
target_compile_definitions(skate3_rendering_tests PRIVATE
  SKATE3_TEST_DATA="${SKATE3_REPO_ROOT}/tests/data/vertex-modes.rwcmset"
  SKATE3_PRIVATE_UNIVERSITY="${SKATE3_REPO_ROOT}/private/University.s3collision")
add_test(NAME rendering_scene COMMAND skate3_rendering_tests)
