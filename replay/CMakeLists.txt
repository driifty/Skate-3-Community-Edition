# The Replay Editor and demo files (Community Edition; research/REPLAY_EDITOR.md "The replay folder", research/DEMO_FILES.md).
# Four pieces, each a library of its own, so that the editor can be rebuilt without touching the rest:
#   take/     skate3_replay_take     the keyframe model: ICELITE channels of keys over the take, hard cuts, the camera a key
#                                    describes. No game code. skate3_assets links it (the trick guide reads the retail takes).
#                                    Proper keyframing goes here.
#   capture/  skate3_replay_capture  the recording of the presentation, one sample per sim tick (the editor plays it, the
#                                    career's highlight reels show it, the living world rides along in it)
#   editor/   skate3_replay_editor   the retail Replay Editor screen (the movie, the pad) and its frame in a running game
#   demo/     skate3_replay_demo     demo files (.s3demo: the run's inputs, re-run to play / verify), the video writer
#                                    (Media Foundation / ffmpeg) and the export settings
# The game (tools/deck_viewer) and its pause host (viewer/examples/pause_menu_host.hpp) use them; online play does not (its
# replay frames are the Skate 2 Rust port's, online/).
if(NOT TARGET skate3_replay_take)
  include(take/take.cmake)
endif()

add_library(skate3_replay_capture INTERFACE)
target_include_directories(skate3_replay_capture INTERFACE capture/include)
target_link_libraries(skate3_replay_capture INTERFACE skate3_replay_take skate3_debug_viewer)

add_library(skate3_replay_editor STATIC editor/src/editor_screen.cpp editor/src/controller_cam.cpp)
target_include_directories(skate3_replay_editor PUBLIC editor/include)
target_link_libraries(skate3_replay_editor PUBLIC skate3_replay_capture skate3_assets)
target_compile_features(skate3_replay_editor PUBLIC cxx_std_20)
if(WIN32)
  # controller_cam.cpp: the controller cam's pictures (PNG) through WIC, its placeholders drawn with GDI+
  target_link_libraries(skate3_replay_editor PUBLIC windowscodecs ole32 gdiplus)
endif()

add_library(skate3_replay_demo STATIC demo/src/demo_file.cpp demo/src/video_writer.cpp)
target_include_directories(skate3_replay_demo PUBLIC demo/include)
target_link_libraries(skate3_replay_demo PUBLIC skate3_assets)
target_compile_features(skate3_replay_demo PUBLIC cxx_std_20)
if(WIN32)
  # demo_file.cpp: LZMS through Windows' Compression API (Cabinet.dll); video_writer.cpp: Media Foundation's sink writer
  target_link_libraries(skate3_replay_demo PUBLIC Cabinet mfplat mfreadwrite mfuuid ole32 oleaut32)
  set_source_files_properties(demo/src/video_writer.cpp PROPERTIES COMPILE_DEFINITIONS "UNICODE;_UNICODE;WIN32_LEAN_AND_MEAN;NOMINMAX")
endif()

if(MSVC)
  target_compile_options(skate3_replay_editor PRIVATE /W4 /WX /permissive-)
  target_compile_options(skate3_replay_demo PRIVATE /W4 /WX /permissive-)
endif()

if(BUILD_TESTING)
  # capture: the recorder's own clock across board resets, the packed actors
  add_executable(skate3_replay_recorder_tests tests/recorder_tests.cpp)
  target_link_libraries(skate3_replay_recorder_tests PRIVATE skate3_replay_capture)
  add_test(NAME replay_recorder_tests COMMAND skate3_replay_recorder_tests)
  # demo: a demo's inputs as text for people (View Inputs)
  add_executable(skate3_demo_inputs_tests tests/inputs_tests.cpp)
  target_link_libraries(skate3_demo_inputs_tests PRIVATE skate3_replay_demo)
  add_test(NAME demo_inputs_tests COMMAND skate3_demo_inputs_tests)
  # take: written as text and read back bit for bit (a headless render reads the editor's take)
  add_executable(skate3_replay_take_tests tests/take_tests.cpp)
  target_link_libraries(skate3_replay_take_tests PRIVATE skate3_replay_take)
  add_test(NAME replay_take_tests COMMAND skate3_replay_take_tests)
  # capture: the recorded frames of a clip as a track (the demo file's state data) and back
  add_executable(skate3_replay_track_tests tests/track_tests.cpp)
  target_link_libraries(skate3_replay_track_tests PRIVATE skate3_replay_capture)
  add_test(NAME replay_track_tests COMMAND skate3_replay_track_tests)
  # demo: the file format (what is written comes back bit for bit; cut and damaged files refused)
  add_executable(skate3_demo_file_tests tests/demo_file_tests.cpp)
  target_link_libraries(skate3_demo_file_tests PRIVATE skate3_replay_demo)
  add_test(NAME demo_file_tests COMMAND skate3_demo_file_tests)
  # demo: a short video by each encoder this PC has (Windows' own, the player's ffmpeg), sound included; a cancelled one leaves nothing
  add_executable(skate3_video_writer_tests tests/video_writer_tests.cpp)
  target_link_libraries(skate3_video_writer_tests PRIVATE skate3_replay_demo)
  add_test(NAME video_writer_tests COMMAND skate3_video_writer_tests)
  # demo: the export settings screen's rows and the video's file name
  add_executable(skate3_demo_render_settings_tests tests/render_settings_tests.cpp)
  target_link_libraries(skate3_demo_render_settings_tests PRIVATE skate3_replay_demo)
  add_test(NAME demo_render_settings_tests COMMAND skate3_demo_render_settings_tests)
  # editor: the controller cam's layout (GamePad Viewer's classic overlay) for a tick's inputs
  add_executable(skate3_controller_cam_tests tests/controller_cam_tests.cpp)
  target_link_libraries(skate3_controller_cam_tests PRIVATE skate3_replay_editor)
  add_test(NAME controller_cam_tests COMMAND skate3_controller_cam_tests)
  if(MSVC)
    foreach(_replay_test skate3_replay_take_tests skate3_demo_file_tests skate3_video_writer_tests skate3_demo_render_settings_tests skate3_controller_cam_tests)
      target_compile_options(${_replay_test} PRIVATE /W4 /WX /permissive-)
    endforeach()
  endif()
endif()
