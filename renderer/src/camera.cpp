#include "skate3/render/camera.hpp"
#include <algorithm>
#include <cmath>

namespace skate3::render {

Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float length(Vec3 a) { return std::sqrt(dot(a, a)); }
Vec3 normalize(Vec3 a) {
    const float l = length(a);
    return l > 0.f ? a * (1.f / l) : Vec3{};
}

Mat4 multiply(const Mat4& a, const Mat4& b) {
    Mat4 r{};
    for (int c = 0; c < 4; ++c)
        for (int row = 0; row < 4; ++row) {
            float s = 0.f;
            for (int k = 0; k < 4; ++k) s += a[k * 4 + row] * b[c * 4 + k];
            r[c * 4 + row] = s;
        }
    return r;
}

std::array<float, 4> transform(const Mat4& m, std::array<float, 4> v) {
    std::array<float, 4> r{};
    for (int row = 0; row < 4; ++row)
        r[row] = m[row] * v[0] + m[4 + row] * v[1] + m[8 + row] * v[2] + m[12 + row] * v[3];
    return r;
}

Mat4 look_to_rh(Vec3 eye, Vec3 forward, Vec3 up) {
    const Vec3 f = normalize(forward);
    const Vec3 s = normalize(cross(f, up));
    const Vec3 u = cross(s, f);
    return {s.x, u.x, -f.x, 0.f,
            s.y, u.y, -f.y, 0.f,
            s.z, u.z, -f.z, 0.f,
            -dot(s, eye), -dot(u, eye), dot(f, eye), 1.f};
}

Mat4 perspective_reverse_z(float fov_y, float aspect, float near_plane) {
    const float f = 1.f / std::tan(fov_y * 0.5f);
    // clip.y = -f*y (Vulkan +Y down), clip.z = near, clip.w = -z_view,
    // so depth = near / -z_view: 1 at the near plane, -> 0 at infinity.
    return {f / aspect, 0.f, 0.f, 0.f,
            0.f, -f, 0.f, 0.f,
            0.f, 0.f, 0.f, -1.f,
            0.f, 0.f, near_plane, 0.f};
}

Vec3 heading_forward(float heading) { return {std::sin(heading), 0.f, std::cos(heading)}; }

Vec3 FreeFlyCamera::forward() const {
    const float cp = std::cos(pitch);
    return {std::sin(yaw) * cp, std::sin(pitch), std::cos(yaw) * cp};
}
Vec3 FreeFlyCamera::right() const { return normalize(cross(forward(), {0.f, 1.f, 0.f})); }
Mat4 FreeFlyCamera::view() const {
    const Vec3 f = forward();
    Vec3 up{0.f, 1.f, 0.f};
    if (roll != 0.f) { // Rodrigues: up' = up cos + (f x up) sin + f (f . up)(1 - cos)
        const float c = std::cos(roll), s = std::sin(roll);
        const Vec3 k = cross(f, up);
        const float d = dot(f, up) * (1.f - c);
        up = {up.x * c + k.x * s + f.x * d, up.y * c + k.y * s + f.y * d, up.z * c + k.z * s + f.z * d};
    }
    return look_to_rh(position, f, up);
}
Mat4 FreeFlyCamera::view_projection(float aspect) const {
    return multiply(perspective_reverse_z(fov_y, aspect, near_plane), view());
}
void FreeFlyCamera::rotate(float delta_yaw, float delta_pitch) {
    constexpr float limit = 1.5533430f; // 89 degrees, avoids the up-vector singularity
    yaw = std::remainder(yaw + delta_yaw, 6.28318531f);
    pitch = std::clamp(pitch + delta_pitch, -limit, limit);
}
void FreeFlyCamera::move_local(Vec3 delta) {
    position = position + right() * delta.x + Vec3{0.f, delta.y, 0.f} + forward() * delta.z;
}
void FreeFlyCamera::look_at(Vec3 target) {
    const Vec3 d = normalize(target - position);
    if (length(d) == 0.f) return;
    yaw = std::atan2(d.x, d.z);
    pitch = std::clamp(std::asin(std::clamp(d.y, -1.f, 1.f)), -1.5533430f, 1.5533430f);
}

Ray pixel_ray(const FreeFlyCamera& camera, float pixel_x, float pixel_y, float width, float height) {
    const float t = std::tan(camera.fov_y * 0.5f);
    const float aspect = width / height;
    const float ndc_x = (2.f * (pixel_x + 0.5f) / width) - 1.f;
    const float ndc_y = 1.f - (2.f * (pixel_y + 0.5f) / height); // up-positive
    const Vec3 f = camera.forward(), r = camera.right(), u = cross(r, f);
    return {camera.position, normalize(f + r * (ndc_x * t * aspect) + u * (ndc_y * t))};
}

} // namespace skate3::render
