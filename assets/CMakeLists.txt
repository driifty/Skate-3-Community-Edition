# Visual asset loading (renderer-owned). No dependency on skate3_core or Vulkan.
add_library(skate3_assets STATIC
  src/scoring_vault.cpp
  src/apt.cpp
  src/apt_localization.cpp
  src/apt_renderer.cpp
  src/apt_script.cpp
  src/crossbar_menu.cpp
  src/challenge_map.cpp
  src/mission_entry.cpp
  src/loading_screen.cpp
  src/trick_display.cpp
  src/hud_central.cpp
  src/end_challenge.cpp
  src/hud_timer.cpp
  src/welcome_setup.cpp
  src/freeskate_options.cpp
  src/phone_list.cpp
  src/retail_screen.cpp
  src/pause_submenus.cpp
  src/replay_editor.cpp
  src/create_skater.cpp
  src/cas_db.cpp
  src/cas_sources.cpp
  src/cas_part_geometry.cpp
  src/cas_part_material.cpp
  src/memcard_save.cpp
  src/stfs_package.cpp
  src/profile_save.cpp
  src/save_components.cpp
  src/save_cac.cpp
  src/save_cac_recipe.cpp
  src/save_indicator.cpp
  src/content_save.cpp
  src/save_hooks.cpp
  src/native_unlock_save.cpp
  src/native_challenge_status_save.cpp
  src/native_profile_data_save.cpp
  src/native_profile_settings_save.cpp
  src/spawn_skater.cpp
  src/rx2_ui_textures.cpp
  src/zlib_inflate.cpp
  src/skate_map.cpp
  src/object_dropper.cpp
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

# Read-only search of decoded BIG entries for a string (research diagnostic).
add_executable(skate3_big_grep tools/big_grep.cpp)
target_link_libraries(skate3_big_grep PRIVATE skate3_assets)
if(MSVC)
  target_compile_options(skate3_big_grep PRIVATE /W4 /WX /permissive-)
endif()

add_executable(skate3_attrib_class_layout tools/attrib_class_layout.cpp)
target_link_libraries(skate3_attrib_class_layout PRIVATE skate3_assets)

add_executable(skate3_rx2_texture_dump tools/rx2_texture_dump.cpp)
target_link_libraries(skate3_rx2_texture_dump PRIVATE skate3_assets)
if(MSVC)
  target_compile_options(skate3_rx2_texture_dump PRIVATE /W4 /WX /permissive-)
endif()

add_executable(skate3_world_frames tools/world_frames.cpp)
target_link_libraries(skate3_world_frames PRIVATE skate3_assets)
if(MSVC)
  target_compile_options(skate3_world_frames PRIVATE /W4 /WX /permissive-)
endif()

# ==== Create-A-Skater ==== parts read from createacharacter.big (cas_parts.hpp): geometry / morphs and materials / banks,
# checked against the old Python pipeline's outputs when the owned game data and those outputs are present.
set(_cas_game_data "${SKATE3_GAME_DATA_DIR}")
if(NOT _cas_game_data AND EXISTS "${CMAKE_SOURCE_DIR}/../skate 3 data/game/data/content/createacharacter.big")
  get_filename_component(_cas_game_data "${CMAKE_SOURCE_DIR}/../skate 3 data/game/data" ABSOLUTE)
endif()
foreach(cas_test cas_geometry_tests cas_material_tests)
  add_executable(skate3_${cas_test} tests/${cas_test}.cpp)
  target_link_libraries(skate3_${cas_test} PRIVATE skate3_assets)
  if(MSVC)
    target_compile_options(skate3_${cas_test} PRIVATE /W4 /WX /permissive-)
  endif()
  if(_cas_game_data)
    add_test(NAME ${cas_test} COMMAND skate3_${cas_test} "${_cas_game_data}" "${CMAKE_SOURCE_DIR}")
  endif()
endforeach()
# ==== Create-A-Skater / DLC ==== the DLC packs' part data (cas_sources.hpp) and the code-gated unlock policy; the packs as Xenia
# installs them (SKATE3_DLC_DIR, else the user's Xenia extraction beside the workspace)
set(SKATE3_DLC_DIR "" CACHE PATH "Folder of the Skate 3 DLC packs' .big files (Xenia content layout) for the CAS DLC test")
set(_cas_dlc_dir "${SKATE3_DLC_DIR}")
if(NOT _cas_dlc_dir AND EXISTS "${CMAKE_SOURCE_DIR}/../../xbox modding/Skate_3_DLC_(Xenia)/0000000000000000/454108E6/00000002")
  get_filename_component(_cas_dlc_dir "${CMAKE_SOURCE_DIR}/../../xbox modding/Skate_3_DLC_(Xenia)/0000000000000000/454108E6/00000002" ABSOLUTE)
endif()
add_executable(skate3_cas_dlc_tests tests/cas_dlc_tests.cpp)
target_link_libraries(skate3_cas_dlc_tests PRIVATE skate3_assets)
if(MSVC)
  target_compile_options(skate3_cas_dlc_tests PRIVATE /W4 /WX /permissive-)
endif()
if(_cas_game_data AND _cas_dlc_dir)
  add_test(NAME cas_dlc_tests COMMAND skate3_cas_dlc_tests "${_cas_game_data}" "${_cas_dlc_dir}" "${CMAKE_SOURCE_DIR}")
endif()

# ==== saves ==== SKATER.P round trips over the user's real saves (skipped when the folders are absent).
add_executable(skate3_memcard_save_tests tests/memcard_save_tests.cpp)
target_link_libraries(skate3_memcard_save_tests PRIVATE skate3_assets)
if(MSVC)
  target_compile_options(skate3_memcard_save_tests PRIVATE /W4 /WX /permissive-)
endif()
set(_save_samples "${CMAKE_SOURCE_DIR}/../../logos/THE NEW WEBSITE/saves" "${CMAKE_SOURCE_DIR}/../../xbox modding" "${CMAKE_SOURCE_DIR}/../../ps3 modding")
set(_save_sample_args)
foreach(_dir IN LISTS _save_samples)
  if(EXISTS "${_dir}")
    get_filename_component(_abs "${_dir}" ABSOLUTE)
    list(APPEND _save_sample_args "${_abs}")
  endif()
endforeach()
# the recipe rebuild check: the cumulative DLC cas_db (every part the samples use) when present, else the base game's
set(_cas_db_dlc "${CMAKE_SOURCE_DIR}/../skate 3 map file/work/skate3_dlc_backlotparkdlc/raw/data/content/recipe/createacharacter/cas_db_xfd1ca62f_015.xml")
set(_cas_db_base "${CMAKE_SOURCE_DIR}/private/customisation/source/data/content/recipe/createacharacter/cas_db_xfd1ca62f_000.xml")
if(EXISTS "${_cas_db_dlc}")
  get_filename_component(_cas_db "${_cas_db_dlc}" ABSOLUTE)
  list(PREPEND _save_sample_args --cas-db "${_cas_db}")
elseif(EXISTS "${_cas_db_base}")
  list(PREPEND _save_sample_args --cas-db "${_cas_db_base}")
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/private/menu/cas/parts.txt")
  list(PREPEND _save_sample_args --cas "${CMAKE_SOURCE_DIR}/private/menu/cas") # the Record mapping check (tools/cas/cas_export.py)
endif()
if(_save_sample_args)
  add_test(NAME memcard_save_tests COMMAND skate3_memcard_save_tests ${_save_sample_args})
endif()
