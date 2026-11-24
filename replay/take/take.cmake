# The take (replay/take): the Replay Editor's keyframe model, no game code. Included by replay/CMakeLists.txt and by
# assets/CMakeLists.txt (whichever comes first): skate3_assets links it, the trick guide reads the retail game's takes into it.
add_library(skate3_replay_take STATIC "${CMAKE_CURRENT_LIST_DIR}/src/take.cpp")
target_include_directories(skate3_replay_take PUBLIC "${CMAKE_CURRENT_LIST_DIR}/include")
target_compile_features(skate3_replay_take PUBLIC cxx_std_20)
if(MSVC)
  target_compile_options(skate3_replay_take PRIVATE /W4 /WX /permissive-)
else()
  target_compile_options(skate3_replay_take PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
