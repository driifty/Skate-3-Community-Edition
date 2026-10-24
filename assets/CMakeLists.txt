# Visual asset loading (renderer-owned). No dependency on skate3_core or Vulkan.
add_library(skate3_assets STATIC
  src/zlib_inflate.cpp
  src/skate_map.cpp)
target_include_directories(skate3_assets PUBLIC include)
target_compile_features(skate3_assets PUBLIC cxx_std_20)
if(MSVC)
  target_compile_options(skate3_assets PRIVATE /W4 /WX /permissive-)
else()
  target_compile_options(skate3_assets PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
