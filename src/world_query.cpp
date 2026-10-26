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
    if (ta == 5 || tb == 5)
        throw std::domain_error("Specialized separating-direction entry not recovered");
    return generic_separating_direction(a, b, backend);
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
