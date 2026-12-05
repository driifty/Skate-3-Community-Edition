#version 450
#extension GL_GOOGLE_include_directive : require
// ==== weather ==== the spray off the wheels on wet ground (HOST, research/modding/WEATHER.md "Splashes"): one drop an instance
// (render/weather.hpp WeatherSystem: where it is, how it moves, how far through its life, its size), a quad of 6 vertices stretched
// along its motion over 30 ms (motion blur) and facing the camera; it fades out over its life.
#include "weather.glsl"
layout(location = 0) in vec3 a_position;
layout(location = 1) in vec3 a_velocity;
layout(location = 2) in vec2 a_age_size; // x 0..1 of its life, y its size (m)
layout(location = 0) out vec2 v_quad;    // x across -1..1, y along 0..1
layout(location = 1) out float v_alpha;
void main() {
    const vec2 corners[6] = vec2[](vec2(-1.0, 0.0), vec2(1.0, 0.0), vec2(1.0, 1.0), vec2(-1.0, 0.0), vec2(1.0, 1.0), vec2(-1.0, 1.0));
    const vec2 q = corners[gl_VertexIndex % 6];
    const vec3 rel = a_position - weather.camera.xyz;
    const float distance = max(length(rel), 1e-3);
    const vec3 to_eye = -rel / distance;
    const float speed = length(a_velocity);
    const vec3 axis = speed > 1e-3 ? a_velocity / speed : vec3(0.0, 1.0, 0.0);
    const float len = speed * 0.03 + a_age_size.y;
    vec3 side = cross(axis, to_eye);
    side = dot(side, side) > 1e-6 ? normalize(side) : vec3(1.0, 0.0, 0.0);
    // at least 0.9 px wide: thinner drops fade instead of flickering
    const float pixel = weather.camera.w * distance;
    float width = 0.5 * a_age_size.y;
    float alpha = 0.7 * (1.0 - a_age_size.x * a_age_size.x) * smoothstep(0.3, 1.0, distance);
    // none under cover (a roof, a bridge, a tree: the top-down occlusion map, as the falling rain): the ground there is dry (user,
    // 2026-12-05: "why do i have water effects on my wheels when yk im under cover")
    if (weather.occl.w != 0.0) {
        const vec2 uv = (a_position.xz - weather.occl.xy) * weather.occl.z;
        if (uv.x > 0.0 && uv.y > 0.0 && uv.x < 1.0 && uv.y < 1.0) {
            const float top = weather.occl_depth.x - textureLod(weather_occlusion, uv, 0.0).r * weather.occl_depth.y;
            alpha *= 1.0 - smoothstep(a_position.y + 0.3, a_position.y + 0.5, top);
        }
    }
    if (width < 0.9 * pixel) { alpha *= width / (0.9 * pixel); width = 0.9 * pixel; }
    const vec3 position = a_position - axis * (q.y * len) + side * (q.x * width);
    gl_Position = alpha > 0.002 ? weather.view_projection * vec4(position, 1.0) : vec4(0.0, 0.0, -1.0, 1.0);
    v_quad = q;
    v_alpha = alpha;
}
