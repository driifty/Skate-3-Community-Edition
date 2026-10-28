# Physics-owned live viewer for the free-deck lab. Built from the root project
# with -DSKATE3_BUILD_VIEWER=ON -DSKATE3_BUILD_DECK_VIEWER=ON (needs Vulkan SDK);
# consumes the renderer's DebugViewer through its public API only.
if(NOT TARGET skate3_debug_viewer)
  message(FATAL_ERROR "SKATE3_BUILD_DECK_VIEWER needs SKATE3_BUILD_VIEWER=ON (skate3_debug_viewer)")
endif()
add_executable(skate3_deck_viewer main.cpp)
target_link_libraries(skate3_deck_viewer PRIVATE skate3_debug_viewer skate3_core Xinput9_1_0)
target_compile_definitions(skate3_deck_viewer PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
add_executable(skate3_presentation_pose_tests presentation_pose_tests.cpp)
target_link_libraries(skate3_presentation_pose_tests PRIVATE skate3_debug_viewer skate3_core)
add_test(NAME presentation_pose_interpolation COMMAND skate3_presentation_pose_tests)

if(TARGET skate3_missions)
  target_link_libraries(skate3_deck_viewer PRIVATE skate3_missions)
  target_compile_definitions(skate3_deck_viewer PRIVATE SKATE3_HAS_MISSIONS=1)
endif()
