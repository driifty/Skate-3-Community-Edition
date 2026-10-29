#pragma once
// The other TU3 owners of the Skeleton board offset transform (Skeleton+15696..15759, timers +16392 / +16400, set
// flags +16389 / +16396; grind_air_adjust.hpp SkateboardOffset) for the deck viewer (Skate 3 Xbox 360 TU3, Easy),
// ported from the TU3 listing (research/private/tu3: feature_dis.py over tu3-mapped.bin, base 82000000; names from
// symbols/names.tsv; field names of physics_animation/default resolved from its layout offsets in db.big). No Rust
// reference was read.
//
//   Skeleton::ProcessData 82BD8918 (ProcessInput 82DB5318), after ProcessAnimAttributes 82BDA0D0 (this tick's
//   attributes), Skeleton12624 <- the record, DangerZone 82BD8CB0 and SkeletonIK::CalculateTargetTransforms 82BF1990:
//     82BD8D40  UpdateOffboardAdjust 82BD8F10         (every tick)
//     82BD8D44  Processed2476 bit 8 (OffBoard 316, can land on the deck):
//                 bit 16 clear (OffBoard 315)  -> UpdateLandingOnSkateboardAdjust 82BDCC28
//                 bit 16 set                    -> neither
//               bit 8 clear                     -> UpdateGrindAirAdjust 82BDCFB0 (grind_air_adjust.hpp)
//     82BD8D80  UpdateLandingAdjust 82BD9028          (every tick)
//     82BD8D88  UpdateSkateboardOffsetTransform 82BDD630 (SkateboardOffset::update: drive frame 0, the IK targets)
//     82BD8D98  SkeletonState::UpdateAnimRecord 82BEBF88: Skeleton10960 = the 24 drive frames' translations x the record
//               mass fractions (after the offset), so the landing adjust reads the PREVIOUS ProcessData's value.
//     82BD8DEC  Skeleton11728..11791 <- drive frame 0 (after the offset): UpdateRootTransforms 82BE0318 reads 11760 (the
//               heading Z) and 11776 (the translation), so the offset moves the skeleton root against the physical board
//               (main.cpp update_roots; --host-root-board keeps the record's board part). The board target built from
//               Skeleton12624 (UpdateAnimatedSkateboard 82BDDA38 -> Processed+0..63 at 82BDDB5C; KnownAir 82BDE61C) is what
//               the wipeout deck error check 82D909B0 compares with the deck, so main.cpp's wipeout view takes drive frame
//               0 after the offset too (same flag). 82BD8E14..8E50 (Processed2768, 2468 bits 11 / 12) read the 11728 copy:
//               HOST, the viewer derives them from the record's board part.
//   Not ported: PhysState_Skitching::UpdateDeckAnimOffset 82D4A0C0 (skitching is not a viewer state).
//
// UpdateOffboardAdjust 82BD8F10 (RECOVERED): Processed2512 (category) == 500 and Processed2508 (state) != 503 ->
//   the offset = SkeletonIK::GetIKHandToAnimHandMapping 82BF1A78 (the hand's IK target bone inverted (rigid, transposed)
//   times the hand's animated bone, both from AnimOutPhysIn+0, the pose globals; Processed2476 bit 2 selects the left
//   hand, else the right), both timers 15, both set flags (the board follows the animated hand while carried).
//   SkeletonIK+844..856 = SkeletonIK::Init 82BED688's {Left,Right}ToeBase / {Left,Right}Hand_Reparented bones (the
//   foot_ik.hpp target_bones); SkeletonIK+516..528 = Skeleton+4732 / 4748 / 4684 / 4700, the record bones of parts
//   15 / 19 / 3 / 7 (the ProcessData mapping list Skeleton+4672 + 4 x part; foot_ik.hpp bone_indices).
// UpdateLandingOnSkateboardAdjust 82BDCC28 (RECOVERED): Skeleton16176.y (the published COM velocity, 82BD9FB0) < 0 and
//   Processed2480 bit 1 (OffBoard 318) clear -> R = PhysicsUtility::InterpolateMatrix44Affine 82E0A570 (SLerp 82BD3150
//   + linear translation; foot_ik.hpp interpolate_affine, an existing port, branch structure checked against the
//   listing) from drive frame 0 to [the physical board (Processed64..127) x Skeleton11984] with the translation of
//   drive frame 0 plus Processed864 (LandingOnDeckManager+176, the IK offset) rotated into animation space (its y
//   lane replaced by the physical board's height above the animated board when that is positive, else 0), weight
//   physics_animation Hash_6AEA4C4EFBBA747B (layout 96, PointNegGraphData8) at Processed2832 (OffBoard 32); the offset
//   = inverse_rigid(drive frame 0) x R with its translation y NEGATED (x Math::VECFLOAT_NEG_ONE 830BD4A0, initialized
//   from 8216DEE0 = -1 at 82F825F0; as in TU3), both timers 15, both set flags.
// UpdateLandingAdjust 82BD9028 (RECOVERED): a damped spring on the COM height above the board after a landing; writes
//   only the translation y lane (+15748), +16396 and +16400. Its state Skeleton16512..16544 (ctor 82BD7A9C..7ABC: 0,
//   16536 = FLT_MAX; the teleport reset 82BE3508 leaves it). Processed2524 = PhysOut_Filtered+0 (82DB4D48; the
//   filtered category: 1 ground, 2 air, 3 grind, 6 off-board). Start (16512 clear, not while Processed2476 bit 30
//   (coffin) without 2472 bit 0 (InCoffin), which clears it):
//     type 3 coffin bounce   2472 bit 0 and (air -> ground or the grind start below)
//     type 2 manual          air (2) -> ground (1) and Processed2720 Balance != 0
//     type 0 ground          air or off-board (6) -> ground with Processed2476 bit 28 (PlayingLanding)
//     type 1 grind           air -> grind (3) without Processed2468 bit 5 (Grabbing)
//   The start sets the height to the physical COM above the deck part along Processed544 (SkeletonState 4464 - 3216)
//   and the velocity to the COM velocity along 544 (Processed608; the previous tick's for grind / coffin) within
//   [-LandingAdjustMaxVel, 0]. Each active tick: spring K1 / K2 (Ground / Grind / Manual) to LandingAdjustDesiredCom
//   (grind: after LandingAdjustGrindStartUsingAnimTargetAfterTime, towards the animation COM height by
//   ...BlendTowardsAnimTargetSpeed per tick), 1/60 steps, velocity within [-MaxVel, MaxVel] (ground: [-MaxVel, 0]), height at
//   least LandingAdjustMinYPos; coffin: CoffinBounceHeight(timer / CoffinBounceTime) x min(|v| / CoffinBounceMaxVel, 1)
//   + CoffinBounceBaseHeight. The offset y = (animation COM y - board y - height) x blend (ground / coffin 1, manual /
//   grind their blend graphs), timer 15 (coffin CoffinBounceFramesToBlendAway 7), PrepareJump (2468 bit 21): 6 and end.
//   It ends (the offset then blends away) on leaving the filtered category, Grabbing in a grind, 1.5 s, the ground
//   type's rising animation COM after GroundMinCompressionTime, the coffin time, or a blend below 0.05.
// Arithmetic: native operation order; std::fma for vmaddfp / fmadds / fnmsubs. Not hardware verified.
#include "foot_ik.hpp"         // interpolate_affine (82E0A570 / SLerp 82BD3150)
#include "grind_air_adjust.hpp" // SkateboardOffset
#include "skeleton_root.hpp"
#include "skate3/anim/stock_collections.hpp"
#include "skate3/assets/attrib_vlt.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>

