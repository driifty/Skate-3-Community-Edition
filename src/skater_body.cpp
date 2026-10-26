#include "skate3/skater_body.hpp"
#include "feature_vmx.hpp"
#include <stdexcept>

namespace skate3::research {
namespace {
using namespace vmx;
// fsel: a >= 0 ? b : c (NaN selects c); bit-exact host compare.
std::uint32_t fsel(std::uint32_t a, std::uint32_t b, std::uint32_t c) { return f(a) >= 0.f ? b : c; }
// 82AE7A88..7AB8 / 82E0B0C4..B108: min chain with fcmpu+blt, then 1/min.
std::uint32_t spherical(const InertiaWords& w, QueryOps q) {
    auto m = f(w[0]) < f(w[1]) ? w[0] : w[1];
    m = f(m) < f(w[2]) ? m : w[2];
    return u(q.feature.scalar_divide(1.f, f(m)));
}
// 82AE7770 SetMass for a centred primitive: inverse mass, refined inverse
// principal inertia (vmulfp moments*mass, vrefp + two refinements) and
// spherical inertia; caps/drag (+40..+52) are untouched.
void set_mass(InertiaWords& w, const PrimitiveMoments& m, std::uint32_t mass, QueryOps q) {
    const Ops o{q.feature};
    if (f(mass) < f(0x00800000)) mass = m.volume;
    w[4] = u(q.feature.scalar_divide(1.f, f(mass)));
    for (unsigned i = 0; i < 3; ++i) w[i] = o.reciprocal2(o.mul(m.moments[i], mass));
    w[3] = 0;
    w[5] = spherical(w, q);
}
// 82E0B070 (type 1, divide inertia by factor) and 82E0B110 (type 2, spherical).
void adjust_inertia(InertiaWords& w, std::uint32_t kind, std::uint32_t factor, QueryOps q) {
    const Ops o{q.feature};
    if (kind == 1) {
        const auto r = o.reciprocal2(factor);
        for (unsigned i = 0; i < 4; ++i) w[i] = o.mul(r, w[i]);
        w[5] = spherical(w, q);
    } else if (kind == 2) {
        const auto r = u(q.feature.scalar_divide(1.f, q.feature.scalar.multiply(f(factor), 3.f)));
        const auto value = o.mul(r, o.add(o.add(w[0], w[1]), w[2]));
        w[0] = w[1] = w[2] = value; w[3] = 0;
        w[5] = spherical(w, q);
    }
}
InertiaWords slot_defaults() { // 82AE04C4..050C
    return {one, one, one, one, one, one, 0x7f7fffff, 0x7f7fffff, 0, 0};
}
}

PrimitiveMoments box_moments(const std::array<std::uint32_t, 3>& h, std::uint32_t r, QueryOps q) {
    const auto& s = q.feature.scalar;
    const auto mul = [&](std::uint32_t a, std::uint32_t b) { return u(s.multiply(f(a), f(b))); };
    const auto add = [&](std::uint32_t a, std::uint32_t b) { return u(s.add(f(a), f(b))); };
    const auto sub = [&](std::uint32_t a, std::uint32_t b) { return add(a, flip(b)); };
    const auto madd = [&](std::uint32_t a, std::uint32_t b, std::uint32_t c) { return u(s.fused_multiply_add(f(a), f(b), f(c))); };
    const auto max = [&](std::uint32_t a, std::uint32_t b) { return fsel(sub(a, b), a, b); };
    // 82AE6B88..6BF8: inner floor c = max((max(x,y,z)+r)*0.05, 1e-7) - r.
    const auto t = mul(add(max(h[0], max(h[1], h[2])), r), 0x3d4ccccd);
    const auto c = sub(max(t, 0x33d6bf95), r);
    const auto a = max(h[0], c), b = max(h[1], c), z = max(h[2], c);
    const auto ab = add(a, b), bz = add(b, z), az = add(a, z);
    const auto a2 = mul(a, a), b2 = mul(b, b), z2 = mul(z, z);
    const auto perimeter = add(add(madd(r, 0x3f2aaaab, a), b), z);
    const auto x_lane = add(madd(mul(bz, r), 0x40000000, z2), b2);
    const auto y_lane = add(madd(mul(az, r), 0x40000000, a2), z2);
    const auto z_lane = add(madd(mul(ab, r), 0x40000000, a2), b2);
    const auto r2 = mul(mul(r, r), 0x3f000000);
    const auto face = madd(bz, a, mul(b, z));
    const auto edge = mul(mul(perimeter, r), 0x40c90fdb);
    const auto volume = madd(madd(face, 0x41000000, edge), r, mul(mul(mul(a, b), z), 0x41000000));
    return {{madd(x_lane, 0x3eaaaaab, r2), madd(y_lane, 0x3eaaaaab, r2), madd(z_lane, 0x3eaaaaab, r2)}, volume};
}

SkaterBody build_skater_body(const SkaterProfile& p, QueryOps q) {
    if (!q.feature.scalar_divide || !q.feature.reciprocal_estimate) throw std::invalid_argument("Skater body needs division/reciprocal policy");
    if (p.bones.size() != 24) throw std::invalid_argument("Skater body needs 24 PHYS_TPOSE bones");
    const Ops o{q.feature};
    const auto& s = q.feature.scalar;
    const auto fmul = [&](std::uint32_t a, std::uint32_t b) { return u(s.multiply(f(a), f(b))); };
    const auto fdiv = [&](std::uint32_t a, std::uint32_t b) { return u(q.feature.scalar_divide(f(a), f(b))); };
    const auto skeleton = [&](unsigned offset) { return p.skeleton[offset / 4]; }; // physics_skeleton layout
    SkaterBody body;
    for (unsigned part = 0; part < 24; ++part) {
        auto& r = body.parts[part];
        const auto bone = p.bone_data(part);
        const auto& w = p.bones[part].words;
        const V size{w[8], w[9], w[10], w[11]}; // bone record +32 (82BE4B4C)
        PrimitiveMoments moments;
        if (part == 0) { // 82BE4D2C: board-root capsule; only part 0 aliases the root bone record
            r.shape = SkaterShape::capsule;
            r.radius = skeleton(152); r.half_length = skeleton(156);
            r.base_mass = 0x3a83126f; // 82063A48
            r.volume = 0;
            r.volume_flag_cleared = true;
            moments = sphere_capsule_moments(r.radius, r.half_length, true, q);
        } else {
            const auto type = bone[3], scalar = bone[4];
            const auto volume = o.mul(o.mul(size[0], size[1]), size[2]); // vmulfp (x*y)*z
            if (type == 0) { // 82BE4C80: box
                r.shape = SkaterShape::box;
                const auto k = fmul(scalar, half);
                r.half_extents = {o.mul(size[0], k), o.mul(size[1], k), o.mul(size[2], k)};
                moments = box_moments(r.half_extents, 0, q);
            } else if (type == 1) { // 82BE4BE4: sphere
                r.shape = SkaterShape::sphere;
                const auto x = o.mul(size[0], half), y = o.mul(size[1], half);
                r.radius = fmul(fsel(u(s.add(f(x), f(flip(y)))), x, y), scalar);
                moments = sphere_capsule_moments(r.radius, 0, false, q);
            } else if (type == 2) { // 82BE4B04: capsule
                r.shape = SkaterShape::capsule;
                const auto base_radius = fmul(fmul(size[0], p.capsule_radius_scalar), half);
                r.radius = fmul(scalar, base_radius);
                const auto length = o.sub(o.mul(half, size[2]), base_radius);
                r.half_length = fmul(fmul(fsel(flip(length), 0, length), skeleton(220)), scalar);
                moments = sphere_capsule_moments(r.radius, r.half_length, true, q);
            } else throw std::invalid_argument("Unresolved skeleton volume type (82BE4B00 creates no shape)");
            r.volume = volume;
            r.base_mass = fmul(skeleton(180), volume); // MassOfSkeleton
        }
        r.inertia = slot_defaults();
        r.slot_words = {skeleton(196), skeleton(196), skeleton(172)}; // owner+3044/+3048 (82BE7880..7894)
        r.ragdoll_mass = fmul(bone[1], r.base_mass);
        r.inverse_mass_ragdoll = fdiv(p.ragdoll_inverse_mass_factor, r.ragdoll_mass);
        set_mass(r.inertia, moments, r.ragdoll_mass, q);
        std::copy_n(r.inertia.begin(), 4, r.ragdoll_inverse_inertia.begin());
        r.animated_mass = fmul(bone[0], r.base_mass);
        r.inverse_mass_animated = fdiv(one, r.animated_mass);
        set_mass(r.inertia, moments, r.animated_mass, q);
        adjust_inertia(r.inertia, p.inertia_multiply_type, p.inertia_factor, q);
    }
    // 82BE4F40..4FB8 -> 82BE5180: COM and lifted-COM capsules (radius, half, mass words).
    constexpr std::uint32_t extra[2][3] = {{0x3e6b851f, 0x3dcccccd, 0x3dcccccd}, {0x3eb851ec, 0x3e851eb8, 0x3c23d70a}};
    for (unsigned i = 0; i < 2; ++i) {
        auto& r = body.parts[24 + i];
        r.shape = SkaterShape::capsule;
        r.radius = extra[i][0]; r.half_length = extra[i][1];
        r.base_mass = r.animated_mass = extra[i][2];
        r.volume_flag_cleared = true;
        r.inertia = slot_defaults();
        r.slot_words = {half, 0x3e99999a, 0x3ecccccd}; // 82AE0500..0508 defaults
        set_mass(r.inertia, sphere_capsule_moments(r.radius, r.half_length, true, q), r.animated_mass, q);
        r.inertia[8] = r.inertia[9] = 0x41efffff; // +48/+52 linear/angular drag (822F93FC)
        adjust_inertia(r.inertia, 1, 0x40a00000, q); // 821F1790 = 5
    }
    // 82BE5168 -> 82BE7280 (SetUpNormal): parts 1..23 reload the cached inverse
    // mass (owner+2052) and post-adjust tensor (owner+2256) and recompute the
    // spherical term (82BE7358..73A0); then 82D9CE58 / 82D9CD60 with f1 = 0.0
    // (82165A10) and r5 = -1 set angular (+36) and linear (+32) drag of all 26
    // parts to 0 * 59.999996 (822F860C), replacing the 82BE5180 value 30.
    for (unsigned part = 1; part < 24; ++part) {
        auto& r = body.parts[part];
        r.inertia[4] = r.inverse_mass_animated;
        r.inertia[5] = spherical(r.inertia, q);
    }
    for (auto& r : body.parts) r.inertia[8] = r.inertia[9] = fmul(0, 0x426fffff);
    return body;
}

SkaterComWeights skater_com_weights(const SkaterBody& body, QueryOps q) {
    const auto& s = q.feature.scalar;
    SkaterComWeights w;
    for (unsigned i = 0; i < 24; ++i) {
        w.part[i] = body.parts[i].volume;
        // 82BEBAC8/BB1C add weight + total at i%8 == 0 and 7, total + weight otherwise.
        w.total = (i % 8 == 0 || i % 8 == 7) ? u(s.add(f(w.part[i]), f(w.total))) : u(s.add(f(w.total), f(w.part[i])));
    }
    const auto reciprocal = q.feature.scalar_divide(1.f, f(w.total));
    for (unsigned i = 0; i < 24; ++i) w.fractional[i] = u(s.multiply(f(w.part[i]), reciprocal));
    return w;
}
}
