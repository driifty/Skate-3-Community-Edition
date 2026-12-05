#version 450
#extension GL_GOOGLE_include_directive : require
// ==== weather ==== a raindrop's streak (bright core, tapered ends) or a snowflake (a soft disc), in the drops' light
#include "weather.glsl"
layout(location = 0) in vec2 v_quad;
layout(location = 1) in float v_alpha;
layout(location = 2) flat in float v_snow;
layout(location = 0) out vec4 out_colour;
void main() {
    float a;
    if (v_snow > 0.5) {
        const float r = length(vec2(v_quad.x, v_quad.y * 2.0 - 1.0));
        a = 1.0 - smoothstep(0.3, 1.0, r);
    } else a = (1.0 - abs(v_quad.x)) * smoothstep(0.0, 0.3, v_quad.y) * (1.0 - smoothstep(0.6, 1.0, v_quad.y));
    a *= v_alpha;
    if (a < 1.0 / 512.0) discard;
    out_colour = vec4(weather.light.rgb, a);
}
