#include "skate3/render/snapshot.hpp"
#include "skate3/render/camera.hpp"
#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace skate3::render {

std::string validate_snapshot(const TransformSnapshot& s) {
    if (s.conventions.handedness != Handedness::right)
        return "left-handed snapshots are not supported: provide transforms in the collision asset's right-handed space";
    if (!s.conventions.same_space_as_collision)
        return "snapshot is not in collision-asset space/units; convert at the physics boundary, not in the renderer";
    if (s.conventions.tick_rate_numerator != 0 && s.conventions.tick_rate_denominator == 0)
        return "tick rate denominator is zero";
    std::unordered_set<std::uint32_t> ids;
    for (const auto& b : s.bodies) {
        if (!ids.insert(b.stable_id).second) return "duplicate stable_id " + std::to_string(b.stable_id);
        for (float v : b.position)
            if (!std::isfinite(v)) return "non-finite position for body " + std::to_string(b.stable_id);
        for (float v : b.rotation)
            if (!std::isfinite(v)) return "non-finite rotation for body " + std::to_string(b.stable_id);
    }
    return {};
}

Basis quaternion_to_basis(const float q[4], QuaternionOrder order) {
    float x, y, z, w;
    if (order == QuaternionOrder::xyzw) x = q[0], y = q[1], z = q[2], w = q[3];
    else w = q[0], x = q[1], y = q[2], z = q[3];
    const float n = std::sqrt(x * x + y * y + z * z + w * w);
    if (!(n > 0.f)) return identity_basis;
    x /= n, y /= n, z /= n, w /= n;
    // Columns of the rotation matrix = images of the local X, Y, Z axes.
    return {Vec3{1.f - 2.f * (y * y + z * z), 2.f * (x * y + w * z), 2.f * (x * z - w * y)},
            Vec3{2.f * (x * y - w * z), 1.f - 2.f * (x * x + z * z), 2.f * (y * z + w * x)},
            Vec3{2.f * (x * z + w * y), 2.f * (y * z - w * x), 1.f - 2.f * (x * x + y * y)}};
}

void draw_body(DebugDraw& draw, const BodyTransform& body, const BodyShape& shape, QuaternionOrder order) {
    if (shape.kind == BodyShape::Kind::none) return;
    const Basis b = quaternion_to_basis(body.rotation, order);
    const Vec3 p{body.position[0], body.position[1], body.position[2]};
    std::uint32_t rgba = shape.rgba;
    if (body.flags & body_flags::sleeping) rgba = (rgba & 0xff000000u) | ((rgba >> 1) & 0x007f7f7fu);
    switch (shape.kind) {
    case BodyShape::Kind::none: return;
    case BodyShape::Kind::axes: break;
    case BodyShape::Kind::box: draw.box(p, shape.half_extents, b, rgba); break;
    case BodyShape::Kind::sphere: draw.sphere(p, shape.radius, rgba); break;
    case BodyShape::Kind::capsule:
        draw.capsule(p - b[1] * shape.half_height, p + b[1] * shape.half_height, shape.radius, rgba);
        break;
    }
    float size = 0.5f;
    if (shape.kind == BodyShape::Kind::box) size = std::max({shape.half_extents.x, shape.half_extents.y, shape.half_extents.z}) * 1.5f;
    else if (shape.kind != BodyShape::Kind::axes) size = shape.radius * 1.5f;
    draw.axes(p, b, size, DebugDepth::on_top);
}

} // namespace skate3::render
