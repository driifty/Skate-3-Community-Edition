# Visual asset loading (renderer-owned). No dependency on skate3_core or Vulkan.
add_library(skate3_assets STATIC
  src/apt.cpp
  src/apt_localization.cpp
  src/apt_renderer.cpp
  src/apt_script.cpp
  src/crossbar_menu.cpp
  src/challenge_map.cpp
  src/mission_entry.cpp
  src/loading_screen.cpp
  src/trick_display.cpp
  src/welcome_setup.cpp
  src/freeskate_options.cpp
  src/phone_list.cpp
  src/retail_screen.cpp
  src/pause_submenus.cpp
  src/create_skater.cpp
  src/native_unlock_save.cpp
  src/native_challenge_status_save.cpp
  src/spawn_skater.cpp
  src/rx2_ui_textures.cpp
  src/zlib_inflate.cpp
  src/skate_map.cpp
  src/skater_model.cpp
  src/big_archive.cpp
  src/attrib_vlt.cpp
  src/xenos_shader.cpp
  src/game_data.cpp
  src/rx2_world.cpp
  src/world_frames.cpp)
target_include_directories(skate3_assets PUBLIC include ../renderer/include)
target_compile_features(skate3_assets PUBLIC cxx_std_20)
if(MSVC)
  target_compile_options(skate3_assets PRIVATE /W4 /WX /permissive-)
else()
  target_compile_options(skate3_assets PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

# Read-only inventory of materials/shaders/decals in a .skate package.
add_executable(skate3_skate_inspect tools/skate_inspect.cpp)
target_link_libraries(skate3_skate_inspect PRIVATE skate3_assets)
if(MSVC)
  target_compile_options(skate3_skate_inspect PRIVATE /W4 /WX /permissive-)
endif()

# Read-only inventory of the original shaders and material -> shader binding.
add_executable(skate3_shader_inspect tools/shader_inspect.cpp)
target_link_libraries(skate3_shader_inspect PRIVATE skate3_assets)
if(MSVC)
  target_compile_options(skate3_shader_inspect PRIVATE /W4 /WX /permissive-)
endif()

# Read-only inventory of a district's world RX2s (cells, meshes, vertex declarations, material params).
add_executable(skate3_rx2_inspect tools/rx2_inspect.cpp)
target_link_libraries(skate3_rx2_inspect PRIVATE skate3_assets)
if(MSVC)
  target_compile_options(skate3_rx2_inspect PRIVATE /W4 /WX /permissive-)
endif()

# Read-only inventory of extracted character-creator RX2 arenas.
add_executable(skate3_cas_inspect tools/cas_inspect.cpp)
target_link_libraries(skate3_cas_inspect PRIVATE skate3_assets)
if(MSVC)
  target_compile_options(skate3_cas_inspect PRIVATE /W4 /WX /permissive-)
endif()

# Extract one named asset from an owned EA BIG archive for local development.
add_executable(skate3_big_extract tools/big_extract.cpp)
target_link_libraries(skate3_big_extract PRIVATE skate3_assets)
if(MSVC)
  target_compile_options(skate3_big_extract PRIVATE /W4 /WX /permissive-)
endif()

add_executable(skate3_world_frames tools/world_frames.cpp)
target_link_libraries(skate3_world_frames PRIVATE skate3_assets)
if(MSVC)
  target_compile_options(skate3_world_frames PRIVATE /W4 /WX /permissive-)
endif()
