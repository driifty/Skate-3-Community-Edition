#pragma once
// TU3 KnownAir grind air assist for the deck viewer (Skate 3 Xbox 360 TU3, Easy), ported from the TU3 listing
// (research/private/tu3: feature_dis.py over tu3-mapped.bin, base 82000000; names from symbols/names.tsv). The
// Rust reference (skate-core physics/grind_air.rs, skate-game skeleton_grind_air.rs) was read only for orientation;
// no arithmetic or setting comes from it (its tip geometry reads DeckFrontEndSize / DeckFrontEndAngle where TU3
// reads physicsdeck Hash_49F429AE2E66F063 / Hash_00E949F6D567BB10, and it limits by max x reciprocal where TU3 uses
// fdivs).
//
//   GrindAirAdjust (PhysicalPlayerHiLOD+1900, 2720 bytes; ctor 82D71138, KnownAir+52):
//     Start            82D34FE8  KnownAir Enter 82D3544C when the selector locks a grind (selector 9653): the grind
//                                primitive (selector 2944 / 2960, written by the acquisition 82D6AA50) and the
//                                landing orientation (selector 9568 -> 82C21930 output) become GrindAirAdjustIn;
//                                +288 started; the histories reset; Settings 82D72B40.
//     activation                 KnownAir Update 82D35D28: +289 = +288 when KnownAir+212 latches (known_air.hpp).
//     reset                      KnownAir Exit 82D35978: +288 = +289 = 0.
//     UpdateGrindAdjust 82D712E0 Skeleton::ProcessData -> UpdateGrindAirAdjust 82BDCFB0 (Processed2476 bit 8 clear):
//       82D718F8 the grind frames, ProjectPoints 82D71430 (NumFramesToTest frames of the board under the angular
//       velocity, gravity and StompAccelerationAdjust; CalculateAngleBetweenDeckZandGrind 82D71F40 per frame),
//       SelectContactPoint 82D721A0, SelectGrind 82D723D0 (IsThisGrindTypeWithinRange 82D724E8), then the offset
//       82D72610 and UpdateAngle 82D72810 (82D71D50 roll to the target orientation, 82D71BB0 deck pitch). +290 =
//       the output's valid byte (KnownAir's targeting-grind foot collision disable, 82D35D38).
//   Skeleton (ProcessData 82BD8918):
//     UpdateGrindAirAdjust 82BDCFB0 the output -> the board offset transform Skeleton+15696..15759, both
//                                   timers 15 (Skeleton+16392 / 16400, 820BD16C) and "set this tick" (+16389 / 16396).
//     UpdateSkateboardOffsetTransform 82BDD630 blends the offset towards identity by ((t-1)/t)^2 (translation y on its
//                                   own timer), re-orthonormalizes it, decrements the timers, and while a timer runs
//                                   applies it to drive frame 0 (Skeleton12624, the animated board KnownAir's
//                                   hook follows, 82BDE634) and to the four IK targets (SkeletonIK::AddOffsetTransform
//                                   82BF1C68 on SkeletonIK864..1119).
//     reset 82BE3508 (TeleportPlayerNow 82DB8D30): identity, translation 0, timers and flags 0.
// Arithmetic: native VMX operation order; std::fma for vmaddfp / vnmsubfp / fmadds; vrefp / vrsqrtefp estimates are
// the project's HOST IEEE stand-ins with the listing's refinements (anim::input). Not hardware verified.
#include "known_air.hpp" // math::wrap_angle_8258db98 (Math::Angle::Normalize, checked against 8258DB98)
#include "skeleton_root.hpp"
#include "skate3/anim/input/native_math.hpp"
#include "skate3/anim/stock_collections.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <stdexcept>

