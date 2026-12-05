#version 450
#extension GL_GOOGLE_include_directive : require
// ==== weather ==== a drop of the wheels' spray: a soft streak (bright core, rounded ends) in the drops' light
#include "weather.glsl"
layout(location = 0) in vec2 v_quad;
layout(location = 1) in float v_alpha;
layout(location = 0) out vec4 out_colour;
void main() {
    float a = (1.0 - v_quad.x * v_quad.x) * smoothstep(0.0, 0.25, v_quad.y) * (1.0 - smoothstep(0.55, 1.0, v_quad.y));
    a *= v_alpha;
    if (a < 1.0 / 512.0) discard;
    out_colour = vec4(weather.light.rgb, a);
}
