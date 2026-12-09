// foot_ik_rust_tests: the Rust reference's skate-core animation/foot_ik unit
// tests (tests.rs, post_contact.rs) ported to tools/deck_viewer/foot_ik.hpp,
// plus synthetic checks of the mode machine, the drive / post-physics stages and
// the stock settings loader.
//   skate3_foot_ik_tests                      synthetic tests (always run)
//   skate3_foot_ik_tests --stock DB.BIG       stock settings (skips, exit 0, without db.big)
//   skate3_foot_ik_tests --vs-rust TRACE.txt  differential trace (skips, exit 0, without it)
#include "foot_ik.hpp"
#include "skate3/assets/attrib_vlt.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

namespace {
namespace ik = skate3::viewer::reference::foot_ik;
namespace ref = skate3::viewer::reference;
using ik::Frame;
using ik::V4;

int failures = 0;
#define CHECK(condition)                                                                       \
    do {                                                                                       \
        if (!(condition)) {                                                                    \
            ++failures;                                                                        \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
        }                                                                                      \
    } while (0)

float distance(const V4& a, const V4& b) {
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

// tests.rs inverse_preserves_points_for_scaled_and_sheared_authored_frames
void inverse_preserves_points_for_scaled_and_sheared_authored_frames() {
    const Frame frame{{{2.f, 0.f, 0.f, 0.f}, {0.5f, 3.f, 0.f, 0.f}, {0.f, 0.25f, 4.f, 0.f}, {7.f, -2.f, 5.f, 0.f}}};
    const V4 point{0.3f, -0.7f, 1.2f, 0.f};
    const V4 recovered = ref::transform_point(ik::inverse_affine(frame), ref::transform_point(frame, point));
    for (std::size_t lane = 0; lane < 3; ++lane) CHECK(std::fabs(recovered[lane] - point[lane]) < 2e-6f);
}

// tests.rs frame_interpolation_uses_rotation_and_translation_at_the_same_weight
void frame_interpolation_uses_rotation_and_translation_at_the_same_weight() {
    Frame target = ref::kIdentity;
    target[0] = {0.f, 1.f, 0.f, 0.f};
    target[1] = {-1.f, 0.f, 0.f, 0.f};
    target[3] = {8.f, 2.f, -4.f, 0.f};
    const auto [half, remaining] = ik::interpolate(ref::kIdentity, target, 0.5f);
    const float root_half = 0.70710677f; // core::f32::consts::FRAC_1_SQRT_2
    CHECK(std::fabs(half[0][0] - root_half) < 2e-6f);
    CHECK(std::fabs(half[0][1] - root_half) < 2e-6f);
    CHECK(half[3][0] == 4.f && half[3][1] == 1.f && half[3][2] == -2.f);
    CHECK(std::fabs(remaining - 0.78539819f) < 2e-6f); // FRAC_PI_4
    const auto [full, rest] = ik::interpolate(ref::kIdentity, target, 1.f);
    CHECK(full == target && rest == 0.f);
}

// tests.rs reachable_two_bone_target_keeps_both_segment_lengths
void reachable_two_bone_target_keeps_both_segment_lengths() {
    const V4 root{}, middle{0.3f, 0.4f, 0.f, 0.f}, end{0.6f, 0.f, 0.f, 0.f};
    V4 target{0.7f, 0.f, 0.f, 0.f}, solved{};
    const auto result = ik::two_bone_solve(root, middle, end, solved, target, ik::AngleLimits{5.f, 175.f}, true, 2);
    CHECK(result == ik::SolveResult::solved);
    CHECK(target[0] == 0.7f && target[1] == 0.f && target[2] == 0.f);
    CHECK(std::fabs(distance(root, solved) - 0.5f) < 2e-5f);
    CHECK(std::fabs(distance(solved, target) - 0.5f) < 2e-5f);
}

// tests.rs foot_queries_affect_the_following_update_and_loss_sets_support_history
void foot_queries_affect_the_following_update_and_loss_sets_support_history() {
    ik::ContactState contacts;
    std::array<ik::LimbStatus, 4> statuses{};
    statuses[0].mode = ik::Mode::on_deck;
    std::array<ik::LimbFrames, 4> frames{};
    const auto input = [](std::optional<V4> hit) {
        ik::ContactInput in;
        in.flags_2468 = 0x0200'0000u;
        in.contact_bone = 10;
        in.foot_bones = {10, 20};
        in.current_contacts = {hit, std::nullopt};
        return in;
    };
    contacts.update(statuses, frames, input(std::nullopt));
    CHECK(!contacts.support_failed_this_update);
    CHECK(contacts.feet[0].query_state == 2);
    contacts.update(statuses, frames, input(V4{}));
    CHECK(contacts.support_failed_this_update);
    CHECK(contacts.support_failed);
    CHECK(contacts.feet[0].query_state == 1);
    statuses[0].mode = ik::Mode::disabled;
    contacts.update(statuses, frames, input(std::nullopt));
    CHECK(!contacts.support_failed_this_update);
    CHECK(contacts.support_failed);
}

// post_contact.rs original_tangent_rational_spans_both_constructor_quadrants:
// mathematical values test reduction and operand order (not hardware parity).
void original_tangent_rational_spans_both_constructor_quadrants() {
    for (const float angle : {0.01f, 0.25f, 0.75f, 1.f, 1.5607964f}) {
        const float actual = ik::post_contact_detail::tangent(angle);
        const float reference = static_cast<float>(std::tan(static_cast<double>(angle)));
        CHECK(std::fabs(actual - reference) < 3e-5f * std::fmax(std::fabs(reference), 1.f));
    }
}

// ---- synthetic checks beyond the reference unit tests ----
// status.rs: Disabled -> OnDeck with the feet enabled; a foot leaves OnDeck only
// once its board blend has decayed to zero (2480 bit 27), and the hands follow 2472.
void mode_machine_follows_the_native_transitions() {
    std::array<ik::LimbStatus, 4> limbs{};
    ik::update_modes(limbs, true, 0x80u);
    CHECK(limbs[0].mode == ik::Mode::on_deck && limbs[1].mode == ik::Mode::on_deck);
    CHECK(limbs[2].mode == ik::Mode::on_deck && limbs[3].mode == ik::Mode::disabled);
    ik::BlendSettings blend;
    blend.board_blend_step = 0.25f;
    blend.hand_outer_padding = {1.f, 1.f, 1.f, 1.f};
    for (int i = 0; i < 6; ++i) ik::update_blends(limbs, 0.1f, 0.4f, 0u, blend);
    CHECK(limbs[0].board_blend == 1.f);
    ik::update_modes(limbs, false, 0u); // feet disabled while blended: stays OnDeck
    CHECK(limbs[0].mode == ik::Mode::on_deck);
    for (int i = 0; i < 4; ++i) ik::update_blends(limbs, 0.1f, 0.4f, 0x0800'0000u, blend);
    CHECK(limbs[0].board_blend == 0.f);
    ik::update_modes(limbs, false, 0u);
    CHECK(limbs[0].mode == ik::Mode::disabled);
    // External target: switches mode and takes the target blend.
    limbs[2].external_target_set = true;
    limbs[2].target_blend = 0.5f;
    ik::update_modes(limbs, false, 0x80u);
    CHECK(limbs[2].mode == ik::Mode::external && limbs[2].external_blend == 0.5f);
    limbs[2].external_target_set = false;
    ik::update_modes(limbs, false, 0x80u);
    CHECK(limbs[2].mode == ik::Mode::local);
}

// A synthetic leg (hip 0 -> knee 1 -> ankle 2 -> toe 3, axis-aligned frames):
// the drive stage moves the ankle target and keeps both segment lengths, and
// the post-physics solve keeps the chain connected.
ik::Geometry leg_geometry() {
    std::array<int, 24> parents{};
    parents.fill(-1);
    // Limb 0 binds part 15 with parent part 16: 16 <- 14 <- 13 (synthetic chain).
    parents[16] = 14;
    parents[14] = 13;
    parents[15] = 16;
    parents[20] = 18;
    parents[18] = 17;
    parents[19] = 20;
    parents[3] = 2;
    parents[2] = 1;
    parents[7] = 6;
    parents[6] = 5;
    std::array<Frame, 24> frames{};
    for (auto& f : frames) f = ref::kIdentity;
    return ik::Geometry::make(parents, frames);
}
void drive_stage_moves_the_chain_end_and_keeps_segment_lengths() {
    const auto geometry = leg_geometry();
    geometry.validate_limbs(ik::kLimbs);
    std::array<Frame, 24> original{};
    for (auto& f : original) f = ref::kIdentity;
    original[13][3] = {0.f, 0.9f, 0.f, 0.f};    // hip (ankle target 0.72 m away: inside 82BF01DC's 0.8 m)
    original[14][3] = {0.f, 0.5f, 0.05f, 0.f};  // knee
    original[16][3] = {0.f, 0.1f, 0.f, 0.f};    // ankle
    original[15][3] = {0.f, 0.05f, 0.1f, 0.f};  // toe
    auto drives = original;
    std::array<ik::LimbStatus, 4> statuses{};
    statuses[0].mode = ik::Mode::on_deck;
    std::array<ik::LimbFrames, 4> frames{};
    frames[0].world = original[15];
    frames[0].parent_world = original[16];
    frames[0].parent_world[3][1] += 0.08f; // lift the ankle 8 cm
    const auto updated = ik::update_drives(statuses, frames, ik::kLimbs, geometry, original, drives, ref::kIdentity, ik::AngleLimits{0.f, 180.f});
    CHECK(updated[0] && !updated[1] && !updated[2] && !updated[3]);
    CHECK(std::fabs(drives[16][3][1] - 0.18f) < 1e-5f);
    // The knee drive frame maps the original knee joint onto the solved one: the
    // thigh / shin lengths are preserved through the mapped joint centres.
    const V4 knee = ref::transform_point(drives[13], ref::transform_point(ref::inverse_rigid(original[13]), original[14][3]));
    CHECK(std::fabs(distance(original[13][3], knee) - distance(original[13][3], original[14][3])) < 1e-5f);
}
void post_physics_puts_the_contact_foot_on_the_board() {
    const auto geometry = leg_geometry();
    ik::FootIkState state;
    ik::Settings settings;
    settings.deck_half_width = 0.1f;
    settings.deck_half_length = 0.3f;
    settings.deck_total_half_length = 0.4f;
    settings.post_ik_padding = {0.05f, 0.f, 0.05f, 0.f};
    ik::SettingsPost post{0.5f, 0.f, 0.1f};
    ik::PhysicalPose body;
    for (auto& f : body.pose) f = ref::kIdentity;
    body.pose[13][3] = {0.f, 1.f, 0.f, 0.f};
    body.pose[14][3] = {0.f, 0.6f, 0.05f, 0.f};
    body.pose[16][3] = {0.f, 0.2f, 0.f, 0.f};
    body.pose[15][3] = {0.f, 0.2f, 0.05f, 0.f};
    state.limbs[0].mode = ik::Mode::on_deck;
    state.frames[0].within_contact_bounds = true;
    state.frames[0].board[3] = {0.f, 0.25f, 0.05f, 0.f};      // the deck-relative toe ...
    state.frames[0].parent_board[3] = {0.f, 0.27f, 0.f, 0.f}; // ... and ankle (identity board)
    ik::PostPhysicsInput in;
    in.state_id = 100;
    in.category_id = 100;
    const auto updated = ik::post_physics_update(state, body, geometry, settings, post, in);
    CHECK(updated[0]);
    CHECK(body.written[15] && body.written[16] && body.written[13] && body.written[14]);
    CHECK(std::fabs(body.pose[15][3][1] - 0.25f) < 1e-6f && std::fabs(body.pose[16][3][1] - 0.27f) < 1e-6f);
    // The solved knee keeps the thigh length from the unchanged hip.
    CHECK(body.pose[13][3][1] == 1.f);
    CHECK(std::fabs(distance(body.pose[13][3], body.pose[14][3]) - distance(V4{0.f, 1.f, 0.f, 0.f}, V4{0.f, 0.6f, 0.05f, 0.f})) < 1e-5f);
    // Airborne without board contact: no foot pass.
    ik::PhysicalPose air;
    for (auto& f : air.pose) f = ref::kIdentity;
    in.state_id = 200;
    in.category_id = 200;
    in.board_body_flag_868 = false;
    const auto none = ik::post_physics_update(state, air, geometry, settings, post, in);
    CHECK(!none[0] && !air.written[15]);
}
// research/FOOT_FLOAT.md: a planted foot whose leg is a little short of the deck. The physics pose stays TU3's (no correction);
// the pose to draw has the foot on the deck, the other foot where it was and the body lowered by the shortfall alone.
void a_planted_foot_out_of_reach_is_drawn_on_the_deck() {
    std::array<int, 24> parents{};
    parents.fill(-1);
    parents[16] = 14;
    parents[14] = 13;
    parents[20] = 18;
    parents[18] = 17;
    std::array<Frame, 24> frames{};
    frames.fill(ref::kIdentity);
    const auto geometry = ik::Geometry::make(parents, frames);
    const auto run = [&](float deck_y) {
        ik::FootIkState state;
        ik::Settings settings;
        ik::SettingsPost post{0.5f, 0.f, 0.1f};
        ik::PhysicalPose body;
        body.pose.fill(ref::kIdentity);
        for (const std::size_t hip : {std::size_t{13}, std::size_t{17}}) { // two 0.4 m bones, slightly bent
            const float x = hip == 13 ? -0.1f : 0.1f, half = hip == 13 ? 0.395f : 0.38f;
            body.pose[hip][3] = {x, 1.f, 0.f, 0.f};
            body.pose[hip + 1][3] = {x, 1.f - half, std::sqrt(0.16f - half * half), 0.f};
            body.pose[hip + 3][3] = {x, 1.f - 2.f * half, 0.f, 0.f};
            body.pose[hip + 2][3] = {x, 1.f - 2.f * half, 0.1f, 0.f};
        }
        body.pose[23][3] = {0.f, 1.1f, 0.f, 0.f};
        state.limbs[0].mode = ik::Mode::on_deck;
        state.limbs[1].external_target_set = true; // the right foot: left alone
        state.frames[0].within_contact_bounds = true;
        state.frames[0].board[3] = {-0.1f, deck_y, 0.1f, 0.f};
        state.frames[0].parent_board[3] = {-0.1f, deck_y, 0.f, 0.f};
        ik::PostPhysicsInput in;
        in.state_id = 100;
        in.category_id = 100;
        const auto before = body.pose;
        const auto updated = ik::post_physics_update(state, body, geometry, settings, post, in);
        const auto drawn = ik::planted_feet_for_drawing(state, body, geometry);
        return std::tuple{before, body, updated[0], drawn};
    };
    { // 35 mm short
        const auto [before, body, updated, drawn] = run(0.165f);
        CHECK(!updated && body.out_of_reach[0] && !body.out_of_reach[1]);
        CHECK(body.pose == before); // physics: as TU3
        CHECK(drawn.has_value());
        if (drawn) {
            const auto& p = drawn->pose;
            CHECK(distance(p[16][3], {-0.1f, 0.165f, 0.f, 0.f}) < 1e-6f && distance(p[15][3], {-0.1f, 0.165f, 0.1f, 0.f}) < 1e-6f);
            CHECK(p[19] == before[19] && p[20] == before[20] && p[0] == before[0]);
            CHECK(std::fabs(drawn->moved[1] + 0.0355f) < 1e-4f && std::fabs(drawn->moved[0]) + std::fabs(drawn->moved[2]) < 1e-6f);
            CHECK(std::fabs(p[23][3][1] - (1.1f + drawn->moved[1])) < 1e-6f);
            for (const std::size_t hip : {std::size_t{13}, std::size_t{17}})
                CHECK(std::fabs(distance(p[hip][3], p[hip + 1][3]) - 0.4f) < 1e-4f && std::fabs(distance(p[hip + 1][3], p[hip + 3][3]) - 0.4f) < 2e-3f);
        }
    }
    { // at the edge of the reach the move fades to nothing: no step against TU3's own correction
        const auto [before, body, updated, drawn] = run(0.1999f);
        CHECK(!updated && drawn && std::fabs(drawn->moved[1]) < 1e-3f);
    }
    { // in reach: TU3's correction, nothing more to draw
        const auto [before, body, updated, drawn] = run(0.205f);
        CHECK(updated && !body.out_of_reach[0] && !drawn);
    }
}
// ==== hippy ==== SkeletonIK::FillPhysOut_FeetDeckInteraction 82BF22A0 (PhysOut skeleton +600 / +601 ->
// Processed2480 bits 10 / 9, the LandingOnDeck gate 82D8B214..B238). The first two cases are skate-core
// foot_physical_output.rs's own test; the rest follow the TU3 listing: the box's Y half extent is the padding
// alone (82BF22EC: 82165A10 = 0.0 at -76), every compare is strict and NaN fails (82BF2484..2500 fcmpu / bge),
// the toes are taken in the physical board part's frame (inverse 82BF2318..23C8, transform 82BF2398..244C),
// and the toes are record parts 15 / 19 (82BF2350 / 2364: +2560 / +2816 from part 0 at +1552).
void feet_deck_box_follows_82BF22A0() {
    ik::Settings s;
    s.deck_half_width = 0.3f;
    s.deck_total_half_length = 0.5f;
    s.foot_on_deck_padding = {0.f, 0.1f, 0.f, 0.f};
    std::array<Frame, 24> record{};
    for (auto& f : record) f = ref::kIdentity;
    record[0][3] = {10.f, 2.f, 3.f, 0.f};
    record[15][3] = {10.2f, 2.f, 3.3f, 0.f};
    record[19][3] = {9.8f, 2.f, 2.7f, 0.f};
    CHECK((ik::feet_in_deck_box(s, record) == std::array<bool, 2>{true, true}));
    for (auto& f : record) f = ref::kIdentity;
    record[15][3] = {0.3f, 0.f, 0.f, 0.f}; // on the X boundary: strict
    record[19][3] = {0.f, 0.1f, 0.f, 0.f}; // on the Y boundary (padding only): strict
    CHECK((ik::feet_in_deck_box(s, record) == std::array<bool, 2>{false, false}));
    // Only the padding gives the box height: with padding.y 0 even a toe exactly on the deck plane is outside.
    s.foot_on_deck_padding = {0.f, 0.f, 0.f, 0.f};
    record[15][3] = {0.f, 0.f, 0.f, 0.f};
    record[19][3] = {0.f, 0.f, 0.f, 0.f};
    CHECK((ik::feet_in_deck_box(s, record) == std::array<bool, 2>{false, false}));
    // Padding is added to every axis; Z uses the total half length (DeckFrontEndSize + DeckMidLength / 2).
    s.foot_on_deck_padding = {0.05f, 0.06f, 0.05f, 0.f};
    record[15][3] = {0.34f, 0.05f, 0.54f, 0.f};
    record[19][3] = {0.f, 0.f, 0.56f, 0.f};
    CHECK((ik::feet_in_deck_box(s, record) == std::array<bool, 2>{true, false}));
    // NaN fails (bge on unordered).
    record[15][3] = {std::numeric_limits<float>::quiet_NaN(), 0.f, 0.f, 0.f};
    record[19][3] = {0.f, 0.f, 0.f, 0.f};
    CHECK((ik::feet_in_deck_box(s, record) == std::array<bool, 2>{false, true}));
    // The board part's frame: a deck yawed 90 degrees (X -> -Z, Z -> X) and raised 1 m. A toe 0.4 m along the deck's
    // forward (its Z, world +X) is inside; 0.4 m along world Z is the deck's X and outside.
    record[0] = {V4{0.f, 0.f, -1.f, 0.f}, V4{0.f, 1.f, 0.f, 0.f}, V4{1.f, 0.f, 0.f, 0.f}, V4{5.f, 1.f, 7.f, 0.f}};
    record[15][3] = {5.4f, 1.03f, 7.f, 0.f};
    record[19][3] = {5.f, 1.03f, 7.4f, 0.f};
    CHECK((ik::feet_in_deck_box(s, record) == std::array<bool, 2>{true, false}));
    // A raised toe leaves through the top: 0.07 m above the deck plane is outside (padding.y 0.06), 0.05 m inside.
    record[15][3] = {5.f, 1.07f, 7.f, 0.f};
    record[19][3] = {5.f, 1.05f, 7.f, 0.f};
    CHECK((ik::feet_in_deck_box(s, record) == std::array<bool, 2>{false, true}));
    // Other parts are not read (only 0, 15 and 19).
    for (const std::size_t part : {16u, 20u, 23u}) record[part][3] = {100.f, 100.f, 100.f, 0.f};
    CHECK((ik::feet_in_deck_box(s, record) == std::array<bool, 2>{false, true}));
}
void foot_queries_start_raised_and_sweep_down() {
    std::array<Frame, 24> physical{};
    for (auto& f : physical) f = ref::kIdentity;
    physical[15][3] = {1.f, 2.f, 3.f, 0.f};
    const auto q = ik::foot_queries(physical);
    CHECK(q[0].start[1] == 2.f + ref::bits(0x3EA8F5C3u));
    CHECK(q[0].end[1] == q[0].start[1] + (-1.5f - ref::bits(0x3EA8F5C3u)));
    CHECK(q[0].radius == ref::bits(0x3CF5C28Fu));
}

int stock_settings(const std::filesystem::path& db) {
    if (!std::filesystem::exists(db)) {
        std::printf("SKIP: %s absent\n", db.string().c_str());
        return 0;
    }
    const auto data = skate3::anim::StockCollections::load(db);
    const auto s = ik::load_settings(data);
    const auto p = ik::load_post_settings(data);
    std::printf("IK angles %g..%g, blend steps %g / %g, on-deck box %g %g %g, post padding %g %g %g, deck %g / %g / %g, front angle %g;"
                " PostIKMinYAxisVal %g, FeetRelativeHeight wipeout %g on-deck %g\n",
                s.angle_limits.minimum_degrees, s.angle_limits.maximum_degrees, s.blend.board_blend_step, s.blend.external_blend_step,
                s.contact_bounds[0], s.contact_bounds[1], s.contact_bounds[2], s.post_ik_padding[0], s.post_ik_padding[1],
                s.post_ik_padding[2], s.deck_half_width, s.deck_half_length, s.deck_total_half_length, s.deck_front_angle_degrees,
                p.minimum_board_up, p.wipeout_height, p.riding_height);
    CHECK(s.angle_limits.minimum_degrees < s.angle_limits.maximum_degrees);
    CHECK(s.deck_half_width > 0.f && s.deck_half_length > 0.f && s.deck_total_half_length > s.deck_half_length);
    CHECK(s.blend.board_blend_step > 0.f);
    // ==== hippy ==== the 82BF22A0 deck box: SkeletonIK 82BED4CC..5A4 reads physicsdeck by these 64-bit keys
    // (lis / ori / rldimi pairs): IK+3168 = key D76D9DB5EE1FD008 * 0.5 (8209975C), IK+3172 = key C94D65091DCB828B * 0.5,
    // IK+3176 = key 1D53BC53932190E7 + IK+3172 (fadds).
    CHECK(skate3::assets::attrib_hash64("DeckWidth") == 0xD76D9DB5EE1FD008ull);
    CHECK(skate3::assets::attrib_hash64("DeckMidLength") == 0xC94D65091DCB828Bull);
    CHECK(skate3::assets::attrib_hash64("DeckFrontEndSize") == 0x1D53BC53932190E7ull);
    CHECK(s.deck_half_width == data.real("physicsdeck", "default", "DeckWidth") * 0.5f);
    CHECK(s.deck_total_half_length == data.real("physicsdeck", "default", "DeckFrontEndSize") +
                                          data.real("physicsdeck", "default", "DeckMidLength") * 0.5f);
    std::printf("feet deck box (82BF22A0) %g %g %g (FootOnDeckPadding %g %g %g)\n", s.deck_half_width + s.foot_on_deck_padding[0],
                0.f + s.foot_on_deck_padding[1], s.deck_total_half_length + s.foot_on_deck_padding[2], s.foot_on_deck_padding[0],
                s.foot_on_deck_padding[1], s.foot_on_deck_padding[2]);
    CHECK(s.foot_on_deck_padding[1] > 0.f); // the box's only height
    return failures == 0 ? 0 : 1;
}

} // namespace

int vs_rust(const std::filesystem::path& trace); // foot_ik_vs_rust.cpp

int main(int argc, char** argv) {
    if (argc >= 3 && std::string(argv[1]) == "--stock") return stock_settings(argv[2]);
    if (argc >= 3 && std::string(argv[1]) == "--vs-rust") return vs_rust(argv[2]);
    inverse_preserves_points_for_scaled_and_sheared_authored_frames();
    frame_interpolation_uses_rotation_and_translation_at_the_same_weight();
    reachable_two_bone_target_keeps_both_segment_lengths();
    foot_queries_affect_the_following_update_and_loss_sets_support_history();
    original_tangent_rational_spans_both_constructor_quadrants();
    mode_machine_follows_the_native_transitions();
    drive_stage_moves_the_chain_end_and_keeps_segment_lengths();
    post_physics_puts_the_contact_foot_on_the_board();
    a_planted_foot_out_of_reach_is_drawn_on_the_deck();
    feet_deck_box_follows_82BF22A0();
    foot_queries_start_raised_and_sweep_down();
    if (failures) {
        std::fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    std::printf("foot IK tests passed\n");
    return 0;
}