namespace skate3::viewer::reference::grind_air {

namespace detail {
inline V4 sub4(const V4& a, const V4& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2], a[3] - b[3]}; }
inline V4 add4(const V4& a, const V4& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2], a[3] + b[3]}; }
inline V4 mul4(const V4& a, float s) { return {a[0] * s, a[1] * s, a[2] * s, a[3] * s}; }
inline V4 neg4(const V4& a) { return {-a[0], -a[1], -a[2], -a[3]}; } // vxor with the sign mask
inline float fsel(float test, float nonnegative, float negative) { return test >= 0.f ? nonnegative : negative; }
// vmulfp a * b.yzxw, vnmsubfp a.yzxw * b from it, vpermwi 99 (every cross product in these functions).
inline V4 cross(const V4& a, const V4& b) {
    V4 t{};
    for (std::size_t k = 0; k < 3; ++k) t[k] = std::fma(-a[(k + 1) % 3], b[k], a[k] * b[(k + 1) % 3]);
    return {t[1], t[2], t[0], std::fma(-a[3], b[3], a[3] * b[3])};
}
// vmsum3fp, vrsqrtefp + two refinements; length 0 when the square is 0 (vcmpeqfp / vsel).
inline float length(const V4& v) {
    const float s = dot3(v, v);
    return s == 0.f ? 0.f : s * inverse_length_squared(s, 2);
}
// ... and the unit vector only when that length exceeds 830BD350 (1e-6, from 82181A88), else zero.
inline V4 unit_or_zero(const V4& v) {
    const float s = dot3(v, v), r = inverse_length_squared(s, 2);
    const float l = s == 0.f ? 0.f : s * r;
    return l > bits(0x358637BDu) ? mul4(v, r) : V4{};
}
// The same normalize without the zero / epsilon selects (82BDD0C0.., 82BDD848..).
inline V4 unit_unchecked(const V4& v) { return mul4(v, inverse_length_squared(dot3(v, v), 2)); }
// vrefp + two refinements (82D72674..84).
inline float reciprocal(float value) {
    float r = anim::input::reciprocal_estimate(value);
    for (int i = 0; i < 2; ++i) r = std::fma(r, std::fma(-r, value, 1.f), r);
    return r;
}
// row x [R0; R1; R2]: fma(r.z, R2, fma(r.y, R1, r.x * R0)) per lane (the frame products of 82D71430, 82BDCFB0,
// 82BDD630 and 82BF1C68).
inline V4 row_times(const V4& r, const V4& a0, const V4& a1, const V4& a2) {
    V4 out{};
    for (std::size_t i = 0; i < 4; ++i) out[i] = std::fma(r[2], a2[i], std::fma(r[1], a1[i], r[0] * a0[i]));
    return out;
}
// The axis-angle rows built inline with the 822FB890 permute (lane 0 of the first, lane 1 of the second, lane 0 again
// in lanes 2 / 3) and vrlimi lane 2: 82D71604..74, 82BDD13C..1DC, 82BDD1E4..27C, 82BDD284..354.
inline std::array<V4, 3> axis_angle_rows(const V4& axis, float s, float c) {
    const float x = axis[0], y = axis[1], z = axis[2], k = 1.f - c;
    const float kx = k * x, ky = k * y, kz = k * z, sx = s * x, sy = s * y, sz = s * z;
    const float r00 = std::fma(kx, x, c), r01 = std::fma(kx, y, sz), r02 = kx * z - sy;
    const float r10 = ky * x - sz, r11 = std::fma(ky, y, c), r12 = std::fma(ky, z, sx);
    const float r20 = std::fma(kz, x, sy), r21 = kz * y - sx, r22 = std::fma(kz, z, c);
    return {{{r00, r01, r02, r00}, {r10, r11, r12, r10}, {r20, r21, r22, r20}}};
}
// Math::AngleBetweenVectors 8296EC98: both squares above 8209BE90 (1e-4), one refinement each, clamped acos
// (XMVectorACos 82453298 = the ported native_acos: pi/2 - the 822F9820..40 inverse-sine polynomial), 2pi minus it
// when (a x b) . axis is negative.
inline float angle_between(const V4& a, const V4& b, const V4& axis) {
    const float qa = dot3(a, a), qb = dot3(b, b);
    if (!(qa > bits(0x38D1B717u)) || !(qb > bits(0x38D1B717u))) return 0.f;
    const V4 an = mul4(a, inverse_length_squared(qa, 1)), bn = mul4(b, inverse_length_squared(qb, 1));
    const float angle = native_acos(std::fmin(std::fmax(dot3(an, bn), -1.f), 1.f));
    return 0.f > dot3(cross(an, bn), axis) ? bits(0x40C90FDBu) - angle : angle;
}
} // namespace detail

