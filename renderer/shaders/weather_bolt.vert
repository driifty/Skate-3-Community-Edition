#version 450
#extension GL_GOOGLE_include_directive : require
// ==== weather ==== the lightning bolt: quads round its segments, facing the camera (vk_renderer.cpp builds them from render/weather.hpp
// weather_bolt each frame it shows)
#include "weather.glsl"
layout(location = 0) in vec3 position;
layout(location = 1) in vec2 attributes; // x across -1..1, y the segment's brightness
layout(location = 0) out vec2 v_attributes;
void main() {
    gl_Position = weather.view_projection * vec4(position, 1.0);
    v_attributes = attributes;
}