namespace skate3::viewer::reference::board_offset {

namespace detail {
inline float fsel(float test, float nonnegative, float negative) { return test >= 0.f ? nonnegative : negative; }
// physics_animation/default PointNegGraphData<N> (four header words, N x, N y; 82481E10 reads x at +16, y at +16 + 4N).
template <std::size_t N>
PointGraph<N> graph(const anim::StockCollections& d, const char* name) {
    const auto field = d.field("physics_animation", "default", name);
    if (field.type != assets::attrib_hash64("Sk8::PointNegGraphData" + std::to_string(N)) || field.data.size() != (4 + 2 * N) * 4)
        throw std::runtime_error(std::string("physics_animation/default/") + name + ": expected PointNegGraphData" + std::to_string(N));
    const auto w = d.words<4 + 2 * N>("physics_animation", "default", name);
    PointGraph<N> g;
    for (std::size_t i = 0; i < N; ++i) {
        g.x[i] = bits(w[4 + i]);
        g.y[i] = bits(w[4 + N + i]);
    }
    return g;
}
} // namespace detail

// ===================================================================== UpdateOffboardAdjust 82BD8F10
// SkeletonIK+844 + 4k (target bones) / +516 + 4k (the parts' record bones), k = 0..3: left toe, right toe, left
// hand, right hand.
struct HandBones {
    std::array<std::size_t, 4> target_844{};
    std::array<std::size_t, 4> part_516{};
};
inline HandBones hand_bones(const std::array<std::size_t, 4>& target_bones, const std::array<std::size_t, 24>& part_bones) {
    return {target_bones, {part_bones[15], part_bones[19], part_bones[3], part_bones[7]}};
}
// GetIKHandToAnimHandMapping 82BF1A78: k = 2 + (mirrored == 0); transpose / -translation inverse of the target bone,
// then the animated bone (inverse_rigid / compose_affine have exactly its lanes and fma order).
template <class Globals>
Frame hand_mapping(const Globals& globals, const HandBones& bones, bool mirrored_2476_bit2) {
    const std::size_t k = mirrored_2476_bit2 ? 2 : 3;
    const std::size_t a = bones.target_844[k], b = bones.part_516[k];
    if (a >= globals.size() || b >= globals.size()) throw std::runtime_error("GetIKHandToAnimHandMapping: hand bone outside the pose");
    return compose_affine(globals[b], inverse_rigid(globals[a]));
}
// 82BD8F10: the state check, then the offset with both timers (SkateboardOffset::arm writes exactly its fields).
inline bool offboard_adjust_runs(std::uint32_t category_2512, std::uint32_t state_2508) { return category_2512 == 500u && state_2508 != 503u; }

// ===================================================================== UpdateLandingOnSkateboardAdjust 82BDCC28
struct LandingOnBoardSettings {
    PointGraph<8> blend_96; // physics_animation layout 96 (Skeleton+20 = Attrib::Gen::physics_animation "default")
    static LandingOnBoardSettings load(const anim::StockCollections& d) { return {detail::graph<8>(d, "Hash_6AEA4C4EFBBA747B")}; }
};
struct LandingOnBoardInput {
    V4 com_velocity_16176{};     // Skeleton16176 (UpdateRecords 82BD9FB0 of the completed tick)
    std::uint32_t flags_2480{};  // bit 1 = OffBoard 318
    float scalar_2832{};         // OffBoard 32
    V4 ik_offset_864{};          // LandingOnDeckManager+176 (82DB42B4..42C0)
    Frame board_64 = kIdentity;  // Processed64..127
    Frame world_to_animation_11984 = kIdentity;
    Frame drive_frame_12624 = kIdentity; // drive frame 0 before this tick's offset
};
inline std::optional<Frame> landing_on_skateboard_adjust(const LandingOnBoardSettings& st, const LandingOnBoardInput& in) {
    if (!(0.f > in.com_velocity_16176[1])) return std::nullopt; // vcmpgtfp. 0 > y (all lanes of the splat)
    if ((in.flags_2480 & 2u) != 0u) return std::nullopt;
    const Frame& n = in.world_to_animation_11984;
    const Frame& d = in.drive_frame_12624;
    // [board x N] (82BDCCBC..CDC0): the rows and the position through N (compose_affine's lanes and order).
    Frame target = compose_affine(n, in.board_64);
    const V4 p = in.ik_offset_864;
    V4 shift{};
    for (std::size_t l = 0; l < 4; ++l) shift[l] = std::fma(n[2][l], p[2], std::fma(n[1][l], p[1], n[0][l] * p[0]));
    shift[1] = 0.f;                                                    // 82BDCDCC
    if (target[3][1] > d[3][1]) shift[1] = target[3][1] - d[3][1];   // vcmpgtfp. / vrlimi lane 1
    for (std::size_t l = 0; l < 4; ++l) target[3][l] = d[3][l] + shift[l];
    const float weight = st.blend_96.evaluate(in.scalar_2832);       // PointGraphEval::Evaluate 82481E10 (8 points)
    const Frame r = foot_ik::interpolate_affine(d, target, weight);   // 82E0A570
    Frame offset = compose_affine(r, inverse_rigid(d));              // 82BDCE58..CF38
    offset[3][1] = bits(0xBF800000u) * offset[3][1];                 // 82BDCF58 vmulfp VECFLOAT_NEG_ONE, 82BDCF80..CF8C
    return offset;
}

// ===================================================================== UpdateLandingAdjust 82BD9028
// GlobalAttributeCollection (830CFDA4) +204 = physics_animation "default"; layout offsets in the comments.
struct LandingSettings {
    float min_y_804{}, max_velocity_808{}, manual_k2_812{}, manual_k1_816{}, ground_min_compression_820{}, ground_k2_824{},
        ground_k1_828{}, grind_anim_target_after_832{}, grind_k2_836{}, grind_k1_840{}, grind_anim_target_speed_844{},
        desired_com_848{}, coffin_time_852{}, coffin_max_velocity_856{}, coffin_frames_860{}, coffin_base_height_864{};
    PointGraph<4> manual_blend_416, grind_blend_464, coffin_height_512;
    static LandingSettings load(const anim::StockCollections& d) {
        const auto r = [&](const char* name) { return d.real("physics_animation", "default", name); };
        LandingSettings s;
        s.min_y_804 = r("LandingAdjustMinYPos");
        s.max_velocity_808 = r("LandingAdjustMaxVel");
        s.manual_k2_812 = r("LandingAdjustManualK2");
        s.manual_k1_816 = r("LandingAdjustManualK1");
        s.ground_min_compression_820 = r("LandingAdjustGroundMinCompressionTime");
        s.ground_k2_824 = r("LandingAdjustGroundK2");
        s.ground_k1_828 = r("LandingAdjustGroundK1");
        s.grind_anim_target_after_832 = r("LandingAdjustGrindStartUsingAnimTargetAfterTime");
        s.grind_k2_836 = r("LandingAdjustGrindK2");
        s.grind_k1_840 = r("LandingAdjustGrindK1");
        s.grind_anim_target_speed_844 = r("LandingAdjustGrindBlendTowardsAnimTargetSpeed");
        s.desired_com_848 = r("LandingAdjustDesiredCom");
        s.coffin_time_852 = r("LandingAdjustCoffinBounceTime");
        s.coffin_max_velocity_856 = r("LandingAdjustCoffinBounceMaxVel");
        s.coffin_frames_860 = r("LandingAdjustCoffinBounceFramesToBlendAway");
        s.coffin_base_height_864 = r("LandingAdjustCoffinBounceBaseHeight");
        s.manual_blend_416 = detail::graph<4>(d, "LandingAdjustManualBlend");
        s.grind_blend_464 = detail::graph<4>(d, "LandingAdjustGrindBlend");
        s.coffin_height_512 = detail::graph<4>(d, "LandingAdjustCoffinBounceHeight");
        return s;
    }
};
enum class LandingType : std::uint32_t { ground = 0, grind = 1, manual = 2, coffin = 3 };
inline const char* landing_type_name(std::uint32_t t) {
    static const char* names[4] = {"ground", "grind", "manual", "coffin"};
    return t < 4 ? names[t] : "?";
}
struct LandingState {
    bool active_16512{};
    std::uint32_t type_16516{};
    float timer_16520{}, height_16524{}, velocity_16528{}, previous_com_speed_16532{};
    float previous_com_height_16536 = bits(0x7F7FFFFFu); // ctor 82BD7AB8 (8206D108)
    std::uint32_t previous_filtered_16540{};
    float anim_target_16544{};
};
struct LandingInput {
    std::uint32_t filtered_2524{}; // PhysOut_Filtered+0 of the completed tick
    std::uint32_t flags_2468{}, flags_2472{}, flags_2476{};
    float balance_2720{};
    V4 up_544{}, com_velocity_608{};
    V4 physical_com_10928{};  // SkeletonState 4464 (CalculateCentreOfMass 82BEC1E8)
    V4 deck_9680{};           // SkeletonState 3216 (UpdatePhysicsRecord 82BEBD28: the deck part's position)
    V4 animation_com_10960{}; // SkeletonState 4496 of the previous ProcessData
    V4 board_12672{};         // drive frame 0's translation (before this tick's offset)
};
struct LandingResult {
    std::optional<std::uint32_t> started; // the type started this tick
    bool active{}, wrote{}, ended{};
    float offset_y{}, blend{};
};
inline LandingResult landing_adjust(LandingState& s, const LandingSettings& st, const LandingInput& in, grind_air::SkateboardOffset& offset) {
    using detail::fsel;
    LandingResult result;
    const std::uint32_t previous = s.previous_filtered_16540, current = in.filtered_2524;
    const float max_velocity = st.max_velocity_808; // f25
    const bool from_offboard = previous == 6u && current == 1u;  // 82BD9050..9078
    const bool from_air = previous == 2u && current == 1u;       // 82BD9080..9098
    const bool playing_landing = (in.flags_2476 & 0x1000'0000u) != 0u;
    const bool ground_start = (from_offboard || from_air) && playing_landing;              // 82BD90A0..90D0
    const bool manual_start = from_air && !(in.balance_2720 == 0.f);                        // 82BD90D4..9110
    const bool grind_start = previous == 2u && current == 3u && (in.flags_2468 & 0x20u) == 0u; // 82BD9114..913C
    const bool in_coffin = (in.flags_2472 & 1u) != 0u;
    const bool coffin_start = in_coffin && (grind_start || from_air);                       // 82BD9140..916C
    const bool coffin_change = (in.flags_2476 & 0x4000'0000u) != 0u && !in_coffin;           // 82BD9170..9190
    if (coffin_change) s.active_16512 = false;
    const float com_speed = dot3(in.com_velocity_608, in.up_544); // f23 (vmsum3fp 608 . 544)
    bool started_ground = false;                                  // r25
    if (!coffin_change && !s.active_16512 && (ground_start || coffin_start || manual_start || grind_start)) { // 82BD91C8..9204
        s.timer_16520 = 0.f;
        s.active_16512 = true;
        const std::uint32_t type = coffin_start ? 3u : manual_start ? 2u : ground_start ? 0u : 1u;
        s.type_16516 = type;
        const float v = !grind_start && !coffin_start ? com_speed : s.previous_com_speed_16532;
        const float lowest = -max_velocity;
        const float lower = fsel(lowest - v, lowest, v);
        s.velocity_16528 = fsel(-lower, lower, 0.f);
        started_ground = type == 0u;
        s.previous_com_height_16536 = bits(0x7F7FFFFFu);
        V4 d{};
        for (std::size_t l = 0; l < 4; ++l) d[l] = in.physical_com_10928[l] - in.deck_9680[l];
        s.height_16524 = dot3(d, in.up_544);
        result.started = type;
    }
    if (s.active_16512) { // 82BD92B8
        const std::uint32_t type = s.type_16516;
        float blend = 0.f, k1 = 0.f, k2 = 0.f; // f26 / f31 / f30
        bool finish = false, ceiling = true;  // r29 / r28 (82BD9514: velocity ceiling MaxVel; the ground type's r28 = 0: ceiling 0)
        const float com_height = in.animation_com_10960[1] - in.board_12672[1]; // f24
        switch (type) { // 82BD9350 ctr switch
        case 0u:
            k1 = st.ground_k1_828;
            k2 = st.ground_k2_824;
            ceiling = false;
            blend = 1.f;
            finish = current != 1u || !playing_landing;
            break;
        case 3u:
            blend = 1.f;
            finish = current != 1u || s.timer_16520 > st.coffin_time_852 || !in_coffin;
            break;
        case 2u:
            k1 = st.manual_k1_816;
            k2 = st.manual_k2_812;
            blend = st.manual_blend_416.evaluate(s.timer_16520);
            finish = current != 1u;
            break;
        case 1u:
            k1 = st.grind_k1_840;
            k2 = st.grind_k2_836;
            blend = st.grind_blend_464.evaluate(s.timer_16520);
            finish = current != 3u;
            break;
        default: break;
        }
        if (type == 3u) { // 82BD9454
            const float v = s.velocity_16528;
            const float t = s.timer_16520 / st.coffin_time_852;
            const float ratio = std::fabs(v) / st.coffin_max_velocity_856;
            const float bounded = fsel(-ratio, 0.f, ratio);
            const float g = st.coffin_height_512.evaluate(t);
            s.height_16524 = std::fma(g, fsel(1.f - bounded, bounded, 1.f), st.coffin_base_height_864);
        } else { // 82BD94A0
            float target = st.desired_com_848;
            if (type == 1u) {
                if (s.timer_16520 > st.grind_anim_target_after_832) {
                    const float speed = st.grind_anim_target_speed_844, previous_target = s.anim_target_16544;
                    const float low = previous_target - speed, high = previous_target + speed;
                    target = fsel(low - com_height, low, com_height);
                    target = fsel(high - target, target, high);
                }
                s.anim_target_16544 = target;
            }
            const float x = s.height_16524 - target;
            const float v = s.velocity_16528;
            const float acceleration = -std::fma(v, k2, x * k1); // fnmsubs f11 = -(v k2 - (-x k1))
            const float upper = ceiling ? max_velocity : 0.f;
            const float step = bits(0x3C888889u); // 820849C8
            const float lowest = -max_velocity;
            const float next = std::fma(acceleration, step, v);
            const float floored = fsel(lowest - next, lowest, next);
            const float velocity = fsel(upper - floored, floored, upper);
            s.velocity_16528 = velocity;
            const float average = (velocity + v) * bits(0x3F000000u); // 8209975C
            const float height = std::fma(average, step, x) + target;
            s.height_16524 = fsel(height - st.min_y_804, height, st.min_y_804);
        }
        float lift = com_height - s.height_16524; // f13 (82BD9584)
        if (started_ground) { // 82BD9590..95BC
            const float scaled = s.velocity_16528 * bits(0x3C75C28Fu); // 820D0190 0.015
            const float floor_ = bits(0xBDCCCCCDu);                     // 8207268C -0.1
            const float lower = fsel(floor_ - scaled, floor_, scaled);
            const float sum = fsel(-lower, lower, 0.f) + lift;
            lift = fsel(sum, sum, 0.f);
        }
        const bool compressed = type == 0u && s.timer_16520 > st.ground_min_compression_820;
        const bool rising = !(s.previous_com_height_16536 >= com_height) && lift > 0.f;
        if (compressed && rising) finish = true;
        if (type == 1u && (in.flags_2468 & 0x20u) != 0u) finish = true;
        if (!(s.timer_16520 <= bits(0x3FC00000u))) finish = true; // 822249B4 1.5
        const bool prepare_jump = (in.flags_2468 & 0x0020'0000u) != 0u;
        if ((!finish && blend >= bits(0x3D4CCCCDu)) || prepare_jump) { // 82165A00 0.05
            float frames = type == 3u ? st.coffin_frames_860 : bits(0x41700000u);
            if (prepare_jump) {
                s.active_16512 = false;
                frames = bits(0x40C00000u); // 8208F74C 6
            }
            offset.transform_15696[3][1] = lift * blend;
            offset.set_16396 = true;
            offset.frames_16400 = frames;
            result.wrote = true;
            result.offset_y = lift * blend;
        } else {
            s.active_16512 = false;
        }
        result.blend = blend;
        result.ended = !s.active_16512;
        s.timer_16520 += bits(0x3C888889u);
        s.previous_com_height_16536 = com_height;
    }
    result.active = s.active_16512;
    s.previous_com_speed_16532 = com_speed;
    s.previous_filtered_16540 = current;
    return result;
}

// ===================================================================== SkeletonState::UpdateAnimRecord 82BEBF88
// The animation COM (Skeleton10960): vmaddfp of the 24 drive frames' translations (all four lanes) with the record
// mass fractions, part order, from zero.
template <class Translation>
V4 animation_com(Translation&& translation, std::span<const float, 24> weights) {
    V4 com{};
    for (std::size_t i = 0; i < 24; ++i) {
        const V4 t = translation(i);
        for (std::size_t l = 0; l < 4; ++l) com[l] = std::fma(t[l], weights[i], com[l]);
    }
    return com;
}

} // namespace skate3::viewer::reference::board_offset