// One grind type (GrindAirAdjust+0, 20 bytes each, Settings 82D72B40).
struct GrindType {
    float angle_0{}, range_4{}, max_distance_8{}, yaw_assist_12{};
    std::int32_t contact_16{}; // index into the five contact points
};
// GrindAirAdjust Settings 82D72B40 (also run by the ctor and by every Start). GlobalAttributeCollection
// (830CFDA4) +168 = physics_grinds_air (class 1CFB42E0240B5B72), +148 = physicsdeck (9ED291A274453FC0), +220 =
// physicstrucks (AF781D7B614DAB50), instance "default".
struct Settings {
    std::int32_t frames_2704{};             // NumFramesToTest (+8)
    std::array<GrindType, 7> types_0{};     // 0 / 3 boardslide (centre), 1 nose tip, 2 tail tip, 4 50-50, 5 / 6 5-0
    std::array<V4, 5> contact_points_1072{}; // deck-local: centre, nose tip, front truck, back truck, tail tip
    float stomp_4{}, max_offset_12{}, max_offset_delta_16{}, max_angle_delta_36{};
    static Settings load(const anim::StockCollections& d) {
        const auto air = [&](const char* name) { return d.real("physics_grinds_air", "default", name); };
        Settings s;
        s.frames_2704 = static_cast<std::int32_t>(d.integer("physics_grinds_air", "default", "NumFramesToTest"));
        // ProjectPoints stores 12 frames (304..1071) and 12 x 5 points (1152..2111); SelectGrind reads the per-frame
        // heading at the grind type index 0..6 (82D7245C), written only for frames below NumFramesToTest.
        if (s.frames_2704 < 7 || s.frames_2704 > 12) throw std::runtime_error("physics_grinds_air NumFramesToTest outside 7..12");
        const float half = d.real("physicsdeck", "default", "DeckMidLength") * bits(0x3F000000u);        // 82D72BD4
        const float tip = d.real("physicsdeck", "default", "Hash_49F429AE2E66F063") * air("TipOffsetFraction"); // 82D72C20
        // 82D72C64..CE4: XMVectorSin 824531C8 (anim::input::native_sin) of Hash_00E949F6D567BB10 x 8206D110 (pi / 180).
        const float tip_y = anim::input::native_sin(d.real("physicsdeck", "default", "Hash_00E949F6D567BB10") * bits(0x3C8EFA35u)) * tip;
        const float tip_z = tip + half;
        const float truck_y = d.real("physicstrucks", "default", "TruckYPos");
        const float truck_z = std::fma(d.real("physicsdeck", "default", "DeckMidLength"), bits(0x3F000000u),
                                       d.real("physicstrucks", "default", "TruckZPosFront")); // 82D72D9C / 82D72F14
        s.contact_points_1072 = {V4{}, V4{0.f, tip_y, tip_z, 0.f}, V4{0.f, truck_y, truck_z, 0.f}, V4{0.f, truck_y, -truck_z, 0.f},
                                 V4{0.f, tip_y, -tip_z, 0.f}};
        const float right = bits(0x42B40000u); // 82256FD8: 90
        const float tip_range = air("AngleRangeTipSlide"), tip_distance = air("MaxDistTipSlide") * truck_z,
                    tip_yaw = air("AngleYAssistTipSlide"), board_yaw = air("AngleYAssistBoardSlide"),
                    five_range = air("AngleRange5_0"), five_distance = air("MaxDist5_0") * truck_z, five_yaw = air("AngleYAssist5_0");
        s.types_0 = {GrindType{right, right, truck_z, board_yaw, 0},
                     GrindType{right, tip_range, tip_distance, tip_yaw, 1},
                     GrindType{right, tip_range, tip_distance, tip_yaw, 4},
                     GrindType{right, air("AngleRangeBoardSlide"), air("MaxDistBoardSlide") * truck_z, board_yaw, 0},
                     GrindType{0.f, air("AngleRange50_50"), air("MaxDist50_50") * truck_z, air("AngleYAssist50_50"), 2},
                     GrindType{0.f, five_range, five_distance, five_yaw, 2},
                     GrindType{0.f, five_range, five_distance, five_yaw, 3}};
        s.stomp_4 = air("StompAccelerationAdjust");
        s.max_offset_12 = air("MaxOffsetDist");
        s.max_offset_delta_16 = air("MaxOffsetDeltaPerFrame");
        s.max_angle_delta_36 = air("MaxAngleDeltaPerFrame");
        return s;
    }
};

