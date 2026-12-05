#version 450
#extension GL_GOOGLE_include_directive : require
// ==== weather ==== the bolt's light: a white-hot core and a blue-white glow round it, added to the picture (ONE / ONE)
#include "weather.glsl"
layout(location = 0) in vec2 v_attributes;
layout(location = 0) out vec4 out_colour;
void main() {
    const float x = v_attributes.x;
    const float core = exp(-x * x * 22.0);
    const float light = (core * 1.6 + exp(-x * x * 3.5) * 0.5) * v_attributes.y * weather.bolt.w;
    out_colour = vec4(mix(weather.bolt.rgb, vec3(1.0), core) * light, 0.0);
}
