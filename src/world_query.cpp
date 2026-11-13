#include "skate3/world_query.hpp"
#include "feature_vmx.hpp"
#include "world_kernels.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

// Instruction-order translation of the TU3 physics/world pair query and the
// sphere/triangle kernels it reaches. Operand order follows the ReXGlue
// binutils-derived VMX128 decoder; see research/WORLD_QUERY.md for evidence.
namespace skate3::research {
namespace {
using namespace vmx;
constexpr std::uint32_t axis_threshold = 0x3A83126F;   // .rdata 82063A48
constexpr std::uint32_t length_threshold = 0x34000000; // .rdata 821408EC
constexpr std::uint32_t face_threshold = 0x3F733333;   // .rdata 82072818
constexpr std::uint32_t tangent_threshold = 0x3D4CCCCD; // .rdata 82165A00
constexpr std::uint32_t sign_mask = 0x7FFFFFFFu;       // vandc with vslw(-1,-1)

struct Q {
    Ops op;
    QueryOps q;
    V vmin(const V& a, const V& b) const { return {q.vector_min(a[0],b[0]), q.vector_min(a[1],b[1]), q.vector_min(a[2],b[2]), q.vector_min(a[3],b[3])}; }
    V vmax(const V& a, const V& b) const { return {q.vector_max(a[0],b[0]), q.vector_max(a[1],b[1]), q.vector_max(a[2],b[2]), q.vector_max(a[3],b[3])}; }
};

Q checked(QueryOps q) {
    const auto& o = q.feature;
    if (!o.vector.add || !o.vector.multiply || !o.vector.fused_multiply_add || !o.negative_multiply_subtract ||
        !o.dot3 || !o.reciprocal_sqrt_estimate || !o.greater || !o.greater_equal || !o.equal || !o.scalar.add ||
        !q.vector_min || !q.vector_max)
        throw std::invalid_argument("Incomplete world-query numerical backend");
    return {Ops{q.feature}, q};
}

V load(const std::uint32_t* w) { return {w[0], w[1], w[2], w[3]}; }
void store(std::uint32_t* w, const V& v) { for (unsigned i = 0; i < 4; ++i) w[i] = v[i]; }
V gp_vector(const GpInstance& gp, unsigned byte_offset) { return load(gp.words.data() + byte_offset / 4); }

// fcmpu on single words loaded by lfs: bit-exact host compare, unordered false.
bool fgt(std::uint32_t a, std::uint32_t b) { return f(a) > f(b); }

// Recurring 82ACEA30 append: raw store, |c| = sel(sq == 0, 0, sq * rsqrt2(sq)),
// then a normalized overwrite and advance only if |c| > 821408EC.
void append_axis(const Ops& op, const V& candidate, std::array<V,16>& axes, std::uint32_t& count) {
    if (count >= axes.size()) throw std::length_error("Axis candidate storage exceeded");
    axes[count] = candidate;
    const auto squared = op.dot(candidate, candidate);
    const auto length = op.eq(zero, squared) ? zero : op.mul(squared, op.rsqrt(squared, 2));
    if (!fgt(length, length_threshold)) return;
    axes[count] = op.scaled(candidate, op.rsqrt(squared, 2));
    ++count;
}

bool recovered_type(GpType t) { return t >= GpType::sphere && t <= GpType::box; }

// 82AC6F88. Plane threshold vector is the live 830BDD40 word, splatted by CRT.
void build_feature_edge_planes(const Ops& op, MaximumFeature& feature, std::uint32_t mode, const V& direction,
                               std::uint32_t normal_threshold) {
    const auto count = static_cast<std::int32_t>(feature.words[140]);
    if (count <= 0) return;
    if (count > 8) throw std::length_error("Maximum-feature storage holds at most eight segments");
    const V d = mode == 0 ? negate(direction) : direction;
    for (std::int32_t i = 0; i < count; ++i) {
        auto* segment = feature.words.data() + 4 + 16 * i;
        const V plane = op.cross(load(segment + 4), d);
        store(segment + 8, plane); // raw store before scaling
        const auto squared = op.dot(plane, plane);
        const auto estimate = op.rsqrt(squared, 1);
        const auto scale = op.gt(squared, normal_threshold) ? estimate : zero; // vcmpgtfp + vsel
        store(segment + 8, op.scaled(plane, scale));
    }
}

void put_segment(MaximumFeature& out, unsigned index, const V& origin, const V& direction, std::uint32_t length) {
    auto* segment = out.words.data() + 4 + 16 * index;
    store(segment, origin);
    store(segment + 4, direction);
    store(segment + 12, splat(length)); // vperm of +112 by lvsl/vspltw: one lane splatted
}

// 82ADDD68.
void triangle_maximum_feature(const Ops& op, const GpInstance& gp, std::uint32_t mode, const V& dir,
                              std::uint32_t normal_threshold, MaximumFeature& out) {
    const V p0 = gp_vector(gp, 0), normal = gp_vector(gp, 16), p1 = gp_vector(gp, 32), p2 = gp_vector(gp, 48);
    const V e0 = gp_vector(gp, 64), e1 = gp_vector(gp, 80), e2 = gp_vector(gp, 96);
    const auto lane = [&](unsigned i) { return gp.words[28 + i]; };
    const auto projected = op.dot(dir, normal);
    if (std::fabs(f(projected)) > f(face_threshold)) { // fabs; fcmpu; ble
        const std::uint32_t below = f(projected) < 0.f ? 1u : 0u; // fcmpu; blt
        if (below == mode) {
            put_segment(out, 0, p0, e0, lane(0));
            put_segment(out, 1, p2, e1, lane(1));
            put_segment(out, 2, p1, e2, lane(2));
            out.words[0] = 8;
        } else {
            put_segment(out, 0, p0, negate(e2), lane(2));
            put_segment(out, 1, p1, negate(e1), lane(1));
            put_segment(out, 2, p2, negate(e0), lane(0));
            out.words[0] = 0;
        }
        store(out.words.data() + 132, normal);
        out.words[140] = 3;
    } else {
        // 82ADDF5C..: splatted Dot3 values, |edge| via sign-mask vandc. The
        // header tag is left untouched on every near-tangent path.
        const auto d0 = op.dot(dir, p0), de0 = op.dot(dir, e0), de1 = op.dot(dir, e1);
        const auto d1 = op.dot(dir, p1), de2 = op.dot(dir, e2), d2 = op.dot(dir, p2);
        const auto a0 = de0 & sign_mask, a1 = de1 & sign_mask, a2 = de2 & sign_mask;
        const auto t = tangent_threshold;
        const auto segment = [&](const V& origin, const V& edge, std::uint32_t length) {
            put_segment(out, 0, origin, edge, length); out.words[140] = 1;
        };
        const auto point = [&](const V& p) { out.words[140] = 0; store(out.words.data() + 136, p); };
        if (op.gt(d0, d1) && op.gt(d0, d2)) {
            if (op.gt(t, a0) && op.gt(a2, a0)) segment(p0, e0, lane(0));
            else if (op.gt(t, a2)) segment(p1, e2, lane(2));
            else point(p0);
        } else if (op.gt(d1, d2)) {
            if (op.gt(t, a1) && op.gt(a2, a1)) segment(p2, e1, lane(1));
            else if (op.gt(t, a2)) segment(p1, e2, lane(2));
            else point(p1);
        } else {
            if (op.gt(t, a0) && op.gt(a1, a0)) segment(p0, e0, lane(0));
            else if (op.gt(t, a1)) segment(p2, e1, lane(1));
            else point(p2);
        }
    }
    build_feature_edge_planes(op, out, mode, dir, normal_threshold);
}

std::array<std::uint32_t,16> segment_words(const MaximumFeature& feature, unsigned index) {
    std::array<std::uint32_t,16> s{};
    for (unsigned i = 0; i < 16; ++i) s[i] = feature.words[4 + 16 * index + i];
    return s;
}

// 82ACC160. `face_out`/`point_out` are prism word offsets (0 or 64).
std::uint32_t intersect_point_face(const Q& q, FeaturePrism& prism, unsigned face_out, unsigned point_out,
                                   MaximumFeature& face, const MaximumFeature& point, const V& normal) {
    const Ops& op = q.op;
    prism.words[132] = 1;
    const V p = load(point.words.data() + 136);
    const auto distance = op.dot(normal, op.vsub(load(face.words.data() + 4), p));
    V projected = op.vmadd(normal, splat(distance), p);
    const auto count = static_cast<std::int32_t>(face.words[140]);
    if (count > 8) throw std::length_error("Maximum-feature storage holds at most eight segments");
    if (count > 0) {
        std::int32_t selected = -1;
        std::uint32_t best = zero; // f0 = 82165A10 before the first selection
        for (std::int32_t i = 0; i < count; ++i) {
            const auto* segment = face.words.data() + 4 + 16 * i;
            const auto value = op.dot(load(segment + 8), op.vsub(projected, load(segment)));
            if (selected < 0 || fgt(value, best)) { best = value; selected = i; } // blt; fcmpu; ble
        }
        if (fgt(best, zero)) {
            const auto* segment = face.words.data() + 4 + 16 * selected;
            V clamped = op.vsub(projected, op.vmul(load(segment + 8), splat(best)));
            const auto region = closest_point_on_feature_segment(segment_words(face, static_cast<unsigned>(selected)),
                                                                 clamped, q.q);
            face.words[0] = region + 2u * static_cast<std::uint32_t>(selected) + face.words[0];
            projected = clamped;
        }
    }
    store(prism.words.data() + face_out, projected);
    store(prism.words.data() + point_out, p);
    return 1;
}

std::uint32_t segment_point(const Q& q, FeaturePrism& prism, MaximumFeature& segment, unsigned segment_out,
                            const MaximumFeature& point) {
    prism.words[132] = 1;
    const V p = load(point.words.data() + 136);
    store(prism.words.data() + 64, p);
    store(prism.words.data(), p);
    V closest = p;
    const auto region = closest_point_on_feature_segment(segment_words(segment, 0), closest, q.q);
    store(prism.words.data() + segment_out, closest);
    segment.words[0] = segment.words[0] - region + 2u; // subf; addi 2
    return 1;
}

std::uint32_t flush_word(std::uint32_t w) { return (w & 0x7F800000u) == 0 ? w & 0x80000000u : w; }
// SSE min/max under ReXGlue's flush mode: second operand on unordered/equal.
std::uint32_t ref_min(std::uint32_t a, std::uint32_t b) { return f(flush_word(a)) < f(flush_word(b)) ? flush_word(a) : flush_word(b); }
std::uint32_t ref_max(std::uint32_t a, std::uint32_t b) { return f(flush_word(a)) > f(flush_word(b)) ? flush_word(a) : flush_word(b); }
std::uint32_t rust_min(std::uint32_t a, std::uint32_t b) { return f(a) < f(b) ? a : b; }
std::uint32_t rust_max(std::uint32_t a, std::uint32_t b) { return f(a) > f(b) ? a : b; }
} // namespace

QueryOps reference_query_candidate() { return {reference_feature_candidate(), ref_min, ref_max}; }
QueryOps rust_policy_query_candidate() { return {rust_policy_feature_candidate(), rust_min, rust_max}; }

GpInstance sphere_gp_instance(const V& center, std::uint32_t radius, std::uint32_t volume_flags, std::uint32_t volume_word) {
    GpInstance gp; // 82ADD860: +140/+141 bytes 0, +136 = 0, type 1
    store(gp.words.data(), center);
    gp.words[32] = radius;
    gp.words[33] = volume_word;
    gp.words[36] = static_cast<std::uint32_t>(GpType::sphere);
    gp.words[37] = volume_flags;
    return gp;
}

void capsule_gp_instance(const V& center, const V& axis, std::uint32_t half_length, std::uint32_t radius,
                         std::uint32_t volume_flags, std::uint32_t volume_word, const std::array<V,4>* transform,
                         GpInstance& gp, QueryOps backend) {
    const Ops op = checked(backend).op;
    V c = center, a = axis;
    if (transform) { // 82AD9B70..9BC0: splat * row through vmulfp/vmaddfp chains
        const auto& m = *transform;
        c = op.vmadd(splat(center[2]), m[2], op.vmadd(splat(center[1]), m[1], op.vmadd(splat(center[0]), m[0], m[3])));
        a = op.vmadd(splat(axis[2]), m[2], op.vmadd(splat(axis[1]), m[1], op.vmul(splat(axis[0]), m[0])));
    }
    store(gp.words.data(), c);
    store(gp.words.data() + 16, a);           // +64
    gp.words[28] = half_length;               // +112 lane 0 only (lvx/stfs/lvx/stvx)
    gp.words[32] = radius;                    // +128
    gp.words[33] = volume_word;               // +132 (opaque)
    gp.words[34] = 0;                         // +136
    gp.words[35] = (gp.words[35] & 0x0000FFFFu) | 0x00010000u; // stb 0 -> +140, stb 1 -> +141
    gp.words[36] = static_cast<std::uint32_t>(GpType::capsule);
    gp.words[37] = volume_flags;              // +148
}

void cylinder_gp_instance(const V& position, const V& x, const V& y, const V& z, std::uint32_t half_height, std::uint32_t radius,
                          std::uint32_t fatness, std::uint32_t volume_flags, std::uint32_t volume_word, GpInstance& gp) {
    store(gp.words.data(), position);       // +0x00 P
    store(gp.words.data() + 4, z);          // +0x10 Z (the axis)
    store(gp.words.data() + 8, y);          // +0x20 Y
    store(gp.words.data() + 12, x);         // +0x30 X
    store(gp.words.data() + 16, z);         // +0x40 Z (face normal 0); +0x50 / +0x60 are not written
    gp.words[28] = half_height;             // +0x70 lane 0 (read-modify-write: lanes 2 / 3 keep the previous words)
    gp.words[29] = radius;                  // +0x70 lane 1
    gp.words[32] = fatness;                 // +0x80
    gp.words[33] = volume_word;             // +0x84
    gp.words[34] = 0;                       // +0x88
    gp.words[35] = (gp.words[35] & 0x0000FFFFu) | 0x01010000u; // stb 1 -> +0x8C, stb 1 -> +0x8D
    gp.words[36] = static_cast<std::uint32_t>(GpType::cylinder);
    gp.words[37] = volume_flags;            // +0x94
}

GpInstance triangle_gp_instance(const GpTriangle& t, std::uint32_t volume_word) {
    GpInstance gp;
    store(gp.words.data(), t.vertices[0]);
    store(gp.words.data() + 4, t.normal);
    store(gp.words.data() + 8, t.vertices[1]);
    store(gp.words.data() + 12, t.vertices[2]);
    for (unsigned i = 0; i < 3; ++i) store(gp.words.data() + 16 + 4 * i, t.edges[i]);
    store(gp.words.data() + 28, t.lengths);
    gp.words[32] = t.fatness;
    gp.words[33] = volume_word;
    gp.words[35] = 0x01030000u; // stb 1 -> +140, stb 3 -> +141
    gp.words[36] = static_cast<std::uint32_t>(GpType::triangle);
    gp.words[37] = t.flags;
    for (unsigned i = 0; i < 3; ++i) gp.words[38 + i] = t.edge_cosines[i];
    return gp;
}

GpTriangle gp_triangle_view(const GpInstance& gp) {
    if (gp.type() != GpType::triangle) throw std::invalid_argument("GP instance is not a triangle");
    GpTriangle t;
    t.vertices = {gp_vector(gp, 0), gp_vector(gp, 32), gp_vector(gp, 48)};
    t.normal = gp_vector(gp, 16);
    for (unsigned i = 0; i < 3; ++i) t.edges[i] = gp_vector(gp, 64 + 16 * i);
    t.lengths = gp_vector(gp, 112);
    t.fatness = gp.words[32];
    t.flags = gp.words[37];
    for (unsigned i = 0; i < 3; ++i) t.edge_cosines[i] = gp.words[38 + i];
    return t;
}

std::uint32_t separating_axis_candidates(const GpInstance& a, const GpInstance& b, std::array<V,16>& axes, QueryOps backend) {
    const Ops op = checked(backend).op;
    std::uint32_t count = 0;
    for (const GpInstance* gp : {&a, &b}) { // 82ACEA30..EAD0: +48, +32, +16 by fall-through
        const auto normals = gp->normal_count();
        if (normals < 1 || normals > 3) continue;
        for (std::uint32_t i = normals; i >= 1; --i) axes[count++] = gp_vector(*gp, 16 * i);
    }
    const auto ae = a.edge_count(), be = b.edge_count();
    if (ae > 3 || be > 3) throw std::invalid_argument("A GP instance holds at most three edges");
    for (std::uint32_t i = 0; i < ae; ++i) // 82ACEAE4..EBAC
        for (std::uint32_t j = 0; j < be; ++j) {
            const V candidate = op.cross(gp_vector(a, 64 + 16 * i), gp_vector(b, 64 + 16 * j));
            const auto squared = op.dot(candidate, candidate);
            if (count >= axes.size()) throw std::length_error("Axis candidate storage exceeded");
            axes[count] = candidate; // speculative raw store
            if (!fgt(squared, axis_threshold)) continue;
            axes[count++] = op.scaled(candidate, op.rsqrt(squared, 2));
        }
    if (ae == 1 && be == 1) { // 82ACEBB0..EDA4
        const V ea = gp_vector(a, 64), eb = gp_vector(b, 64);
        const V perpendicular = op.cross(ea, eb);
        const auto squared = op.dot(perpendicular, perpendicular);
        const auto length = op.eq(zero, squared) ? zero : op.mul(squared, op.rsqrt(squared, 2));
        if (fgt(length, length_threshold)) {
            // Each secondary direction has its OWN length gate (82ACECD4,
            // 82ACED68); the unchanged Rust reference normalizes both.
            const V first = op.cross(ea, perpendicular), second = op.cross(eb, perpendicular);
            append_axis(op, first, axes, count);
            append_axis(op, second, axes, count);
        }
    }
    if (count != 0) return count;
    const V delta = op.vsub(gp_vector(a, 0), gp_vector(b, 0));
    if (ae == 1 && be == 1) { // 82ACEDB0..EEA4
        const V edge = gp_vector(a, 64);
        append_axis(op, op.cross(op.cross(delta, edge), edge), axes, count);
    }
    if (static_cast<std::int32_t>(ae + be) == 1) { // 82ACEEA8..EFA0
        V edge{};
        if (ae != 0) edge = gp_vector(a, 64);
        if (be != 0) edge = gp_vector(b, 64);
        append_axis(op, op.cross(op.cross(delta, edge), edge), axes, count);
    }
    if (count != 0) return count;
    append_axis(op, delta, axes, count); // 82ACEFAC..F054
    return count;
}

GpInterval project_gp(const GpInstance& gp, const V& direction, bool batch, QueryOps backend) {
    const Q q = checked(backend);
    // Sphere, capsule and triangle single/batch callbacks agree in operation
    // order. Capsule retains its scalar fmuls; box is not recovered here.
    switch (gp.type()) {
    case GpType::box: {
        const auto centre=q.op.dot(gp_vector(gp,0),direction);
        std::array<std::uint32_t,3> ext{};
        for(unsigned i=0;i<3;++i) {
            const auto axis=gp_vector(gp,16+16*i);
            ext[i]=(batch?q.op.dot(q.op.scaled(axis,gp.words[28+i]),direction):
                q.op.mul(q.op.dot(axis,direction),gp.words[28+i]))&0x7fffffffu;
        }
        const auto radius=q.op.add(q.op.add(ext[0],ext[1]),ext[2]);
        return {splat(q.op.sub(centre,radius)),splat(q.op.add(centre,radius))};
    }
    case GpType::capsule: { // 82AD99C8 / 82AD9A88: identical operation order
        if(!backend.feature.scalar.multiply)throw std::invalid_argument("Capsule projection needs scalar multiply backend");
        const auto centre=q.op.dot(gp_vector(gp,0),direction);
        const auto projection=q.op.dot(gp_vector(gp,64),direction)&0x7fffffffu;
        const auto extent=u(q.q.feature.scalar.multiply(f(projection),f(gp.words[28]))); // fmuls, not VMX multiply
        return {q.op.vsub(splat(centre),splat(extent)),q.op.vadd(splat(centre),splat(extent))};
    }
    case GpType::sphere: {
        const V d = splat(q.op.dot(direction, gp_vector(gp, 0)));
        return {d, d};
    }
    case GpType::triangle: {
        const V d0 = splat(q.op.dot(direction, gp_vector(gp, 0)));
        const V d1 = splat(q.op.dot(direction, gp_vector(gp, 32)));
        const V d2 = splat(q.op.dot(direction, gp_vector(gp, 48)));
        return {q.vmin(q.vmin(d0, d1), d2), q.vmax(q.vmax(d0, d1), d2)};
    }
    case GpType::cylinder: { // GPCylinder::GetInterval 82ADB4B0 (read instruction by instruction); GetIntervals 82ADB608 per direction
        const auto& s = backend.feature.scalar;
        const auto c = q.op.dot(gp_vector(gp, 0), direction);   // vmsum3fp P . d
        const auto k = q.op.dot(gp_vector(gp, 64), direction);  // vmsum3fp Z(+0x40) . d
        const auto x = u(std::fabs(s.fused_multiply_add(-f(k), f(k), 1.f))); // fnmsubs f13 = 1 - k k (8231A844 = 1.0); fabs
        const auto root = q.op.eq(zero, x) ? zero : q.op.mul(x, q.op.rsqrt(x, 2)); // vrsqrtefp + 2 steps, x * e, vsel on (0 == x)
        const auto half_extent = q.op.madd(gp.words[28], u(std::fabs(f(k))), q.op.mul(gp.words[29], root)); // vmaddfp: hh |k| + (R s)
        const float h = std::fabs(f(half_extent));
        return {splat(u(s.add(f(c), -h))), splat(u(s.add(h, f(c))))}; // fsubs c - |half|; fadds |half| + c
    }
    default:
        throw std::domain_error("GP projection callback not recovered for this primitive type");
    }
}

SeparatingDirection generic_separating_direction(const GpInstance& a, const GpInstance& b, QueryOps backend) {
    const Q q = checked(backend);
    if (!recovered_type(a.type()) || !recovered_type(b.type()))
        throw std::domain_error("Generic SAT batch callbacks recovered only for sphere/triangle");
    SeparatingDirection r;
    r.axis_count = separating_axis_candidates(a, b, r.axes, backend);
    if (r.axis_count == 0) { // 82ACF0B0..F0E0
        r.null_axes = true;
        r.axes[0] = {zero, zero, one, zero};
        r.axis_count = 1;
    }
    std::uint32_t best = zero;
    bool have = false;
    for (std::uint32_t i = 0; i < r.axis_count; ++i) { // unrolled x4 natively; same order
        const auto ia = project_gp(a, r.axes[i], true, backend), ib = project_gp(b, r.axes[i], true, backend);
        const auto forward = q.op.vsub(ia.min, ib.max)[0], reverse = q.op.vsub(ib.min, ia.max)[0];
        const bool reversed = fgt(forward, reverse);   // fcmpu; ble: unordered keeps reverse
        const auto value = reversed ? forward : reverse;
        if (!have || fgt(value, best)) { best = value; r.selected = i; r.flipped = reversed; have = true; }
    }
    r.normal = r.flipped ? negate(r.axes[r.selected]) : r.axes[r.selected];
    r.separation = splat(best);
    return r;
}

// ==== cylinder separating direction ==== FindBestSeparatingDirCylVol 82ACFE70 = GetCandidates 82AD15D0 then ChooseBestCandidate
// 82AD2710 (cylinder-gp.md 4d). `cyl` is the cylinder, `other` the second GP; the normal points from the cylinder toward the other.
namespace cylinder_sat {
struct Candidates { std::array<V, 19> dirs{}; std::uint32_t count{}; void push(const V& v) { if (count >= dirs.size()) throw std::length_error("Cylinder candidate buffer (19) exceeded"); dirs[count++] = v; } };
// ChooseBestCandidate 82AD2710 (RECOVERED): best starts at MIN_WET_DRY_MIX (0.0); the cylinder's and the other GP's batch intervals;
// s1 = other.min - cyl.max, s2 = cyl.min - other.max, the larger (flip when s2 > s1, fcmpu) unless the first; the direction negated
// when flipped; the separation splatted.
SeparatingDirection choose_best(const Q& q, const GpInstance& cyl, const GpInstance& other, const Candidates& c) {
    SeparatingDirection r;
    std::uint32_t best = zero;
    bool have = false;
    for (std::uint32_t i = 0; i < c.count; ++i) {
        const auto ic = project_gp(cyl, c.dirs[i], true, q.q), io = project_gp(other, c.dirs[i], true, q.q);
        const auto s1 = q.op.sub(io.min[0], ic.max[0]), s2 = q.op.sub(ic.min[0], io.max[0]);
        const bool flip = fgt(s2, s1);
        const auto s = flip ? s2 : s1;
        if (!have || fgt(s, best)) { best = s; r.selected = i; r.flipped = flip; have = true; }
        if (i < r.axes.size()) r.axes[i] = c.dirs[i];
    }
    r.axis_count = std::min<std::uint32_t>(c.count, static_cast<std::uint32_t>(r.axes.size()));
    r.normal = r.flipped ? negate(c.dirs[r.selected]) : c.dirs[r.selected];
    r.separation = splat(best);
    return r;
}

// The candidate helpers (RECOVERED register by register from the asm, the session notes' cylinder-gp-helpers.md 7.0..7.4; not
// replayed against the game). T = FLT_MIN (830BDDB0 = splat of 0x00800000, CRT init 82F83868).
constexpr std::uint32_t flt_min = 0x00800000u;
constexpr V unit_i{one, zero, zero, zero}, unit_j{zero, one, zero, zero}; // gIVector / gJVector
V lanes_nmsub(const Ops& op, const V& a, std::uint32_t s, const V& c) { return {op.nmsub(a[0], s, c[0]), op.nmsub(a[1], s, c[1]), op.nmsub(a[2], s, c[2]), op.nmsub(a[3], s, c[3])}; } // c - a s
V axpy(const Ops& op, const V& a, std::uint32_t s, const V& b) { return op.vmadd(a, splat(s), b); } // vmaddfp: a s + b
std::uint32_t recip(const Ops& op, std::uint32_t x, unsigned steps) { // vrefp, then r + r (1 - r x)
    std::uint32_t r = op.o.reciprocal_estimate(x);
    for (unsigned i = 0; i < steps; ++i) r = op.madd(r, op.nmsub(r, x, one), r);
    return r;
}
V perpendicular(const Ops& op, const V& w, const V& n) { return lanes_nmsub(op, n, op.dot(w, n), w); } // w - n (w . n)
V unit_or_raw(const Ops& op, const V& v, unsigned steps) { const auto x = op.dot(v, v); return op.gt(flt_min, x) ? v : op.scaled(v, op.rsqrt(x, steps)); }
// RimToEdge 82AD02A8 (7.1): the direction from the rim of (c, n, R) to the segment p0..p1 (one rsqrt step: about unit length).
V rim_to_edge(const Ops& op, const V& c, const V& n, std::uint32_t R, const V& p0, const V& p1) {
    const V E = op.vsub(p1, p0);
    const bool swap = op.gt(zero, op.dot(E, n));
    const V Pu = swap ? p0 : p1, Pl = swap ? p1 : p0;
    const V Ep = op.cross(op.cross(n, E), n);
    const V dl = perpendicular(op, op.vsub(Pl, c), n);
    const auto den = op.dot(E, Ep);
    const auto r = recip(op, den, 1);
    const auto inv = op.gt(den, zero) ? r : den;
    const auto tp = op.mul(op.dot(op.vsub(c, p0), Ep), inv);
    const auto xl = op.dot(dl, dl);
    const bool mid_in = op.gt(tp, zero) && op.gt(one, tp);
    const V Pc = mid_in ? axpy(op, E, tp, p0) : Pu;
    const V dc = perpendicular(op, op.vsub(Pc, c), n);
    const V Ru = axpy(op, unit_or_raw(op, dc, 1), R, c);
    const V Rl = axpy(op, op.gt(flt_min, xl) ? dl : op.scaled(dl, op.rsqrt(xl, 1)), R, c);
    const auto du = op.dot(op.vsub(Ru, Pc), E), dlE = op.dot(op.vsub(Rl, Pl), E);
    const auto finish = [&](const V& rim, const V& edge) { // the three-way select
        const V u0 = op.vsub(edge, rim);
        const V cr = op.cross(op.cross(op.vsub(rim, c), n), E);
        if (op.gt(op.dot(u0, u0), flt_min)) return op.scaled(u0, op.rsqrt(op.dot(u0, u0), 1));
        if (op.gt(op.dot(cr, cr), flt_min)) return op.scaled(cr, op.rsqrt(op.dot(cr, cr), 1));
        return n;
    };
    if (op.gt(op.mul(du, dlE), zero)) { // closed form (82AD03FC)
        const bool k = op.gt(dlE & sign_mask, du & sign_mask);
        return finish(k ? Ru : Rl, k ? Pc : Pl);
    }
    // the bracket (82AD04A4..05D4): hi / lo by value with their rim and edge points
    const bool l_high = op.gt(dlE, du);
    std::uint32_t hiV = l_high ? dlE : du, loV = l_high ? du : dlE;
    V hiRim = l_high ? Rl : Ru, hiEdge = l_high ? Pl : Pc, loRim = l_high ? Ru : Rl, loEdge = l_high ? Pc : Pl;
    std::uint32_t s = one;
    for (unsigned i = 0; op.gt(hiV, loV);) {
        const auto d1 = recip(op, op.sub(hiV, loV), 2), k1 = recip(op, op.add(s, one), 2); // the denominator takes the old s
        s = op.mul(s, half);
        const auto lam = op.mul(k1, op.madd(d1, hiV, s));
        const V P = op.vmadd(loEdge, splat(lam), op.scaled(hiEdge, op.sub(one, lam)));
        const V Rn = axpy(op, unit_or_raw(op, perpendicular(op, op.vsub(P, c), n), 1), R, c);
        const auto g = op.dot(op.vsub(Rn, P), E);
        if (op.gt(zero, g)) { loEdge = P; loRim = Rn; loV = g; } else { hiEdge = P; hiRim = Rn; hiV = g; }
        if (++i >= 10) break;
    }
    return op.gt(hiV, flip(loV)) ? finish(loRim, loEdge) : finish(hiRim, hiEdge);
}
// AddRimToEdgeCandidate 82AD1148 (7.2): the segment base + dir (mid +- half), p0 = the + end.
void add_rim_to_edge(const Q& q, Candidates& c, const V& centre, const V& normal, std::uint32_t R, const V& base, const V& dir,
                     std::uint32_t mid, std::uint32_t half_length) {
    const auto& s = q.q.feature.scalar;
    const V plus = axpy(q.op, dir, u(s.add(f(mid), f(half_length))), base);   // fadds
    const V minus = axpy(q.op, dir, u(s.add(f(mid), -f(half_length))), base); // fsubs
    c.push(rim_to_edge(q.op, centre, normal, R, plus, minus));
}
// NearestRimToEdge 82AD1520 (7.2): the cap facing the edge, then RimToEdge.
V nearest_rim_to_edge(const Ops& op, const V& c, const V& n, std::uint32_t half_length, std::uint32_t R, const V& p0, const V& p1) {
    const V E = op.vsub(p1, p0);
    const V X = op.cross(E, op.cross(E, op.vsub(p0, c)));
    const V np = op.gt(zero, op.dot(X, n)) ? n : negate(n);
    return rim_to_edge(op, axpy(op, np, half_length, c), np, R, p0, p1);
}
// AddLineToEdgeCandidate 82ACFF30 (7.3): the infinite line (lineP, lineD) against the segment edgeB + edgeD [mid - half, mid + half].
// Native asymmetry kept: the clamped cases use the absolute end point Q (not Q - lineP).
void add_line_to_edge(const Q& q, Candidates& c, const V& lineP, const V& lineD, const V& edgeB, const V& edgeD, std::uint32_t mid,
                      std::uint32_t half_length) {
    const Ops& op = q.op;
    const auto& s = q.q.feature.scalar;
    const V C0 = op.cross(lineD, edgeD);
    const auto d2 = op.dot(C0, C0);
    if (op.gt(flt_min, d2)) { // parallel
        const V perp = op.cross(op.cross(lineD, op.vsub(lineP, edgeB)), lineD);
        const auto q2 = op.dot(perp, perp);
        c.push(op.gt(flt_min, q2) ? lineD : op.scaled(perp, op.rsqrt(q2, 2)));
        return;
    }
    const V qv = op.cross(lineD, C0);
    const auto t0 = op.mul(recip(op, op.dot(qv, edgeD), 2), op.dot(qv, op.vsub(lineP, edgeB)));
    const float dt = s.add(f(t0), -f(mid));
    const auto clamped = [&](float t) {
        const V Q = axpy(op, edgeD, u(t), edgeB);
        const V cand = op.cross(lineD, op.cross(Q, lineD));
        c.push(op.scaled(cand, op.rsqrt(op.dot(cand, cand), 2)));
    };
    if (dt > f(half_length)) clamped(s.add(f(mid), f(half_length)));
    else if (-f(half_length) > dt) clamped(s.add(f(mid), -f(half_length)));
    else c.push(op.scaled(C0, op.rsqrt(d2, 2)));
}
// GetCandidates 82AD15D0 (7.4): A = the cylinder, B = the other GP, in the native push order.
void get_candidates(const Q& q, const GpInstance& a, const GpInstance& b, Candidates& c) {
    const Ops& op = q.op;
    const V P = gp_vector(a, 0), Z = gp_vector(a, 64);
    const auto hh = a.words[28], R = a.words[29];
    const V Ct = axpy(op, Z, hh, P), Cb = lanes_nmsub(op, Z, hh, P);
    const V Bp = gp_vector(b, 0);
    c.push(Z);
    for (std::uint32_t i = 0; i < b.normal_count(); ++i) c.push(gp_vector(b, 16 + 16 * i));
    if (b.type() == GpType::sphere) {
        V w = op.cross(Z, op.vsub(Bp, P));
        if (op.gt(flt_min, op.dot(w, w))) w = op.cross(Z, op.gt(Z[0], half) ? unit_j : unit_i);
        c.push(op.cross(Z, op.scaled(w, op.rsqrt(op.dot(w, w), 2))));
    }
    if (b.type() == GpType::cylinder) {
        const V Z2 = gp_vector(b, 64);
        const auto hh2 = b.words[28], R2 = b.words[29];
        add_rim_to_edge(q, c, axpy(op, Z2, hh2, Bp), Z2, R2, P, Z, zero, hh);
        add_rim_to_edge(q, c, lanes_nmsub(op, Z2, hh2, Bp), Z2, R2, P, Z, zero, hh);
        // AddRimToRimCandidates 82AD1208: PROVISIONAL, not ported (RimToRim 82AD0708's second branch is not transcribed): a
        // cylinder pair chooses among the other candidates.
    }
    if (b.edge_count() == 1) { // capsule or cylinder B as its axis segment
        const V dirB = gp_vector(b, 64);
        const auto hB = b.words[28];
        add_rim_to_edge(q, c, Ct, Z, R, Bp, dirB, zero, hB);
        add_rim_to_edge(q, c, Cb, negate(Z), R, Bp, dirB, zero, hB);
        add_line_to_edge(q, c, P, Z, Bp, dirB, zero, hB);
        return;
    }
    if (b.type() == GpType::box) {
        const std::array<V, 3> ub{gp_vector(b, 64), gp_vector(b, 80), gp_vector(b, 96)};
        const std::array<std::uint32_t, 3> hb{b.words[28], b.words[29], b.words[30]};
        const auto corner = [&](const V& centre, std::array<std::uint32_t, 3>& e) {
            const V g = op.vsub(centre, Bp);
            for (unsigned i = 0; i < 3; ++i) e[i] = op.gt(zero, op.dot(g, ub[i])) ? flip(hb[i]) : hb[i];
            return op.vadd(axpy(op, ub[2], e[2], axpy(op, ub[1], e[1], op.scaled(ub[0], e[0]))), Bp);
        };
        std::array<std::uint32_t, 3> e{}, eb{};
        const V Cn = corner(Ct, e);
        for (unsigned i = 0; i < 3; ++i) add_rim_to_edge(q, c, Ct, Z, R, Cn, ub[i], flip(e[i]), hb[i]);
        const V Cnb = corner(Cb, eb);
        for (unsigned i = 0; i < 3; ++i) add_rim_to_edge(q, c, Cb, Z, R, Cnb, ub[i], flip(eb[i]), hb[i]); // the normal stays +Z
        std::array<std::uint32_t, 3> m{};
        for (unsigned i = 0; i < 3; ++i) m[i] = op.gt(zero, op.dot(Z, ub[i])) ? flip(hb[i]) : hb[i];
        const V Ea = op.vadd(axpy(op, ub[2], m[2], axpy(op, ub[1], m[1], op.scaled(ub[0], flip(m[0])))), Bp);
        const V Eb = op.vadd(axpy(op, ub[2], m[2], lanes_nmsub(op, ub[1], m[1], op.scaled(ub[0], m[0]))), Bp);
        const V Ec = op.vadd(lanes_nmsub(op, ub[2], m[2], axpy(op, ub[1], m[1], op.scaled(ub[0], m[0]))), Bp);
        add_line_to_edge(q, c, P, Z, Ea, ub[1], flip(m[1]), hb[1]);
        add_line_to_edge(q, c, P, Z, Ea, ub[2], flip(m[2]), hb[2]);
        add_line_to_edge(q, c, P, Z, Eb, ub[2], flip(m[2]), hb[2]);
        add_line_to_edge(q, c, P, Z, Eb, ub[0], flip(m[0]), hb[0]);
        add_line_to_edge(q, c, P, Z, Ec, ub[0], flip(m[0]), hb[0]);
        add_line_to_edge(q, c, P, Z, Ec, ub[1], flip(m[1]), hb[1]);
        return;
    }
    if (b.type() == GpType::triangle) { // edges +0x00 -> +0x30 -> +0x20 -> +0x00, directions +0x40 / +0x50 / +0x60, lengths +0x70
        const V v0 = gp_vector(b, 0), v30 = gp_vector(b, 48), v20 = gp_vector(b, 32);
        c.push(nearest_rim_to_edge(op, P, Z, hh, R, v0, v30));
        c.push(nearest_rim_to_edge(op, P, Z, hh, R, v30, v20));
        c.push(nearest_rim_to_edge(op, P, Z, hh, R, v20, v0));
        const std::array<V, 3> base{v0, v30, v20};
        for (unsigned i = 0; i < 3; ++i) {
            const auto mh = op.mul(b.words[28 + i], half); // vmulfp(splat(length), splat(0.5))
            add_line_to_edge(q, c, P, Z, base[i], gp_vector(b, 64 + 16 * i), mh, mh);
        }
    }
}
} // namespace cylinder_sat

SeparatingDirection pair_separating_direction(const GpInstance& a, const GpInstance& b, QueryOps backend) {
    const auto ta = static_cast<std::uint32_t>(a.type()), tb = static_cast<std::uint32_t>(b.type());
    if (ta > 5 || tb > 5) throw std::invalid_argument("GP type outside the 82FD56F0 dispatch table");
    // Table 82FD56F0: (1,1) is 82ACE9C0, (3,4)/(4,3)/(4,4) and type 5 are
    // specialized; generic 82ACF070 elsewhere.
    if (ta == 1 && tb == 1) { // 82ACE9C0..EA2C
        const Ops op{backend.feature};SeparatingDirection r;r.axis_count=1;
        const auto delta=op.vsub(gp_vector(b,0),gp_vector(a,0));const auto squared=op.dot(delta,delta);
        const auto inverse=op.rsqrt(squared,2);
        r.separation=splat(op.eq(squared,0)?0:op.mul(squared,inverse));
        r.normal=op.scaled(delta,inverse);r.axes[0]=r.normal;return r;
    }
    if (ta == 3 && tb == 4) return world_kernels::triangle_box(a,b,backend);
    if (ta == 4 && tb == 3) {
        auto r=world_kernels::triangle_box(b,a,backend);r.normal=negate(r.normal);return r;
    }
    if (ta == 4 && tb == 4) return world_kernels::box_box(a,b,backend);
    if (ta == 5) { // 82ACFE70 FindBestSeparatingDirCylVol (cyl = A)
        const Q q = checked(backend);
        cylinder_sat::Candidates c;
        cylinder_sat::get_candidates(q, a, b, c);
        return cylinder_sat::choose_best(q, a, b, c);
    }
    if (tb == 5) { // 82ACFEC8 FindBestSeparatingDirVolCyl: cyl = B, then out = -out (A toward B)
        const Q q = checked(backend);
        cylinder_sat::Candidates c;
        cylinder_sat::get_candidates(q, b, a, c);
        auto r = cylinder_sat::choose_best(q, b, a, c);
        r.normal = negate(r.normal);
        return r;
    }
    return generic_separating_direction(a, b, backend);
}

// GPCylinder::GetMaximumFeature 82ADA958 (method table 82FD5870 entry 5; the session notes' cylinder-gp.md 4c). RECOVERED: the three
// cases by |local z| against 0.9998 (3F7FF2E5 @822F8B98) and 0.02 (3CA3D70A @821E9580), the cap's 8-gon (0.70710677 3F3504F3 @820ED414)
// with its vertex and edge order per ccw (= r4 `mode`, flipped for the bottom cap), the edge records, the single support point and the
// single side edge (its plane word unwritten: the caller's scratch), the local -> world step (rotation for directions, + P for points).
// INFERRED: the scalar operation order inside each case (formulas from the notes, not re-read instruction by instruction).
static void cylinder_maximum_feature(const Ops& op, const GpInstance& gp, std::uint32_t mode, const V& d, MaximumFeature& out,
                                     const V& stale_plane) {
    const V P = gp_vector(gp, 0), Z = gp_vector(gp, 16), Y = gp_vector(gp, 32), X = gp_vector(gp, 48);
    const float hh = f(gp.words[28]), R = f(gp.words[29]);
    const float lx = f(op.dot(d, X)), ly = f(op.dot(d, Y)), lz = f(op.dot(d, Z)); // the local direction (not normalised)
    const auto rotate = [&](float x, float y, float z) { // v = x X + y Y + z Z
        V r{};
        for (unsigned i = 0; i < 4; ++i) r[i] = u(f(X[i]) * x + f(Y[i]) * y + f(Z[i]) * z);
        return r;
    };
    const auto place = [&](float x, float y, float z) { V r = rotate(x, y, z); for (unsigned i = 0; i < 3; ++i) r[i] = u(f(r[i]) + f(P[i])); return r; };
    const float az = std::fabs(lz);
    if (az > f(0x3F7FF2E5u)) { // a cap face
        bool ccw = mode != 0;
        float nz = 1.f, zc = hh;
        if (lz < 0.f) { nz = -1.f; zc = -hh; ccw = !ccw; } // own normal (-0,-0,-1,-0): the sign of every lane flipped
        store(out.words.data() + 132, nz > 0.f ? rotate(0.f, 0.f, 1.f) : negate(rotate(0.f, 0.f, 1.f)));
        const float c = f(0x3F3504F3u) * R;
        const std::array<std::array<float, 2>, 8> v{{{R, 0.f}, {c, c}, {0.f, R}, {-c, c}, {-R, 0.f}, {-c, -c}, {0.f, -R}, {c, -c}}}; // 0, 45 .. 315 degrees
        static constexpr std::array<std::array<unsigned, 2>, 8> forward{{{3, 4}, {4, 5}, {5, 6}, {6, 7}, {7, 0}, {0, 1}, {1, 2}, {2, 3}}};
        static constexpr std::array<std::array<unsigned, 2>, 8> backward{{{2, 1}, {1, 0}, {0, 7}, {7, 6}, {6, 5}, {5, 4}, {4, 3}, {3, 2}}};
        const auto& order = ccw ? forward : backward;
        for (unsigned i = 0; i < 8; ++i) {
            const auto& s = v[order[i][0]];
            const auto& e = v[order[i][1]];
            const float dx = e[0] - s[0], dy = e[1] - s[1];
            const float len = std::sqrt(dx * dx + dy * dy);
            const float inv = len > 0.f ? 1.f / len : 0.f;
            // plane = (d x n) / len if ccw, (n x d) / len otherwise; n = (0, 0, nz): d x n = (dy nz, -dx nz, 0)
            const float px = (ccw ? dy * nz : -dy * nz) * inv, py = (ccw ? -dx * nz : dx * nz) * inv;
            auto* segment = out.words.data() + 4 + 16 * i;
            store(segment, place(s[0], s[1], zc));
            store(segment + 4, rotate(dx * inv, dy * inv, 0.f));
            store(segment + 8, rotate(px, py, 0.f));
            store(segment + 12, splat(u(len)));
        }
        out.words[140] = 8;
        return;
    }
    store(out.words.data() + 132, rotate(lx, ly, lz)); // own normal = the local direction, rotated back
    if (az > f(0x3CA3D70Au)) { // one support point on a rim
        const float r2 = lx * lx + ly * ly;
        const float inv = r2 > 0.f ? 1.f / std::sqrt(r2) : 0.f;
        store(out.words.data() + 136, place(R * lx * inv, R * ly * inv, lz < 0.f ? -hh : hh));
        out.words[140] = 0;
        return;
    }
    // near-perpendicular: one side edge from the top rim point down the axis
    const float l2 = lx * lx + ly * ly + lz * lz;
    const float inv = l2 > 0.f ? 1.f / std::sqrt(l2) : 0.f;
    auto* segment = out.words.data() + 4;
    store(segment, place(R * lx * inv, R * ly * inv, hh));
    store(segment + 4, rotate(0.f, 0.f, -1.f));
    store(segment + 8, stale_plane);
    store(segment + 12, splat(u(2.f * hh)));
    out.words[140] = 1;
}

void maximum_feature(const GpInstance& gp, std::uint32_t mode, const V& direction, std::uint32_t normal_threshold,
                     MaximumFeature& out, QueryOps backend, GpFeatureScratch* scratch) {
    const Q q = checked(backend);
    switch (gp.type()) {
    case GpType::capsule:
        if(!scratch)throw std::invalid_argument("Capsule feature requires explicit caller scratch");
        capsule_maximum_feature_candidate(gp,direction,out,scratch->capsule_segment,normal_threshold,backend);
        return;
    case GpType::box:
        if(!scratch)throw std::invalid_argument("Box feature requires explicit incoming edge plane");
        world_kernels::box_feature(gp,mode,direction,out,scratch->box_edge_plane,normal_threshold,backend);
        return;
    case GpType::sphere: // 82ADD7E0
        store(out.words.data() + 136, gp_vector(gp, 0));
        out.words[140] = 0;
        out.words[0] = 0;
        return;
    case GpType::triangle:
        triangle_maximum_feature(q.op, gp, mode, direction, normal_threshold, out);
        return;
    case GpType::cylinder:
        if(!scratch)throw std::invalid_argument("Cylinder feature requires explicit caller scratch (the side edge's unwritten plane)");
        cylinder_maximum_feature(q.op, gp, mode, direction, out, scratch->cylinder_edge_plane);
        return;
    default:
        throw std::domain_error("GP maximum-feature callback not recovered for this primitive type");
    }
}

void initialize_feature_segment_candidate(std::array<std::uint32_t,16>& scratch,const V& origin,const V& end,
    std::uint32_t normal_threshold,QueryOps backend) {
    const auto op=checked(backend).op;
    if(!backend.feature.reciprocal_estimate)throw std::invalid_argument("Segment initializer needs reciprocal estimate backend");
    store(scratch.data(),origin);
    const auto delta=op.vsub(end,origin);
    const auto squared=op.dot(delta,delta);
    const auto reciprocal=op.rsqrt(squared,1);
    const auto length=op.gt(squared,normal_threshold)?(op.eq(0,squared)?0:op.mul(squared,reciprocal)):0;
    store(scratch.data()+12,splat(length));
    auto r=backend.feature.reciprocal_estimate(length);
    r=op.madd(r,op.nmsub(r,length,one),r);
    store(scratch.data()+4,op.gt(squared,normal_threshold)?op.scaled(delta,r):V{});
}
void capsule_maximum_feature_candidate(const GpInstance& gp,const V& direction,MaximumFeature& out,
    std::array<std::uint32_t,16>& scratch,std::uint32_t normal_threshold,QueryOps backend) {
    const auto op=checked(backend).op;
    if(gp.type()!=GpType::capsule)throw std::invalid_argument("Capsule feature needs capsule GP");
    const auto axis=gp_vector(gp,64),centre=gp_vector(gp,0);
    const auto projection=op.dot(axis,direction),half_length=gp.words[28];
    if(f(projection&0x7fffffffu)<f(tangent_threshold)){
        const auto delta=op.scaled(axis,half_length);
        initialize_feature_segment_candidate(scratch,op.vadd(centre,delta),op.vsub(centre,delta),normal_threshold,backend);
        std::copy(scratch.begin(),scratch.end(),out.words.begin()+4);
        out.words[140]=1;
    }else{
        const auto point=f(projection)>0.f?op.vmadd(axis,splat(half_length),centre):op.vsub(centre,op.scaled(axis,half_length));
        store(out.words.data()+136,point);out.words[140]=0;
    }
    out.words[0]=0;
}

std::uint32_t closest_point_on_feature_segment(const std::array<std::uint32_t,16>& s, V& point, QueryOps backend) {
    const Ops op = checked(backend).op;
    const V origin = load(s.data()), direction = load(s.data() + 4), length = load(s.data() + 12);
    const V along = splat(op.dot(op.vsub(point, origin), direction));
    if (op.all_gt(splat(zero), along)) { point = origin; return 1; }
    if (op.all_gt(along, length)) { point = op.vmadd(direction, length, origin); return 3; }
    point = op.vmadd(direction, along, origin);
    return 2;
}

std::uint32_t find_feature_intersection_prism(FeaturePrism& prism, MaximumFeature& a, MaximumFeature& b,
                                              const V& normal, std::uint32_t normal_threshold, QueryOps backend) {
    const Q q = checked(backend);
    const auto ea = a.words[140], eb = b.words[140];
    if (ea + eb == 0) { // add.
        prism.words[132] = 1;
        store(prism.words.data(), load(a.words.data() + 136));
        store(prism.words.data() + 64, load(b.words.data() + 136));
        return 1;
    }
    if (ea * eb == 0) { // mullw.
        if (ea == 0) {
            if (eb == 1) return segment_point(q, prism, b, 64, a);
            return intersect_point_face(q, prism, 64, 0, b, a, normal);
        }
        if (ea == 1) return segment_point(q, prism, a, 0, b);
        return intersect_point_face(q, prism, 0, 64, a, b, normal);
    }
    return world_kernels::prism(prism,a,b,normal,normal_threshold,backend);
}

static PairQueryResult pair_query_impl(const GpInstance& a, const GpInstance& b, std::uint32_t limit,
                                           const FixupSettings& settings, std::uint32_t normal_threshold,
                                           PairQueryRecord& out, QueryOps backend, GpFeatureScratch* scratch,bool general) {
    const Q q = checked(backend);
    const Ops& op = q.op;
    PairQueryResult result;
    auto& trace = result.trace;
    // 8277B770: separating direction; f1 = separation, normal A toward B.
    const auto separation = pair_separating_direction(a, b, backend);
    trace.separation = separation.separation[0];
    trace.initial_normal = separation.normal;
    // 8277B774..B794: fadds (fatB + limit) + fatA; fcmpu; bgt rejects.
    const auto& s = backend.feature.scalar;
    const float gate = s.add(s.add(f(b.fatness()), f(limit)), f(a.fatness()));
    if (f(trace.separation) > gate) { trace.separation_rejected = true; return result; }
    MaximumFeature feature_a, feature_b;
    maximum_feature(a, 1, separation.normal, normal_threshold, feature_a, backend,scratch);
    maximum_feature(b, 0, negate(separation.normal), normal_threshold, feature_b, backend,scratch);
    FeaturePrism& prism = trace.prism;
    prism.words[133] = 0; // stw r28,772(r1)
    trace.prism_return = find_feature_intersection_prism(prism, feature_a, feature_b, separation.normal, normal_threshold, backend);
    if (trace.prism_return == 0) return result;
    V normal = separation.normal; // sp+80
    if (static_cast<std::int32_t>(prism.words[132]) == 1) { // 8277B81C
        trace.refinement_tested = true;
        const V delta = op.vsub(load(prism.words.data() + 64), load(prism.words.data()));
        const auto squared = op.dot(delta, delta);
        const auto estimate = op.rsqrt(squared, 2);
        trace.refinement_length = op.eq(squared, zero) ? zero : op.mul(squared, estimate); // vsel
        if (fgt(trace.refinement_length, length_threshold)) {
            store(prism.words.data() + 128, op.scaled(delta, estimate));
            prism.words[133] = 1;
        }
    }
    if (prism.words[133] != 0) { // 8277B8D0..B998
        trace.override_direction = true;
        const V direction = load(prism.words.data() + 128);
        const auto ia = project_gp(a, direction, false, backend), ib = project_gp(b, direction, false, backend);
        const V forward = op.vsub(ia.min, ib.max), reverse = op.vsub(ib.min, ia.max);
        V mask{}, chosen{};
        for (unsigned i = 0; i < 4; ++i) { // vcmpgtfp; vsel
            mask[i] = op.gt(forward[i], reverse[i]) ? 0xFFFFFFFFu : 0u;
            chosen[i] = mask[i] ? forward[i] : reverse[i];
        }
        if (op.all_ge(chosen, splat(trace.separation))) { // vcmpgefp128. all lanes
            trace.refined = true;
            trace.refined_flip = !op.all_eq(mask, splat(zero)); // vcmpeqfp128. on the mask words
            normal = trace.refined_flip ? negate(direction) : direction;
        }
    }
    bool rejected = false;
    if(general&&a.type()==GpType::triangle){ // 82AD4620..4658, A first
        trace.fixup_called=true;const auto count=prism.words[132];
        if(count>16)throw std::length_error("Prism holds at most sixteen contact pairs");
        std::array<ContactPairWords,16> pairs{};
        for(std::uint32_t i=0;i<count;++i)pairs[i]={load(prism.words.data()+4*i),load(prism.words.data()+64+4*i)};
        auto fixup=settings;fixup.is_object=false;
        trace.fixup=fix_up_triangle_candidate(gp_triangle_view(a),normal,std::span(pairs.data(),count),false,fixup,backend.feature);
        if(!trace.fixup.native_return)return result;
        for(std::uint32_t i=0;i<count;++i){store(prism.words.data()+4*i,pairs[i].a);store(prism.words.data()+64+4*i,pairs[i].b);}
    }
    if (static_cast<std::int32_t>(b.words[36]) == 3) { // 8277B99C: fixup only for a triangle B
        trace.fixup_called = true;
        const auto count = prism.words[132];
        if (count > 16) throw std::length_error("Prism holds at most sixteen contact pairs");
        std::array<ContactPairWords,16> pairs{};
        for (std::uint32_t i = 0; i < count; ++i)
            pairs[i] = {load(prism.words.data() + 4 * i), load(prism.words.data() + 64 + 4 * i)};
        auto fixup=settings;if(general)fixup.is_object=false;
        trace.fixup = fix_up_triangle_candidate(gp_triangle_view(b), normal, std::span(pairs.data(), count), true,
                                                fixup, backend.feature);
        for (std::uint32_t i = 0; i < count; ++i) {
            store(prism.words.data() + 4 * i, pairs[i].a);
            store(prism.words.data() + 64 + 4 * i, pairs[i].b);
        }
        rejected = trace.fixup.native_return == 0;
    }
    if(general&&rejected)return result; // 82AD4688/468C: no rejected publication
    trace.final_normal = normal;
    // 8277B9E0..BA7C: publication happens even when the fixup rejected.
    out.words[0] = a.words[33];
    out.words[1] = b.words[33];
    out.words[2] = a.words[34];
    out.words[3] = b.words[34];
    out.words[4] = prism.words[132];
    store(out.words.data() + 8, negate(normal));
    const V offset_b = op.vmul(normal, splat(b.fatness())), offset_a = op.vmul(normal, splat(a.fatness()));
    if (out.words[4] > 16) throw std::length_error("Pair record holds at most sixteen contact pairs");
    for (std::uint32_t i = 0; i < out.words[4]; ++i) {
        store(out.words.data() + 12 + 8 * i, op.vadd(load(prism.words.data() + 4 * i), offset_a));
        store(out.words.data() + 16 + 8 * i, op.vsub(load(prism.words.data() + 64 + 4 * i), offset_b));
    }
    result.native_return = rejected ? 0 : out.words[4];
    return result;
}
PairQueryResult world_pair_query_candidate(const GpInstance& a,const GpInstance& b,std::uint32_t limit,const FixupSettings& settings,std::uint32_t normal_threshold,PairQueryRecord& out,QueryOps backend,GpFeatureScratch* scratch){
    return pair_query_impl(a,b,limit,settings,normal_threshold,out,backend,scratch,false);
}
PairQueryResult primitive_pair_query_candidate(const GpInstance& a,const GpInstance& b,std::uint32_t limit,const FixupSettings& settings,std::uint32_t normal_threshold,PairQueryRecord& out,QueryOps backend,GpFeatureScratch* scratch){
    return pair_query_impl(a,b,limit,settings,normal_threshold,out,backend,scratch,true);
}
} // namespace skate3::research