// GrindAirAdjustIn as consumed: the primitive (+160 / +176) and the landing orientation's boardslide / tipslide /
// backslash directions (+224 / +240 / +256). Start also copies +32 / +36 bit 31 of the primitive, the orientation
// kind / garbage byte (+208 / +212) and its high side (+272); no GrindAirAdjust routine reads them.
struct Target {
    V4 start_160{}, end_176{}, boardslide_224{}, tipslide_240{}, backslash_256{};
};
// The ProcessedPhysIn fields read (GrindAirAdjust+144), at ProcessData (late in ProcessInput 82DB5318).
struct Processed {
    Frame board_64 = kIdentity; // Processed64..127: the board X / Y / Z / position
    V4 velocity_400{}, up_544{}, angular_velocity_720{};
    std::uint32_t flags_2468{}, flags_2472{}, flags_2480{}, flags_2484{};
    float timestep_2604{};
};
// GrindAirAdjustOut (the caller's stack, 82BDCFB0 r1+160). +49 / +52 (the 2484 bit 15 / 2644 spin branch of
// 82BDCFD8..D008) are never written as 1 / at all by 82D712E0 and its callees: that branch is dead in TU3.
struct Out {
    V4 axis_0{}, offset_16{}, angles_32{};
    bool valid_48{};
};
struct State {
    bool started_288{}, active_289{}, adjusting_290{};
    Target target{};
    std::array<Frame, 12> frames_304{};                  // the projected board frames
    std::array<std::array<V4, 5>, 12> points_1152{};     // the contact points in each frame
    std::array<V4, 5> contact_2128{}, projected_2208{}, correction_2288{};
    std::array<float, 5> time_2368{}, distance_2388{};
    std::array<float, 12> heading_2408{};                // CalculateAngleBetweenDeckZandGrind per frame (degrees)
    Frame grind_2464 = kIdentity;    // unit(up x rail), unit(rail x (up x rail)), rail, 0 (82D718F8)
    Frame velocity_2528 = kIdentity; // unit(velocity x rail), the same normal, rail, 0
    V4 offset_delta_2592{}, offset_2608{}, angle_delta_2624{}, angles_2640{};
    bool selected_2672{};
    std::int32_t contact_2676{}, type_2680{}, previous_type_2684{};
    float heading_2688{}, roll_degrees_2692{}, yaw_change_2696{}, first_contact_time_2700{};
};

// 82D34FE8 (the settings refresh 82D72B40 is Settings::load, constant data).
inline void start(State& s, const Target& target) {
    s.started_288 = true;
    s.target = target;
    s.offset_delta_2592 = s.offset_2608 = s.angle_delta_2624 = s.angles_2640 = V4{};
    s.selected_2672 = false;
    s.contact_2676 = s.type_2680 = s.previous_type_2684 = -1;
}

// 82D718F8.
inline void grind_frames(State& s, const Processed& p) {
    using namespace detail;
    const V4 rail = unit_or_zero(sub4(s.target.end_176, s.target.start_160));
    const V4 side = cross(p.up_544, rail);
    const V4 normal = unit_or_zero(cross(rail, side));
    s.grind_2464 = {unit_or_zero(side), normal, rail, V4{}};
    s.velocity_2528 = {unit_or_zero(cross(p.velocity_400, rail)), normal, rail, V4{}};
}

// CalculateAngleBetweenDeckZandGrind 82D71F40: the nose - tail direction of frame `k` in the grind's plane, against
// the rail (folded to the forward half), signed by the side, in degrees and negated.
inline float deck_z_to_grind(const State& s, std::size_t k) {
    using namespace detail;
    const V4& n = s.grind_2464[1];
    const V4& rail = s.grind_2464[2];
    const V4 d = sub4(s.points_1152[k][1], s.points_1152[k][4]);
    const float along = dot3(n, d);
    V4 u = unit_or_zero(sub4(d, mul4(n, along)));
    if (!(dot3(u, rail) >= 0.f)) u = neg4(u);
    float angle = std::fabs(native_acos(std::fmin(std::fmax(dot3(u, rail), -1.f), 1.f)));
    if (!(angle <= bits(0x42B40000u))) angle = bits(0x43340000u) - angle; // radians against 90 / 180: never taken
    const double sign = 0.f > dot3(n, cross(u, rail)) ? -1.0 : 1.0; // 822F8718 / 822F8708, frsp
    return -((static_cast<float>(sign) * angle) * bits(0x42652EE1u));
}

// ProjectPoints 82D71430.
inline void project_points(State& s, const Settings& st, const Processed& p) {
    using namespace detail;
    const float dt = p.timestep_2604;
    const V4& w = p.angular_velocity_720;
    const float speed = length(w);
    s.frames_304[0] = p.board_64;
    // Per frame: velocity += up x (stomp x dt) + (0, dt x 822F8B40 (-9.8), 0).
    const float stomp_step = st.stomp_4 * dt, gravity_step = dt * bits(0xC11CCCCDu);
    V4 step{};
    for (std::size_t i = 0; i < 4; ++i) step[i] = std::fma(p.up_544[i], stomp_step, i == 1 ? gravity_step : 0.f);
    std::array<V4, 3> rows{kIdentity[0], kIdentity[1], kIdentity[2]}; // 82139A10..30 below 82098D0C
    if (!(speed < bits(0x37800000u))) {
        const float inverse = 1.f / speed; // fdivs
        const auto [sine, cosine] = sin_cos(dt * speed); // XMVectorSinCos 82473A08
        rows = axis_angle_rows(mul4(w, inverse), sine, cosine);
    }
    V4 velocity = p.velocity_400;
    for (std::int32_t i = 1; i < st.frames_2704; ++i) {
        const Frame& previous = s.frames_304[static_cast<std::size_t>(i - 1)];
        Frame& next = s.frames_304[static_cast<std::size_t>(i)];
        for (std::size_t a = 0; a < 3; ++a) next[a] = row_times(previous[a], rows[0], rows[1], rows[2]);
        velocity = add4(velocity, step);
        for (std::size_t l = 0; l < 4; ++l) next[3][l] = std::fma(velocity[l], dt, previous[3][l]);
    }
    for (std::int32_t k = 0; k < st.frames_2704; ++k) {
        const auto frame = static_cast<std::size_t>(k);
        for (std::size_t j = 0; j < 5; ++j) s.points_1152[frame][j] = transform_point(s.frames_304[frame], st.contact_points_1072[j]);
        s.heading_2408[frame] = deck_z_to_grind(s, frame);
    }
}

