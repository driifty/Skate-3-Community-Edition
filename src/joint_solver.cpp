#include "skate3/joint_solver.hpp"
#include "skate3/contact_solver.hpp"
#include "vmx_reference_fast.hpp"
#include <bit>
#include <cmath>
#include <stdexcept>

// Instruction-order translation of the Horus joint loop body 82AE2BC8..82AE2E44.
// Permute masks from .rdata 8212BCA0 (+16 v0 = zxy, +32 v7 = yzx, +256 v1).
namespace skate3::research {
namespace {
using V = VectorWords;
float f(std::uint32_t w) { return std::bit_cast<float>(w); }
std::uint32_t u(float x) { return std::bit_cast<std::uint32_t>(x); }

struct Op {
    JointOps o;
    V add(const V& a, const V& b) const { V r; for (unsigned i = 0; i < 4; ++i) r[i] = u(o.vector.add(f(a[i]), f(b[i]))); return r; }
    V sub(const V& a, const V& b) const { V r; for (unsigned i = 0; i < 4; ++i) r[i] = u(o.vector.add(f(a[i]), -f(b[i]))); return r; }
    V mul(const V& a, const V& b) const { V r; for (unsigned i = 0; i < 4; ++i) r[i] = u(o.vector.multiply(f(a[i]), f(b[i]))); return r; }
    V madd(const V& a, const V& b, const V& c) const { // vmaddfp a*b + c
        V r; for (unsigned i = 0; i < 4; ++i) r[i] = u(o.vector.fused_multiply_add(f(a[i]), f(b[i]), f(c[i]))); return r;
    }
    V nmsub(const V& a, const V& b, const V& c) const { // vnmsubfp -(a*b - c)
        V r; for (unsigned i = 0; i < 4; ++i) r[i] = u(o.negative_multiply_subtract(f(a[i]), f(b[i]), f(c[i]))); return r;
    }
    V min(const V& a, const V& b) const { V r; for (unsigned i = 0; i < 4; ++i) r[i] = o.vector_min(a[i], b[i]); return r; }
    V max(const V& a, const V& b) const { V r; for (unsigned i = 0; i < 4; ++i) r[i] = o.vector_max(a[i], b[i]); return r; }
};
// HOST performance (vmx_reference_fast.hpp, research/PERFORMANCE.md): the reference backend's lane operations, four lanes at a time
// with SSE / FMA3; a vector with a NaN operand takes Op's per-lane backend calls. Bit-identical to Op over reference_joint_candidate().
struct SimdOp {
    Op slow;
    static __m128i w(const V& v) { return fast::load(v); }
    V add(const V& a, const V& b) const {
        const __m128i x = w(a), y = w(b);
        if (fast::any_nan(x) || fast::any_nan(y)) return slow.add(a, b);
        return fast::store(fast::flush4(fast::pi(_mm_add_ps(fast::ps(fast::flush4(x)), fast::ps(fast::flush4(y))))));
    }
    V sub(const V& a, const V& b) const { // add(a, -b)
        const __m128i x = w(a), y = _mm_xor_si128(w(b), fast::sign4());
        if (fast::any_nan(x) || fast::any_nan(y)) return slow.sub(a, b);
        return fast::store(fast::flush4(fast::pi(_mm_add_ps(fast::ps(fast::flush4(x)), fast::ps(fast::flush4(y))))));
    }
    V mul(const V& a, const V& b) const {
        const __m128i x = w(a), y = w(b);
        if (fast::any_nan(x) || fast::any_nan(y)) return slow.mul(a, b);
        return fast::store(fast::flush4(fast::pi(_mm_mul_ps(fast::ps(fast::flush4(x)), fast::ps(fast::flush4(y))))));
    }
    V madd(const V& a, const V& b, const V& c) const {
        const __m128i x = w(a), y = w(b), z = w(c);
        if (fast::any_nan(x) || fast::any_nan(y) || fast::any_nan(z)) return slow.madd(a, b, c);
        return fast::store(fast::flush4(fast::pi(_mm_fmadd_ps(fast::ps(fast::flush4(x)), fast::ps(fast::flush4(y)), fast::ps(fast::flush4(z))))));
    }
    V nmsub(const V& a, const V& b, const V& c) const { // -fma(a, b, -c)
        const __m128i x = w(a), y = w(b), z = w(c);
        if (fast::any_nan(x) || fast::any_nan(y) || fast::any_nan(z)) return slow.nmsub(a, b, c);
        const __m128 t = _mm_fmadd_ps(fast::ps(fast::flush4(x)), fast::ps(fast::flush4(y)), fast::ps(_mm_xor_si128(fast::flush4(z), fast::sign4())));
        return fast::store(fast::flush4(_mm_xor_si128(fast::pi(t), fast::sign4())));
    }
    V min(const V& a, const V& b) const { return fast::store(fast::pi(_mm_min_ps(fast::ps(fast::flush4(w(a))), fast::ps(fast::flush4(w(b)))))); }
    V max(const V& a, const V& b) const { return fast::store(fast::pi(_mm_max_ps(fast::ps(fast::flush4(w(a))), fast::ps(fast::flush4(w(b)))))); }
};
V zxy(const V& v) { return {v[2], v[0], v[1], v[3]}; } // mask 8212BCB0
V yzx(const V& v) { return {v[1], v[2], v[0], v[3]}; } // mask 8212BCC0
V splat(std::uint32_t w) { return {w, w, w, w}; }
V row(const JointWords& j, unsigned byte) { return {j[byte / 4], j[byte / 4 + 1], j[byte / 4 + 2], j[byte / 4 + 3]}; }
void put(JointWords& j, unsigned byte, const V& v) { for (unsigned i = 0; i < 4; ++i) j[byte / 4 + i] = v[i]; }
V rrow(const ReactionWords& r, unsigned byte) { return {r[byte / 4], r[byte / 4 + 1], r[byte / 4 + 2], r[byte / 4 + 3]}; }
void rput(ReactionWords& r, unsigned byte, const V& v) { for (unsigned i = 0; i < 4; ++i) r[byte / 4 + i] = v[i]; }
V merge_low(const V& a, const V& b) { return {a[2], b[2], a[3], b[3]}; } // vmrglw
V bounds(const V& a, const V& b) { return {a[2], a[3], b[3], b[3]}; }    // vperm mask 8212BDA0

void validate(const JointOps& o) {
    if (!o.vector.add || !o.vector.multiply || !o.vector.fused_multiply_add || !o.negative_multiply_subtract ||
        !o.vector_min || !o.vector_max)
        throw std::invalid_argument("Incomplete joint numerical backend");
}

std::uint32_t flush(std::uint32_t w) { return (w & 0x7F800000u) == 0 ? w & 0x80000000u : w; }
std::uint32_t ref_min(std::uint32_t a, std::uint32_t b) { return f(flush(a)) < f(flush(b)) ? flush(a) : flush(b); }
std::uint32_t ref_max(std::uint32_t a, std::uint32_t b) { return f(flush(a)) > f(flush(b)) ? flush(a) : flush(b); }
std::uint32_t host_min(std::uint32_t a, std::uint32_t b) { return f(a) < f(b) ? a : b; }
std::uint32_t host_max(std::uint32_t a, std::uint32_t b) { return f(a) > f(b) ? a : b; }
float rust_nmsub(float a, float b, float c) { return std::fma(-a, b, c); }
float host_add(float a, float b) { return a + b; }
float host_mul(float a, float b) { return a * b; }
float host_fma(float a, float b, float c) { return std::fma(a, b, c); }
// The reference backend exactly (its function pointers): the passes may then use SimdOp.
bool simd_reference(const JointOps& o) {
    if (!fast::active()) return false;
    static const JointOps r = reference_joint_candidate();
    return o.vector.add == r.vector.add && o.vector.multiply == r.vector.multiply && o.vector.fused_multiply_add == r.vector.fused_multiply_add &&
           o.negative_multiply_subtract == r.negative_multiply_subtract && o.vector_min == r.vector_min && o.vector_max == r.vector_max;
}
// Shared tail: joint 82AE2D4C..2E40, drive 82AE2FE0..30D4 (same operations).
template <class O>
void apply_changes(const O& op, const JointWords& j, ReactionWords& a, ReactionWords& b, const V& arm_a, const V& arm_b,
                   const V& lin_a, const V& lin_b, const V& ang_a, const V& ang_b, JointTrace& t) {
    const V zero{};
    // World impulses from the change columns (zero addend first).
    const V& dl = t.linear_change; const V& da = t.angular_change;
    t.linear_world = op.madd(row(j, 224), splat(dl[2]), op.madd(row(j, 208), splat(dl[1]), op.madd(row(j, 192), splat(dl[0]), zero)));
    t.angular_world = op.madd(row(j, 272), splat(da[2]), op.madd(row(j, 256), splat(da[1]), op.madd(row(j, 240), splat(da[0]), zero)));
    // 82AE2DD4..2DF0: linear reactions; inverse masses in +288.w and +336.w.
    rput(a, 0, op.madd(t.linear_world, splat(j[288 / 4 + 3]), lin_a));
    rput(b, 0, op.nmsub(t.linear_world, splat(j[336 / 4 + 3]), lin_b));
    // 82AE2DE0..2DF8: torques = angular impulse + arm x linear impulse.
    const V& jl = t.linear_world;
    t.torque_a = op.nmsub(zxy(arm_a), yzx(jl), op.madd(yzx(arm_a), zxy(jl), t.angular_world));
    t.torque_b = op.nmsub(zxy(arm_b), yzx(jl), op.madd(yzx(arm_b), zxy(jl), t.angular_world));
    // 82AE2E0C..2E40: angular reactions through the inverse inertia columns.
    const V& ta = t.torque_a; const V& tb = t.torque_b;
    rput(a, 32, op.madd(row(j, 320), splat(ta[2]), op.madd(row(j, 304), splat(ta[1]), op.madd(row(j, 288), splat(ta[0]), ang_a))));
    rput(b, 32, op.nmsub(row(j, 368), splat(tb[2]), op.nmsub(row(j, 352), splat(tb[1]), op.nmsub(row(j, 336), splat(tb[0]), ang_b))));
}

template <class O>
JointTrace joint_iteration(const O& op, JointWords& j, ReactionWords& a, ReactionWords& b) {
    JointTrace t;
    const V lin_a = rrow(a, 0), lin_b = rrow(b, 0), ang_a = rrow(a, 32), ang_b = rrow(b, 32);
    const V arm_a = row(j, 0), arm_b = row(j, 16);
    // 82AE2C08..2C98: point velocities through the zxy/yzx cross product.
    const V rel_ang = op.sub(ang_b, ang_a);                                        // v45
    t.point_a = op.nmsub(zxy(ang_a), yzx(arm_a), op.madd(yzx(ang_a), zxy(arm_a), lin_a)); // v22
    t.point_b = op.nmsub(zxy(ang_b), yzx(arm_b), op.madd(yzx(ang_b), zxy(arm_b), lin_b)); // v8
    t.relative_angular = rel_ang;
    const V old_lin = row(j, 32), old_ang = row(j, 48);
    // 82AE2CA0..2CC0: angular candidate = old + col80*w.x + col112*w.y + col144*w.z.
    const V ang_cand = op.madd(row(j, 144), splat(rel_ang[2]),
                         op.madd(row(j, 112), splat(rel_ang[1]),
                           op.madd(row(j, 80), splat(rel_ang[0]), old_ang)));
    t.relative_point = op.sub(t.point_b, t.point_a);                               // v40
    const V& rp = t.relative_point;
    const V lin_cand = op.madd(row(j, 128), splat(rp[2]),
                         op.madd(row(j, 96), splat(rp[1]),
                           op.madd(row(j, 64), splat(rp[0]), old_lin)));
    t.angular_candidate = ang_cand; t.linear_candidate = lin_cand;
    // 82AE2C90..2CAC: angular limits from packed W lanes; Z bound duplicated.
    const V ang_high = bounds(merge_low(row(j, 128), row(j, 144)), row(j, 176));
    const V ang_low = bounds(merge_low(row(j, 96), row(j, 112)), row(j, 160));
    // 82AE2CCC..2D04: impulse = max(low + c, 0) + min(high + c, 0).
    const V zero{};
    t.angular_impulse = op.add(op.max(op.add(ang_low, ang_cand), zero), op.min(op.add(ang_high, ang_cand), zero));
    t.angular_change = op.sub(t.angular_impulse, old_ang);
    put(j, 48, t.angular_impulse);
    t.linear_impulse = op.add(op.max(op.add(row(j, 160), lin_cand), zero), op.min(op.add(row(j, 176), lin_cand), zero));
    t.linear_change = op.sub(t.linear_impulse, old_lin);
    put(j, 32, t.linear_impulse);
    apply_changes(op, j, a, b, arm_a, arm_b, lin_a, lin_b, ang_a, ang_b, t);
    return t;
}

template <class O>
JointTrace drive_iteration(const O& op, DriveWords& j, ReactionWords& a, ReactionWords& b) {
    JointTrace t;
    const V lin_a = rrow(a, 0), lin_b = rrow(b, 0), ang_a = rrow(a, 32), ang_b = rrow(b, 32);
    const V arm_a = row(j, 0), arm_b = row(j, 16);
    // 82AE2EB8..2F6C: same point velocities and relative corrections as joints.
    const V rel_ang = op.sub(ang_b, ang_a);                                        // v52
    t.point_a = op.nmsub(zxy(ang_a), yzx(arm_a), op.madd(yzx(ang_a), zxy(arm_a), lin_a)); // v18
    t.point_b = op.nmsub(zxy(ang_b), yzx(arm_b), op.madd(yzx(ang_b), zxy(arm_b), lin_b)); // v3
    t.relative_angular = rel_ang;
    const V old_lin = row(j, 32), old_ang = row(j, 48);
    // 82AE2F44..2F68: symmetric limits from W lanes, and their negations (0 - lim).
    const V lin_limit = bounds(merge_low(row(j, 96), row(j, 112)), row(j, 160));  // v49
    const V ang_limit = bounds(merge_low(row(j, 128), row(j, 144)), row(j, 176));  // v48
    const V zero{};
    const V lin_negative = op.sub(zero, lin_limit), ang_negative = op.sub(zero, ang_limit);
    t.relative_point = op.sub(t.point_b, t.point_a);                               // v46
    const V& rp = t.relative_point;
    // 82AE2F54..2F7C angular response; 82AE2F84..2F94 linear response.
    const V ang_resp = op.madd(row(j, 144), splat(rel_ang[2]), op.madd(row(j, 112), splat(rel_ang[1]),
                         op.madd(row(j, 80), splat(rel_ang[0]), old_ang)));
    const V lin_resp = op.madd(row(j, 128), splat(rp[2]), op.madd(row(j, 96), splat(rp[1]),
                         op.madd(row(j, 64), splat(rp[0]), old_lin)));
    // Candidates: response * old.w (softness) + target (+176 angular, +160 linear).
    t.angular_candidate = op.madd(ang_resp, splat(old_ang[3]), row(j, 176));
    t.linear_candidate = op.madd(lin_resp, splat(old_lin[3]), row(j, 160));
    // 82AE2F90..2FB0: max(min(c, lim), -lim).
    t.angular_impulse = op.max(op.min(t.angular_candidate, ang_limit), ang_negative); // v43
    t.angular_change = op.sub(t.angular_impulse, old_ang);                            // v42
    t.linear_impulse = op.max(op.min(t.linear_candidate, lin_limit), lin_negative);   // v8
    t.linear_change = op.sub(t.linear_impulse, old_lin);                              // v40
    // 82AE2FB8..2FC8: vsel with mask 8212BCA0 keeps each accumulator's old W lane.
    put(j, 32, {t.linear_impulse[0], t.linear_impulse[1], t.linear_impulse[2], old_lin[3]});
    put(j, 48, {t.angular_impulse[0], t.angular_impulse[1], t.angular_impulse[2], old_ang[3]});
    apply_changes(op, j, a, b, arm_a, arm_b, lin_a, lin_b, ang_a, ang_b, t);
    return t;
}

} // namespace

JointOps reference_joint_candidate() {
    const auto c = reference_contact_candidate();
    return {c.vector, c.negative_multiply_subtract, ref_min, ref_max};
}
JointOps rust_policy_joint_candidate() { return {{host_add, host_mul, host_fma}, rust_nmsub, host_min, host_max}; }

JointTrace joint_iteration_candidate(JointWords& j, ReactionWords& a, ReactionWords& b, JointOps backend) {
    validate(backend);
    return joint_iteration(Op{backend}, j, a, b);
}

JointTrace drive_iteration_candidate(DriveWords& j, ReactionWords& a, ReactionWords& b, JointOps backend) {
    validate(backend);
    return drive_iteration(Op{backend}, j, a, b);
}

void solve_joint_pass(std::span<JointConstraint> joints, std::span<ReactionWords> reactions, JointOps backend) {
    validate(backend);
    for (const auto& c : joints)
        if (c.reaction_a == c.reaction_b || c.reaction_a >= reactions.size() || c.reaction_b >= reactions.size())
            throw std::invalid_argument("Joint reaction bindings must be distinct and in range");
    if (simd_reference(backend)) {
        const SimdOp op{Op{backend}};
        for (auto& c : joints) joint_iteration(op, c.words, reactions[c.reaction_a], reactions[c.reaction_b]);
        return;
    }
    for (auto& c : joints) joint_iteration_candidate(c.words, reactions[c.reaction_a], reactions[c.reaction_b], backend);
}
void solve_drive_pass(std::span<DriveConstraint> drives, std::span<ReactionWords> reactions, JointOps backend) {
    validate(backend);
    for (const auto& c : drives)
        if (c.reaction_a == c.reaction_b || c.reaction_a >= reactions.size() || c.reaction_b >= reactions.size())
            throw std::invalid_argument("Drive reaction bindings must be distinct and in range");
    if (simd_reference(backend)) {
        const SimdOp op{Op{backend}};
        for (auto& c : drives) drive_iteration(op, c.words, reactions[c.reaction_a], reactions[c.reaction_b]);
        return;
    }
    for (auto& c : drives) drive_iteration_candidate(c.words, reactions[c.reaction_a], reactions[c.reaction_b], backend);
}
}
