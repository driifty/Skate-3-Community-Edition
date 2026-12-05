// ==== weather ==== the falling rain / snow and the lightning bolt (vk_renderer.cpp weather pipelines; research/modding/WEATHER.md).
// The frame's weather block (WeatherUniform in vk_renderer.cpp) and the top-down occlusion map (record_weather_occlusion).
layout(set = 0, binding = 0) uniform sampler2D weather_occlusion; // depth: 0 its top, 1 its top - range (the highest surface over each cell)
layout(set = 0, binding = 1, std140) uniform WeatherBlock {
    mat4 view_projection;
    vec4 camera;     // xyz the camera, w metres per pixel at 1 m
    vec4 params;     // x clock (s), y 1 snow / 2 rain, z drops drawn, w amount 0..1
    vec4 box;        // x half width of the box of drops round the camera (m), y its height above the camera, z below
    vec4 occl;       // the occlusion map: xy its origin X / Z, z 1 / its size (m), w 1 when drawn
    vec4 occl_depth; // x its top (y, m), y its depth range (m)
    vec4 light;      // rgb the drops' light (display space), a their opacity
    vec4 wind;       // x / z the wind (m/s), y the fall speed (m/s), w intensity 0..1
    vec4 bolt;       // rgb the bolt's colour, w its brightness
} weather;