// SelectContactPoint 82D721A0: the first frame each contact point crosses the grind plane (normal 2544 through the
// primitive start), the interpolated contact, its projection on the rail and the correction to it.
inline void select_contact_point(State& s, const Settings& st) {
    using namespace detail;
    float first = static_cast<float>(st.frames_2704);
    const V4& n = s.velocity_2528[1];
    const V4& rail = s.velocity_2528[2];
    const V4& start = s.target.start_160;
    for (std::size_t j = 0; j < 5; ++j) {
        s.time_2368[j] = -1.f;
        s.distance_2388[j] = 0.f;
        for (std::int32_t i = 1; i < st.frames_2704; ++i) {
            const V4& current = s.points_1152[static_cast<std::size_t>(i)][j];
            const V4& previous = s.points_1152[static_cast<std::size_t>(i - 1)][j];
            const float now = dot3(n, sub4(current, start)), before = dot3(n, sub4(previous, start));
            if (!(before * now < 0.f)) continue;
            const float fraction = std::fabs(before / (before - now));
            const float time = static_cast<float>(i - 1) + fraction;
            s.time_2368[j] = time;
            V4 contact{};
            for (std::size_t l = 0; l < 4; ++l) contact[l] = std::fma(previous[l], 1.f - fraction, current[l] * fraction);
            s.contact_2128[j] = contact;
            const float along = dot3(sub4(contact, start), rail);
            V4 projected{};
            for (std::size_t l = 0; l < 4; ++l) projected[l] = std::fma(rail[l], along, start[l]);
            s.projected_2208[j] = projected;
            s.correction_2288[j] = sub4(projected, contact);
            first = fsel(first - time, time, first);
            s.distance_2388[j] = length(s.correction_2288[j]);
            break;
        }
    }
    s.first_contact_time_2700 = first;
}

// IsThisGrindTypeWithinRange 82D724E8.
inline bool within_range(const State& s, const Settings& st, std::int32_t type) {
    const GrindType& g = st.types_0[static_cast<std::size_t>(type)];
    // The comparisons keep the listing's branch senses (fcmpu bge / ble / bgt, NaN falling through).
    if (type == 4) { // 50-50: both trucks within 82060C50 (2) frames unless the first is 82257308 (4) or more away
        const float front = s.time_2368[2], back = s.time_2368[3];
        if (!(detail::fsel(front - back, back, front) >= bits(0x40800000u)) && !(std::fabs(front - back) <= bits(0x40000000u))) return false;
    } else if (!(s.first_contact_time_2700 >= bits(0x40A00000u)) && // 821F1790 (5), 82063B08 (3)
               std::fabs(s.first_contact_time_2700 - s.time_2368[static_cast<std::size_t>(g.contact_16)]) > bits(0x40400000u))
        return false;
    const float time = s.time_2368[static_cast<std::size_t>(g.contact_16)];
    if (time <= 0.f) return false;
    if (s.distance_2388[static_cast<std::size_t>(g.contact_16)] >= g.max_distance_8) return false;
    const auto frame = static_cast<std::int32_t>(time + bits(0x3F000000u)); // fctiwz
    return std::fabs(g.angle_0 - std::fabs(s.heading_2408[static_cast<std::size_t>(frame)])) < g.range_4;
}

