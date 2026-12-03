# The Community Edition mods (docs/MODDING.md): HUD Colours, Graphics Overhaul and Custom Logos, built into the game.
# Graphics Overhaul's street lamp lists (data/lamps/<District>.txt) are compiled in: cmake/embed_lamps.cmake writes them as a
# C++ source in the build folder whenever a list changes, so the exe carries them and needs no files beside it.
file(GLOB SKATE3_LAMP_LISTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/data/lamps/*.txt")
set(SKATE3_LAMP_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/generated/lamp_lists.cpp")
add_custom_command(
  OUTPUT "${SKATE3_LAMP_SOURCE}"
  COMMAND "${CMAKE_COMMAND}" "-DLAMP_DIR=${CMAKE_CURRENT_LIST_DIR}/data/lamps" "-DOUTPUT=${SKATE3_LAMP_SOURCE}"
          -P "${CMAKE_CURRENT_LIST_DIR}/cmake/embed_lamps.cmake"
  DEPENDS ${SKATE3_LAMP_LISTS} "${CMAKE_CURRENT_LIST_DIR}/cmake/embed_lamps.cmake"
  COMMENT "Street lamp lists -> lamp_lists.cpp"
  VERBATIM)

add_library(skate3_modding STATIC src/builtin_mods.cpp src/windows_media.cpp src/realistic_mod.cpp "${SKATE3_LAMP_SOURCE}")
# ${PROJECT_SOURCE_DIR}/include: the Realistic Mod's skate3/realistic_tuning.hpp (header only, shared with the physics)
target_include_directories(skate3_modding PUBLIC include "${PROJECT_SOURCE_DIR}/include" PRIVATE src)
target_link_libraries(skate3_modding PUBLIC skate3_assets PRIVATE skate3_render_scene)
if(WIN32)
  # Media Controls (src/windows_media.cpp): Windows.Media.Control through the Windows SDK's C++/WinRT headers; the WinRT runtime
  # (RoGetActivationFactory, HSTRINGs) is in combase, reached through runtimeobject.lib.
  target_link_libraries(skate3_modding PRIVATE runtimeobject)
endif()
target_compile_features(skate3_modding PUBLIC cxx_std_20)
if(MSVC)
  target_compile_options(skate3_modding PRIVATE /W4 /WX /permissive- /utf-8)
endif()
