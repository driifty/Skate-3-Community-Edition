# ==== First Person Bhop ==== (research/modding/FIRST_PERSON_BHOP.md) the plugin DLL, its movement test and Bhop.sce.
#   ${CMAKE_BINARY_DIR}/Bhop.sce                        what the launcher installs (Import SCE)
#   <exe folder>/plugins/first-person-bhop               the same pack unzipped, which a dev run of the game reads
# mod/plugin.dll.sig: signed with the Community Edition release key when tools/sign_plugin.py finds it (local\release-signing, or the
# env SCE_RELEASE_SIGNING_KEY); without the key the pack is unsigned and the launcher refuses it (a dev run reads it all the same).
add_library(skate3_bhop_plugin SHARED src/bhop_plugin.cpp)
target_include_directories(skate3_bhop_plugin PRIVATE src "${CMAKE_SOURCE_DIR}/modding/include")
target_compile_features(skate3_bhop_plugin PRIVATE cxx_std_20)
# plugin.dll: its own static C runtime (a player's PC need not have the Visual C++ runtime), the same bytes from the same source
# (/Brepro: a rebuild does not break the signature)
set_target_properties(skate3_bhop_plugin PROPERTIES OUTPUT_NAME plugin PREFIX "" MSVC_RUNTIME_LIBRARY "MultiThreaded")
if(MSVC)
  target_compile_options(skate3_bhop_plugin PRIVATE /W4 /WX /permissive- /Brepro)
  target_link_options(skate3_bhop_plugin PRIVATE /Brepro /DEBUG:NONE)
endif()

if(BUILD_TESTING)
  add_executable(skate3_bhop_movement_tests tests/source_movement_tests.cpp)
  target_include_directories(skate3_bhop_movement_tests PRIVATE src)
  target_compile_features(skate3_bhop_movement_tests PRIVATE cxx_std_20)
  if(MSVC)
    target_compile_options(skate3_bhop_movement_tests PRIVATE /W4 /WX /permissive-)
  endif()
  add_test(NAME bhop_movement COMMAND skate3_bhop_movement_tests)
endif()

set(_bhop_pack "${CMAKE_BINARY_DIR}/bhop_pack")
set(_bhop_files "${CMAKE_CURRENT_SOURCE_DIR}/pack/info.json" "${CMAKE_CURRENT_SOURCE_DIR}/pack/thumb.png" "${CMAKE_CURRENT_SOURCE_DIR}/pack/README.txt")
set(_bhop_styles "${CMAKE_CURRENT_SOURCE_DIR}/pack/styles/hl2.cfg" "${CMAKE_CURRENT_SOURCE_DIR}/pack/styles/csgo.cfg"
                 "${CMAKE_CURRENT_SOURCE_DIR}/pack/styles/portal.cfg")
get_property(_bhop_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(_bhop_multi_config)
  set(_bhop_exe_dir "${CMAKE_BINARY_DIR}/tools/deck_viewer/$<CONFIG>")
else()
  set(_bhop_exe_dir "${CMAKE_BINARY_DIR}/tools/deck_viewer")
endif()
set(_bhop_sign "")
if(SKATE3_PYTHON)
  set(_bhop_sign COMMAND "${SKATE3_PYTHON}" "${CMAKE_SOURCE_DIR}/tools/sign_plugin.py" "${_bhop_pack}/mod/plugin.dll" --if-key)
endif()
file(MAKE_DIRECTORY "${_bhop_pack}")
add_custom_command(
  OUTPUT "${CMAKE_BINARY_DIR}/Bhop.sce"
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${_bhop_pack}/mod/styles"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${_bhop_files} "${_bhop_pack}"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${_bhop_styles} "${_bhop_pack}/mod/styles"
  COMMAND "${CMAKE_COMMAND}" -E copy "$<TARGET_FILE:skate3_bhop_plugin>" "${_bhop_pack}/mod/plugin.dll"
  COMMAND "${CMAKE_COMMAND}" -E rm -f "${_bhop_pack}/mod/plugin.dll.sig"
  ${_bhop_sign}
  COMMAND "${CMAKE_COMMAND}" -E rm -f "${CMAKE_BINARY_DIR}/Bhop.sce"
  COMMAND "${CMAKE_COMMAND}" -E tar cf "${CMAKE_BINARY_DIR}/Bhop.sce" --format=zip info.json thumb.png README.txt mod
  COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_bhop_exe_dir}/plugins/first-person-bhop"
  COMMAND "${CMAKE_COMMAND}" -E copy_directory "${_bhop_pack}" "${_bhop_exe_dir}/plugins/first-person-bhop"
  WORKING_DIRECTORY "${_bhop_pack}"
  DEPENDS skate3_bhop_plugin ${_bhop_files} ${_bhop_styles} "${CMAKE_SOURCE_DIR}/tools/sign_plugin.py"
  COMMENT "First Person Bhop -> Bhop.sce"
  VERBATIM)
add_custom_target(skate3_bhop_pack ALL DEPENDS "${CMAKE_BINARY_DIR}/Bhop.sce")