// SelectGrind 82D723D0: Processed2484 bit 21 (IsDark) restricts to type 0, otherwise types 1..6 in order; the first
// in range below 5 wins; 5 / 6 keep the nearer contact; a boardslide (3) keeps a previous nose / tail tip (1 / 2) still
// in range. The stored heading is the per-frame heading at the TYPE index (82D7245C), as in TU3.
inline void select_grind(State& s, const Settings& st, const Processed& p) {
    const std::uint32_t dark = (p.flags_2484 >> 21) & 1u;
    for (std::int32_t k = 0; k < 7; ++k) {
        if (dark != (k == 0 ? 1u : 0u) || !within_range(s, st, k)) continue;
        std::int32_t type = k;
        if (type == 3 && (s.previous_type_2684 == 1 || s.previous_type_2684 == 2) && within_range(s, st, s.previous_type_2684))
            type = s.previous_type_2684;
        const GrindType& g = st.types_0[static_cast<std::size_t>(type)];
        const float heading = s.heading_2408[static_cast<std::size_t>(type)];
        if (!s.selected_2672 || !(s.distance_2388[static_cast<std::size_t>(g.contact_16)] >= s.distance_2388[static_cast<std::size_t>(s.contact_2676)])) {
            s.selected_2672 = true;
            s.heading_2688 = heading;
            s.contact_2676 = g.contact_16;
            s.type_2680 = type;
        }
        if (s.type_2680 < 5) return;
        k = type;
    }
}

// 82D72610: offset delta += correction / time (MaxOffsetDeltaPerFrame), offset += delta (MaxOffsetDist).
inline void update_offset(State& s, const Settings& st, Out& out) {
    using namespace detail;
    const auto c = static_cast<std::size_t>(s.contact_2676);
    const float r = reciprocal(s.time_2368[c]);
    V4 delta{};
    for (std::size_t l = 0; l < 4; ++l) delta[l] = std::fma(r, s.correction_2288[c][l], s.offset_delta_2592[l]);
    if (const float l = length(delta); !(l <= st.max_offset_delta_16)) delta = mul4(delta, st.max_offset_delta_16 / l);
    s.offset_delta_2592 = delta;
    V4 offset = add4(s.offset_2608, delta);
    if (const float l = length(offset); !(l <= st.max_offset_12)) offset = mul4(offset, st.max_offset_12 / l);
    s.offset_2608 = offset;
    out.offset_16 = mul4(offset, bits(0x3F800000u)); // 8231A844
    out.valid_48 = true;
}

// 82D71D50: the deck direction at the contact frame, in the plane across the rail, against the target landing
// orientation (boardslide folded to +-pi/2; nose tip negated, tip / backslash the nearer); 0 for types 4..6.
inline float roll_to_target(const State& s) {
    using namespace detail;
    const auto c = static_cast<std::size_t>(s.contact_2676);
    const auto frame = static_cast<std::size_t>(static_cast<std::int32_t>(s.time_2368[c] + bits(0x3F000000u)));
    const V4& rail = s.grind_2464[2];
    const V4 d = sub4(s.points_1152[frame][1], s.points_1152[frame][4]);
    const float along = dot3(rail, d);
    V4 u = unit_or_zero(sub4(d, mul4(rail, along)));
    const auto type = static_cast<std::uint32_t>(s.type_2680);
    if (type > 3u) return 0.f;
    if (type == 0u || type == 3u) {
        float a = known_air::math::wrap_angle_8258db98(angle_between(u, s.target.boardslide_224, rail));
        if (!(a <= bits(0x3FC90FDBu))) a -= bits(0x40490FDBu); // 822538BC pi/2, 82060C44 pi
        if (!(a >= bits(0xBFC90FDBu))) a += bits(0x40490FDBu); // 822F8924 -pi/2
        return a;
    }
    if (type == 1u) u = neg4(u);
    const float tip = known_air::math::wrap_angle_8258db98(angle_between(u, s.target.tipslide_240, rail));
    const float backslash = known_air::math::wrap_angle_8258db98(angle_between(u, s.target.backslash_256, rail));
    return std::fabs(tip) >= std::fabs(backslash) ? backslash : tip;
}

// 82D71BB0: the board X against X minus its grind-normal component (subtracted from every lane, as in TU3), about the
// board Z, wrapped to +-pi (82139A60 / 82139A50) and x 820997B8 (0.9) when that unit's square exceeds 0.9.
inline float deck_pitch(const State& s, const Processed& p) {
    using namespace detail;
    const V4& x = p.board_64[0];
    const float along = dot3(x, s.grind_2464[1]);
    const V4 u = unit_or_zero(V4{x[0] - along, x[1] - along, x[2] - along, x[3] - along});
    if (!(dot3(u, u) > bits(0x3F666666u))) return 0.f;
    const float turns = angle_between(x, u, p.board_64[2]) * bits(0x3E22F983u);
    const float fraction = turns - std::floor(turns);
    return ((fraction - (fraction > 0.5f ? 1.f : 0.f)) * bits(0x40C90FDBu)) * bits(0x3F666666u);
}

