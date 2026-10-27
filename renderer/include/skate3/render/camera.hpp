#pragma once
#include "skate3/collision.hpp"
#include <array>

// Presentation-only camera math. Nothing here is player movement or physics.
//
// Coordinate contract (see docs/rendering/COORDINATES.md):
// - World space is the authored collision space, unchanged: no axis swap,
//   mirroring, recentering or unit scaling. Treated as right-handed, +Y up,
//   matching the Rust reference's presentation; TU3 handedness is unverified.
// - View space is right-handed, camera looking down -Z.
// - Clip space is Vulkan: +Y down, depth 0..1. The Y flip and reverse-Z
//   (near -> 1, infinity -> 0) live only in the projection matrix.
// - Matrices are column-major float[16], element (row r, column c) at [c*4+r],
//   matching GLSL's default layout. Points are column vectors: clip = P*V*p.
namespace skate3::render {

using Mat4 = std::array<float, 16>;

Vec3 operator+(Vec3, Vec3);
Vec3 operator-(Vec3, Vec3);
Vec3 operator*(Vec3, float);
float dot(Vec3, Vec3);
Vec3 cross(Vec3, Vec3);
float length(Vec3);
Vec3 normalize(Vec3);

Mat4 multiply(const Mat4& a, const Mat4& b);
std::array<float, 4> transform(const Mat4&, std::array<float, 4>);
Mat4 look_to_rh(Vec3 eye, Vec3 forward, Vec3 up);
// Reverse-Z, infinite far plane, Vulkan clip conventions. fov_y in radians.
Mat4 perspective_reverse_z(float fov_y, float aspect, float near_plane);

// Yaw uses the same convention the Rust reference uses for map heading:
// forward = (sin(yaw), 0, cos(yaw)), so yaw 0 looks down +Z. Whether this
// equals TU3's own heading convention is not established.
Vec3 heading_forward(float heading);

struct FreeFlyCamera {
    Vec3 position{};
    float yaw{}, pitch{};
    float roll{}; // radians about the view direction (standard rotation of the +Y up vector); 0 for every free/orbit camera
    float fov_y = 1.0471976f; // 60 degrees
    float near_plane = 0.05f;

    Vec3 forward() const;
    Vec3 right() const; // forward x up
    Mat4 view() const;
    Mat4 view_projection(float aspect) const;
    void rotate(float delta_yaw, float delta_pitch);
    // Local-axis move: x right, y world up, z forward. Units are authored units.
    void move_local(Vec3 delta);
    void look_at(Vec3 target);
};

// World-space ray through a framebuffer pixel (top-left origin), for debug picking.
struct Ray { Vec3 origin, direction; };
Ray pixel_ray(const FreeFlyCamera&, float pixel_x, float pixel_y, float width, float height);

} // namespace skate3::render
