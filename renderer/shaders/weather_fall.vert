#version 450
#extension GL_GOOGLE_include_directive : require
// ==== weather ==== falling rain / snow (HOST, research/modding/WEATHER.md): no vertex buffer; drop gl_InstanceIndex is a quad (6 vertices)
// at a hashed place in a box of world space wrapped round the camera, moving with the fall (and swaying, snow) on the weather's clock. A
// drop under a roof (the top-down occlusion map) is not drawn, and drops fade at the box's sides, near the camera and at its bottom.
#include "weather.glsl"
layout(location = 0) out vec2 v_quad;   // x across -1..1, y along 0..1
layout(location = 1) out float v_alpha;
layout(location = 2) flat out float v_snow;

float hash(uint n) {
    n = (n << 13u) ^ n;
    n = n * (n * n * 15731u + 789221u) + 1376312589u;
    return float(n & 0x7fffffffu) / 2147483647.0;
}
void main() {
    const vec2 corners[6] = vec2[](vec2(-1.0, 0.0), vec2(1.0, 0.0), vec2(1.0, 1.0), vec2(-1.0, 0.0), vec2(1.0, 1.0), vec2(-1.0, 1.0));
    const vec2 q = corners[gl_VertexIndex % 6];
    const uint drop = uint(gl_InstanceIndex);
    const bool snow = weather.params.y == 1.0;
    const float t = weather.params.x;
    const vec3 seed = vec3(hash(drop * 5u + 1u), hash(drop * 5u + 2u), hash(drop * 5u + 3u));
    const float own = hash(drop * 5u + 4u);
    const vec3 size = vec3(2.0 * weather.box.x, weather.box.y + weather.box.z, 2.0 * weather.box.x);
    const vec3 low = weather.camera.xyz - vec3(weather.box.x, weather.box.z, weather.box.x);
    const float speed = weather.wind.y * (snow ? 0.7 + 0.6 * own : 0.88 + 0.24 * own);
    const vec3 velocity = vec3(weather.wind.x, -speed, weather.wind.z);
    vec3 p = seed * size + velocity * t;
    if (snow) { // flakes sway as they fall
        const float phase = hash(drop * 5u + 5u) * 6.2831853;
        p.x += 0.4 * sin(t * (0.7 + 0.8 * seed.y) + phase);
        p.z += 0.4 * cos(t * (0.6 + 0.7 * seed.x) + phase * 1.3);
    }
    p = low + mod(p - low, size);
    float visible = 1.0;
    if (weather.occl.w != 0.0) {
        const vec2 uv = (p.xz - weather.occl.xy) * weather.occl.z;
        if (uv.x > 0.0 && uv.y > 0.0 && uv.x < 1.0 && uv.y < 1.0) {
            const float top = weather.occl_depth.x - textureLod(weather_occlusion, uv, 0.0).r * weather.occl_depth.y;
            // (snowflakes melt into the ground over their last 0.7 m, so they never sit as bright dots on the snow)
            visible = snow ? smoothstep(top + 0.02, top + 0.7, p.y) : smoothstep(top - 0.35, top + 0.05, p.y);
        }
    }
    const vec3 rel = p - weather.camera.xyz;
    visible *= 1.0 - smoothstep(0.7, 1.0, length(rel.xz) / weather.box.x);
    visible *= smoothstep(-weather.box.z, -weather.box.z + 3.0, rel.y) * (1.0 - smoothstep(weather.box.y - 3.0, weather.box.y, rel.y));
    const float distance = length(rel);
    visible *= smoothstep(0.6, 2.2, distance);
    // at least 0.9 px wide: thinner drops fade instead of flickering
    const float pixel = weather.camera.w * distance;
    float width = snow ? mix(0.011, 0.026, seed.z) : 0.005;
    float alpha = weather.light.a * visible * weather.params.w;
    if (width < 0.9 * pixel) { alpha *= width / (0.9 * pixel); width = 0.9 * pixel; }
    const vec3 to_eye = distance > 1e-3 ? -rel / distance : vec3(0.0, 0.0, 1.0);
    vec3 position;
    if (snow) {
        const vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), to_eye));
        const vec3 up = cross(to_eye, right);
        position = p + right * (q.x * width) + up * ((q.y * 2.0 - 1.0) * width);
    } else {
        // a streak along the fall: the drop's path over 30 ms (motion blur), plus its own length
        const vec3 axis = normalize(velocity);
        const float len = speed * 0.045 + 0.15;
        vec3 side = cross(axis, to_eye);
        side = dot(side, side) > 1e-6 ? normalize(side) : vec3(1.0, 0.0, 0.0);
        position = p - axis * (q.y * len) + side * (q.x * width);
    }
    gl_Position = alpha > 0.002 ? weather.view_projection * vec4(position, 1.0) : vec4(0.0, 0.0, -1.0, 1.0);
    v_quad = q;
    v_alpha = alpha;
    v_snow = snow ? 1.0 : 0.0;
}