// UpdateAngle 82D72810.
inline void update_angle(State& s, const Settings& st, const Processed& p, Out& out) {
    using namespace detail;
    out.axis_0 = s.grind_2464[2];
    const GrindType& g = st.types_0[static_cast<std::size_t>(s.type_2680)];
    const float maximum = st.max_angle_delta_36;
    const float target = s.heading_2688 > 0.f ? g.angle_0 : -g.angle_0;
    const float time = s.time_2368[static_cast<std::size_t>(s.contact_2676)];
    const float per_frame = (target - s.heading_2688) / time;
    s.yaw_change_2696 = time * per_frame;
    const auto clamp = [](float v, float limit) {
        const float lower = fsel(-limit - v, -limit, v);
        return fsel(limit - lower, lower, limit);
    };
    const float yaw = clamp(clamp(per_frame * g.yaw_assist_12, maximum) + s.angle_delta_2624[1] * bits(0x42652EE1u), maximum);
    s.angle_delta_2624[1] = yaw * bits(0x3C8EFA35u);
    const float roll = roll_to_target(s);
    s.roll_degrees_2692 = roll * bits(0x42652EE1u);
    const float maximum_radians = maximum * bits(0x3C8EFA35u);
    s.angle_delta_2624[0] = clamp(s.angle_delta_2624[0] + roll / time, maximum_radians);
    // 82D72A84 calls 82D71BB0 and drops it; the slide types (0 / 3 / 1 / 2) call it again for the Z delta.
    const auto type = s.type_2680;
    s.angle_delta_2624[2] = type == 0 || type == 3 || type == 1 || type == 2 ? deck_pitch(s, p) / time : 0.f;
    s.angles_2640 = add4(s.angles_2640, s.angle_delta_2624);
    out.angles_32 = s.angles_2640;
    out.valid_48 = true;
}

// UpdateGrindAdjust 82D712E0.
inline Out update(State& s, const Settings& st, const Processed& p) {
    Out out;
    if (s.active_289) {
        if ((p.flags_2480 & 0x0400'0000u) != 0u || (p.flags_2472 & 0x8000u) != 0u || (p.flags_2468 & 0x8u) != 0u) {
            s.offset_2608 = s.angles_2640 = V4{};
        } else {
            s.selected_2672 = false;
            s.previous_type_2684 = s.type_2680;
            s.time_2368.fill(-1.f); // 8216DEE0
            s.distance_2388.fill(0.f);
            grind_frames(s, p);
            project_points(s, st, p);
            select_contact_point(s, st);
            select_grind(s, st, p);
            if (s.selected_2672) {
                update_offset(s, st, out);
                update_angle(s, st, p, out);
            }
        }
    }
    s.adjusting_290 = out.valid_48;
    return out;
}

// Skeleton::UpdateGrindAirAdjust 82BDCFB0 (valid output): the offset transform
//   F = [M x Rs(angles.z about Skeleton12528, the physical board Z) x Rx(angles.x about the rail) x Ry(angles.y about
//        unit(rail x unit(up x rail))) x N] about the animated board position (Skeleton12672), translated by the
//        offset in animation space (offset x N),
// with M = Skeleton11920 (animation to world) and N = Skeleton11984 (world to animation) of the previous root update.
// Two discarded XMVectorSinCos calls (82BDD034 / 82BDD048) are omitted; 82BDD5FC..D610 writes the translation's y
// back to itself (the out struct at r1+208 now holds the translation).
inline Frame skeleton_offset(const Out& out, const Frame& animation_to_world, const Frame& world_to_animation,
                             const V4& physical_board_z_12528, const V4& board_position_12672) {
    using namespace detail;
    const V4& rail = out.axis_0;
    const V4 across = unit_unchecked(cross(kUp, rail));
    const V4 normal = unit_unchecked(cross(rail, across));
    const auto [sy, cy] = sin_cos(out.angles_32[1]);
    const auto ry = axis_angle_rows(normal, sy, cy);
    const auto [sx, cx] = sin_cos(out.angles_32[0]);
    const auto rx = axis_angle_rows(rail, sx, cx);
    const auto [sz, cz] = sin_cos(out.angles_32[2]);
    const auto rs = axis_angle_rows(physical_board_z_12528, sz, cz);
    std::array<V4, 3> x{};
    for (std::size_t i = 0; i < 3; ++i) {
        const V4 pr = row_times(animation_to_world[i], rs[0], rs[1], rs[2]);
        const V4 q = row_times(pr, rx[0], rx[1], rx[2]);
        const V4 w = row_times(q, ry[0], ry[1], ry[2]);
        x[i] = row_times(w, world_to_animation[0], world_to_animation[1], world_to_animation[2]);
    }
    V4 moved{};
    for (std::size_t l = 0; l < 4; ++l)
        moved[l] = std::fma(world_to_animation[2][l], out.offset_16[2],
                            std::fma(world_to_animation[1][l], out.offset_16[1], world_to_animation[0][l] * out.offset_16[0])) +
                   board_position_12672[l];
    // T(-p) x [X]: identity rows (1 / 0 lanes) through X, the translation -p x X.
    const V4 p = neg4(board_position_12672);
    std::array<V4, 3> y{};
    V4 back{};
    for (std::size_t l = 0; l < 4; ++l) {
        for (std::size_t r = 0; r < 3; ++r)
            y[r][l] = std::fma(r == 2 ? 1.f : 0.f, x[2][l], std::fma(r == 1 ? 1.f : 0.f, x[1][l], (r == 0 ? 1.f : 0.f) * x[0][l]));
        back[l] = std::fma(p[2], x[2][l], std::fma(p[1], x[1][l], std::fma(p[0], x[0][l], 0.f)));
    }
    // ... x T(offset + p): the e0 / e1 / e2 rows (vrlimi of 1.0) drop the w lanes of the rotation.
    const auto e = [](std::size_t a, std::size_t l) { return a == l ? 1.f : 0.f; };
    Frame f{};
    for (std::size_t l = 0; l < 4; ++l) {
        for (std::size_t r = 0; r < 3; ++r) f[r][l] = std::fma(y[r][2], e(2, l), std::fma(y[r][1], e(1, l), y[r][0] * e(0, l)));
        f[3][l] = std::fma(back[2], e(2, l), std::fma(back[1], e(1, l), std::fma(back[0], e(0, l), moved[l])));
    }
    return f;
}

// The Skeleton board offset (Skeleton+15696..15759, 16389..16400; ctor 82BD7260 and reset 82BE3508: identity,
// translation 0, timers and flags 0). Its other writers UpdateOffboardAdjust 82BD8F10, UpdateLandingOnSkateboardAdjust
// 82BDCC28 and UpdateLandingAdjust 82BD9028 are in board_offset_owners.hpp; Skitching 82D4A0C0 is not ported (HOST).
struct SkateboardOffset {
    Frame transform_15696 = kIdentity;
    bool set_16389{}, set_16396{};
    float frames_16392{}, frames_16400{};
    // 82BDD5F4..D618: the transform and both timers at 820BD16C (15), "set this tick".
    void arm(const Frame& transform) {
        transform_15696 = transform;
        set_16389 = set_16396 = true;
        frames_16392 = frames_16400 = bits(0x41700000u);
    }
    // UpdateSkateboardOffsetTransform 82BDD630: returns the transform applied this tick (to drive frame 0 and the IK
    // targets, compose_affine(transform, frame) = frame x transform, 82BDD954..D9F4 / 82BF1C68).
    std::optional<Frame> update() {
        using namespace detail;
        bool apply = false;
        if (frames_16392 > 0.f) {
            apply = true;
            if (!set_16389) {
                const float blend = (frames_16392 - 1.f) / frames_16392;
                const float w = blend * blend, rest = 1.f - w;
                Frame& t = transform_15696;
                for (std::size_t r = 0; r < 3; ++r)
                    for (std::size_t l = 0; l < 4; ++l) t[r][l] = std::fma(t[r][l], w, kIdentity[r][l] * rest);
                t[3] = {t[3][0] * w, t[3][1], t[3][2] * w, t[3][3] * w}; // vrlimi keeps lane 1 (its own timer below)
                // 82BDD808..D878: classical Gram-Schmidt from Z down against the blended rows, two refinements, no epsilon.
                std::array<V4, 3> o{};
                for (std::size_t r = 3; r-- > 0;) {
                    V4 v = t[r];
                    for (std::size_t k = 2; k > r; --k) v = sub4(v, mul4(o[k], dot3(o[k], t[r])));
                    o[r] = unit_unchecked(v);
                }
                t = {o[0], o[1], o[2], t[3]};
                frames_16392 -= 1.f;
            }
        }
        if (frames_16400 > 0.f) {
            apply = true;
            if (!set_16396) {
                const float blend = (frames_16400 - 1.f) / frames_16400;
                transform_15696[3][1] = transform_15696[3][1] * (blend * blend);
                frames_16400 -= 1.f;
            }
        }
        set_16389 = set_16396 = false;
        if (!apply) return std::nullopt;
        return transform_15696;
    }
};

} // namespace skate3::viewer::reference::grind_air
