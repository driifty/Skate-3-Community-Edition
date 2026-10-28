// Air + character gesture MotionGraph families (motion_family_air).
// Usage: skate3_anim_motion_family_air ASSET_ROOT GAME_DATA_DIR [COLLECTIONS_TSV]
//
// Ported Rust tests (expected values kept exactly):
//   skate-core tests/point_graph.rs (the 82481E10 evaluator the air family uses),
//   motion_hippy_jump.rs tu3_update_uses_fixed_tick_and_exact_attribute_case,
//   motion_finger_flip.rs finger_flip_release_regrab_bounds_and_reentry,
//   graph_host/tests/motion_finger_flip.rs stock_finger_flip_crash_node_3080_...
//   (data-gated: stock graph, banks and db.big).
// C++-only checks (the reference has no unit tests for these paths; expected
// values follow the reference source by hand): prelanding near_landing, air
// leg extension, BodySpin's channel controller and CharacterGesture/EndGesture,
// plus host routing and producer requirements on the stock graph.
// Data-gated: every air settings struct loaded from db.big and compared word
// for word with the flattened reference JSON listing (collections.tsv).
// Proprietary data is only read at runtime, never embedded.
#include "skate3/anim/animation_banks.hpp"
#include "skate3/anim/input/native_math.hpp"
#include "skate3/anim/motion_host.hpp"
#include "skate3/anim/stock_collections.hpp"
#include <bit>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <limits>
#include <map>
#include <sstream>

using namespace skate3::anim;
namespace air = skate3::anim::motion::air;
namespace gesture = skate3::anim::motion::gesture;

namespace {
int failures = 0;
void check(bool ok, const std::string& what) {
    if (!ok) {
        std::printf("FAIL %s\n", what.c_str());
        ++failures;
    }
}
std::uint32_t word(float v) { return std::bit_cast<std::uint32_t>(v); }
float bits(std::uint32_t w) { return std::bit_cast<float>(w); }

template <class F>
std::string thrown(F&& f) {
    try {
        f();
    } catch (const std::exception& error) {
        return error.what();
    }
    return {};
}

// A MotionAnimation whose factory builds a plain clip of `frames` at 30 fps
// for any requested name (length (frames - 1) / 30 s).
MotionAnimation test_animation(float frames = 31.f) {
    MotionAnimation animation([frames](const std::string& name, std::span<const std::pair<AttributeName, AttributeName>>) {
        return PlaybackTree{ClipNode{name, PlaybackClip(frames, 30.f, 1.f, 0, {})}};
    });
    animation.skater_animation_flags = 0u;
    return animation;
}

const MotionChannels::Channel* find_channel(MotionAnimation& animation, std::string_view name) {
    for (const auto& c : animation.channels.list())
        if (c.name == name) return &c;
    return nullptr;
}
// Name of the clip a channel plays (BindPose -> ClipNode, or a transition's target).
std::string channel_clip(const MotionChannels::Channel& c) {
    const PlaybackTree* tree = &c.tree;
    for (;;) {
        if (const auto* bind = std::get_if<BindPose>(&tree->node)) tree = &*bind->motion;
        else if (const auto* transition = std::get_if<PlaybackTransition>(&tree->node)) tree = &*transition->to;
        else break;
    }
    const auto* clip = std::get_if<ClipNode>(&tree->node);
    return clip ? clip->name : std::string("(not a clip)");
}

// ---------------------------------------------------------------- skate-core tests/point_graph.rs
void point_graph_tests() {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    // unordered_endpoint_comparison_selects_the_final_value
    const input::PointGraph<3> graph{{0.f, 1.f, 2.f}, {3.f, 5.f, 7.f}};
    check(graph.evaluate(nan) == 7.f, "point_graph: NaN input selects the final value");
    const input::PointGraph<3> last_key_nan{{0.f, 1.f, nan}, graph.y};
    check(last_key_nan.evaluate(0.5f) == 7.f, "point_graph: NaN final key selects the final value");
    // unordered_interior_key_does_not_select_an_interval
    const input::PointGraph<4> interior{{0.f, nan, 1.f, 2.f}, {0.f, 99.f, 10.f, 20.f}};
    check(interior.evaluate(1.5f) == 15.f, "point_graph: NaN interior key does not select an interval");
    // finite_endpoints_and_interpolation_remain_unchanged
    const input::PointGraph<3> finite{{0.f, 1.f, 2.f}, {0.f, 2.f, 8.f}};
    const std::pair<float, float> cases[] = {{-1.f, 0.f}, {0.f, 0.f}, {0.5f, 1.f}, {1.f, 2.f}, {1.5f, 5.f}, {2.f, 8.f}, {3.f, 8.f}};
    for (const auto& [in, expected] : cases)
        check(finite.evaluate(in) == expected, "point_graph: finite evaluate(" + std::to_string(in) + ")");
}

// ---------------------------------------------------------------- motion_hippy_jump.rs
void hippy_jump_tests() {
    // tu3_update_uses_fixed_tick_and_exact_attribute_case
    air::HippyJumpSettings settings;
    for (std::size_t i = 0; i < 8; ++i) {
        settings.antic_length_to_hippy_height.x[i] = static_cast<float>(i);
        settings.antic_length_to_hippy_height.y[i] = static_cast<float>(i) * 2.f;
    }
    air::HippyJumpState state;
    auto animation = test_animation();
    state.begin();
    state.update(animation, settings);
    check(word(state.elapsed) == word(1.f / 60.f), "HippyJumpAntic advances exactly 1/60");
    const auto written = animation.pending_parameter(encode_name("TrickHeight"));
    check(written.has_value(), "TU3 HippyJumpAntic must publish TrickHeight");
    check(written && std::fabs(*written - 2.f / 60.f) < 1.0e-6f, "HippyJumpAntic TrickHeight value");
    // Native encoding 823C3C78 folds ASCII case.
    check(encode_name("TrickHeight") == encode_name("trickheight"), "TrickHeight encoding folds ASCII case");
    state.end();
    check(!state.active && state.elapsed == 0.f, "HippyJumpAntic End clears the record");
}

// ---------------------------------------------------------------- motion_finger_flip.rs
void finger_flip_tests() {
    // finger_flip_release_regrab_bounds_and_reentry
    air::FingerFlipSettings settings;
    settings.minimum = 0.f;
    settings.maximum = 0.5f;
    for (std::size_t i = 0; i < 8; ++i) {
        settings.curve.x[i] = static_cast<float>(i) / 14.f;
        settings.curve.y[i] = 1.f - static_cast<float>(i) / 7.f;
    }
    air::FingerFlipState state;
    state.begin();
    check(state.update(true, 0.25f, settings) == 1.f, "finger flip: regrab clamps to minimum");
    check(std::fabs(state.update(false, 0.125f, settings) - 0.75f) < 1e-6f, "finger flip: release 0.125");
    check(std::fabs(state.update(false, 0.125f, settings) - 0.5f) < 1e-6f, "finger flip: release 0.25");
    check(std::fabs(state.update(true, 0.125f, settings) - 0.75f) < 1e-6f, "finger flip: regrab reverses");
    check(state.update(false, 1.f, settings) == 0.f, "finger flip: clamps to maximum");
    check(state.update(false, 1.f, settings) == 0.f, "finger flip: stays at maximum");
    check(state.elapsed == 0.5f, "finger flip: elapsed at maximum");
    state.begin();
    check(state.elapsed == 0.f, "finger flip: Begin resets");
    check(state.update(true, 0.25f, settings) == 1.f, "finger flip: reentry");
}

// ---------------------------------------------------------------- C++-only: prelanding query
air::SpinSettings spin_settings() {
    air::SpinSettings s;
    for (std::size_t i = 0; i < 8; ++i) {
        s.map.x[i] = static_cast<float>(i) / 7.f;
        s.map.y[i] = static_cast<float>(i) / 7.f;
        s.landing_distance.x[i] = static_cast<float>(i) / 7.f;
        s.landing_distance.y[i] = 2.f;
    }
    s.blend_out = 1.f;
    s.blend_in = 1.f;
    s.maximum_acceleration = 10.f;
    s.maximum_delta = 10.f;
    s.final_height = 1.f;
    s.height_velocity = 0.5f;
    s.on_deck_height = 0.5f;
    s.override_x = 0.5f;
    s.override_velocity_y = -2.f;
    return s;
}

void near_landing_tests() {
    const auto s = spin_settings();
    air::PrelandingPhysical p;
    p.com_velocity_y = -1.f;
    p.air_normal_144_y = 1.f;
    check(!p.near_landing(s), "near_landing: no source flag is false");
    p.offboard_316 = true;
    p.offboard_time_32 = 0.9f; // (1 - 0.5) / 0.5 = 1
    check(p.near_landing(s), "near_landing: offboard 316 under the deck time");
    p.offboard_time_32 = 1.1f;
    check(!p.near_landing(s), "near_landing: offboard 316 over the deck time");
    p.com_velocity_y = 0.f;
    p.offboard_time_32 = 0.9f;
    check(!p.near_landing(s), "near_landing: non-descending velocity is false");
    p.com_velocity_y = -1.f;
    p.air_444 = true;
    check(p.override_prelanding(s) && !p.near_landing(s), "near_landing: override 444 suppresses");
    p.air_444 = false;
    p.air_normal_144_y = 0.5f;
    p.animation_16_x = -0.75f;
    check(p.override_prelanding(s), "override_prelanding: tilt and velocity override");
    p.com_velocity_y = -3.f;
    check(!p.override_prelanding(s), "override_prelanding: velocity at or below the override");
    p = air::PrelandingPhysical{};
    p.com_velocity_y = -1.f;
    p.air_normal_144_y = 1.f;
    p.air_437 = true;
    p.animation_height_72 = 0.5f; // (1 - 0.5) / 0.5 * 2 = 2
    p.air_normal_36 = 5.f;
    p.air_remaining_184 = 1.5f;
    check(p.near_landing(s), "near_landing: air 437 under the scaled time");
    p.air_remaining_184 = 2.5f;
    check(!p.near_landing(s), "near_landing: air 437 over the scaled time");
    p.air_437 = false;
    p.offboard_319 = true;
    p.offboard_time_32 = 1.1f;
    check(p.near_landing(s), "near_landing: offboard 319 under 0x3f99999a");
    p.offboard_time_32 = bits(0x3f99999au);
    check(!p.near_landing(s), "near_landing: offboard 319 strict comparison");
}

// ---------------------------------------------------------------- C++-only: air leg extension
air::AirLegSettings air_leg_settings() {
    air::AirLegSettings s;
    s.going_up_speed = 0.25f;
    s.going_down_speed = 2.f;
    s.minimum_height = 0.1f;
    s.preland_velocity = 1.f;
    s.preland_final_height = 0.5f;
    s.offboard_multiplier = 0.5f;
    s.arm_extension = {{0.f, 1.f, 2.f, 3.f}, {0.f, 10.f, 20.f, 30.f}};
    return s;
}

void air_leg_tests() {
    const auto s = air_leg_settings();
    air::AirLegPhysical p;
    p.com_velocity = {0.f, 1.f, 0.f, 0.f};
    p.com_position = {0.f, 2.f, 0.f, 0.f};
    p.system_up = {0.f, 1.f, 0.f, 0.f};
    p.right_toe = {0.f, 0.5f, 0.f, 0.f};
    p.left_toe = {0.f, 0.25f, 0.f, 0.f};
    p.animation_height = 0.8f;
    p.remaining_air_time = 1.f;

    air::AirLegState state;
    check(state.needs_initial_attribute() && !state.needs_prelanding_query(p), "air leg: fresh state queries the initial attribute");
    auto out = state.update(air::Bone::Board, p, s, 0.5f, std::nullopt, false);
    check(state.mode == 1 && out[0] == 0.8f && out[1] == 0.f, "air leg: first update seeds the animation height");
    out = state.update(air::Bone::Board, p, s, 0.5f, std::nullopt, false);
    check(out[0] == std::fma(-0.5f, 0.25f, 0.8f), "air leg: ascending FNMSUBS");
    p.com_velocity = {0.f, -1.f, 0.f, 0.f};
    check(state.needs_prelanding_query(p), "air leg: descending mode 1 queries prelanding");
    const float before = out[0];
    out = state.update(air::Bone::Board, p, s, 0.5f, std::nullopt, false);
    check(state.mode == 2 && out[0] == std::fma(-1.f, 0.5f, before) && out[1] == 5.f, "air leg: descending speed and extension");
    out = state.update(air::Bone::Board, p, s, 0.5f, std::nullopt, true);
    check(state.mode == 3 && out[0] == std::fma(0.5f, 1.f, std::fma(-1.f, 0.5f, before)) && out[1] == 10.f,
          "air leg: preland on prepare");

    air::AirLegState toe;
    out = toe.update(air::Bone::RightToe, p, s, 0.5f, std::nullopt, false);
    check(toe.mode == 2 && out[0] == 1.5f, "air leg: right toe seeds com-to-toe along up");
    air::AirLegState seeded;
    AnimationAttribute attribute;
    attribute.kind = 0;
    attribute.payload[0] = word(0.33f);
    out = seeded.update(air::Bone::LeftToe, p, s, 0.5f, attribute, false);
    check(out[0] == 0.33f, "air leg: float attribute seeds the height");
    air::AirLegState vector_seed;
    vector_seed.height = 7.f;
    attribute.kind = 1;
    out = vector_seed.update(air::Bone::Board, p, s, 0.5f, attribute, false);
    check(out[0] == 7.f, "air leg: nonfloat attribute leaves the height");
    air::AirLegState offboard_preland;
    offboard_preland.mode = 3;
    offboard_preland.height = 1.f;
    out = offboard_preland.update(air::Bone::LeftToe, p, s, 0.5f, std::nullopt, false);
    check(out[0] == std::fma(0.5f, 1.f, 1.f) * 0.5f, "air leg: off-board preland multiplier");

    check(!air::prepare_to_land(false, std::nullopt, p, s), "prepare_to_land: no physical query");
    check(air::prepare_to_land(true, std::nullopt, p, s), "prepare_to_land: missing FullExtension");
    AnimationAttribute full;
    full.kind = 0;
    full.payload[0] = word(0.2f);
    check(air::prepare_to_land(true, full, p, s), "prepare_to_land: below final height");
    full.payload[0] = word(0.9f);
    check(!air::prepare_to_land(true, full, p, s), "prepare_to_land: enough remaining air time");
    p.remaining_air_time = 0.1f;
    check(air::prepare_to_land(true, full, p, s), "prepare_to_land: not enough remaining air time");
}

// ---------------------------------------------------------------- C++-only: BodySpin controller
void body_spin_tests() {
    const auto s = spin_settings();
    auto animation = test_animation();
    air::SpinState state;
    state.update(animation, 1, 0, true, {0, 0}, false, std::nullopt, s);
    check(state.mode == 1, "BodySpin: active ground trick enters mode 1");
    animation.motion_intents.insert("BodySpin", 0.5f);
    state.update(animation, 1, 0, true, {0, 0}, false, std::nullopt, s);
    const auto* front = find_channel(animation, "IA_BODYSPIN_OLLIE_FS_0_N");
    check(state.mode == 2 && front && state.front == 0.5f && state.previous_spin == 0.5f,
          "BodySpin: spin above 0.3 opens the frontside channel");
    check(front && front->playback.influence == 0.5f, "BodySpin: frontside influence written");
    state.update(animation, 1, 0, true, {0, 0}, true, std::nullopt, s);
    const auto* back = find_channel(animation, "IA_BODYSPIN_OLLIE_BS_0_N");
    check(back && state.back == 0.5f && state.front == 0.f && state.previous_spin == -0.5f,
          "BodySpin: mirrored spin opens the backside channel and blends the front out");
    state.update(animation, 1, 0, true, {1, 0}, false, std::nullopt, s);
    check(state.mode == 4, "BodySpin: busy hands park the controller");
    air::SpinState airborne;
    check(thrown([&] { airborne.update(animation, 2, 0, false, {0, 0}, false, std::nullopt, s); }) ==
              "BodySpin airborne branch requires actual prelanding physical outputs",
          "BodySpin: airborne branch requires prelanding");
}

// ---------------------------------------------------------------- C++-only: CharacterGesture
gesture::CharacterGestureInputs gesture_inputs(const IntentMap& intents) {
    return gesture::CharacterGestureInputs{intents, {0u, 0u}, 1u, true, true, false, 0.42f,
                                           std::array<std::uint32_t, 4>{5u, 6u, 7u, 8u}, false, false};
}

void character_gesture_tests() {
    auto animation = test_animation();
    gesture::CharacterGesture state;
    IntentMap none;
    check(!state.update(animation, gesture_inputs(none)).has_value(), "CharacterGesture: idle publishes nothing");

    IntentMap start;
    start.insert("GestureLeftStart", 1.f);
    const auto published = state.update(animation, gesture_inputs(start));
    // Left = direction 0 -> selection index 2 -> catalog 7 (B_GSTR_DUNNO).
    check(published && *published == gesture::GesturePublication{7u, false}, "CharacterGesture: start publishes the selection");
    const auto* both = find_channel(animation, "GestureBoth");
    check(both && channel_clip(*both) == "B_GSTR_DUNNO_BOTH_INTO", "CharacterGesture: INTO plays on GestureBoth");
    check(state.active && state.stage == 0 && state.direction == 0 && state.hands == 0, "CharacterGesture: start state");
    check(animation.pending_parameter(encode_name("GstrDistToCog")) == 0.42f, "CharacterGesture: GstrDistToCog");

    // Run the INTO clip out; the cycle starts once it is within a tenth of its end.
    bool cycled = false;
    for (int tick = 0; tick < 120 && !cycled; ++tick) {
        animation.advance(1.f / 60.f, 0.f);
        state.update(animation, gesture_inputs(none));
        cycled = state.stage == 1;
    }
    both = find_channel(animation, "GestureBoth");
    check(cycled && both && channel_clip(*both) == "B_GSTR_DUNNO_BOTH_CYC", "CharacterGesture: INTO sequences into CYC");

    IntentMap brake = start;
    brake.insert("ForceBrake", 1.f);
    gesture::CharacterGesture braked;
    auto fresh = test_animation();
    check(!braked.update(fresh, gesture_inputs(brake)).has_value(), "CharacterGesture: ForceBrake suppresses a start");

    state.end(animation);
    check(!state.active && state.stage == -1 && state.direction == -1 && state.hands == -1, "EndGesture clears the owner");
    check(!state.update(animation, gesture_inputs(none)).has_value(), "CharacterGesture: ended owner publishes nothing");

    gesture::CharacterGesture missing;
    auto other = test_animation();
    auto inputs = gesture_inputs(start);
    inputs.selections.reset();
    check(thrown([&] { missing.update(other, inputs); }) == "CharacterGesture needs the actual skater gesture selections",
          "CharacterGesture: selections are required");
    inputs.selections = std::array<std::uint32_t, 4>{0u, 0u, 40u, 0u};
    check(thrown([&] { missing.update(other, inputs); }) == "Invalid stock gesture selection 40",
          "CharacterGesture: invalid catalog index");
}

// ---------------------------------------------------------------- data-gated: settings vs listing
// Keyed by numeric_name of class/key/field, so a plain name and its Hash_
// spelling (the retail vault omits some names) resolve to the same entry.
using ListingKey = std::array<std::uint64_t, 3>;
ListingKey listing_key(const std::string& path) {
    const auto first = path.find('/'), second = path.find('/', first + 1);
    return {numeric_name(path.substr(0, first)), numeric_name(path.substr(first + 1, second - first - 1)),
            numeric_name(path.substr(second + 1))};
}

std::map<ListingKey, std::vector<std::uint32_t>> read_listing(const std::filesystem::path& path) {
    std::map<ListingKey, std::vector<std::uint32_t>> out;
    const std::uint64_t anim_motion = numeric_name("anim_motion"), animation = numeric_name("animation");
    std::ifstream file(path);
    std::string line;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> columns;
        std::stringstream stream(line);
        for (std::string column; std::getline(stream, column, '\t');) columns.push_back(column);
        if (columns.size() < 7) continue;
        const std::uint64_t class_id = numeric_name(columns[0]);
        if (class_id != anim_motion && class_id != animation) continue;
        std::vector<std::uint32_t> words;
        const std::string& hex = columns[6];
        for (std::size_t i = 0; i + 8 <= hex.size(); i += 8) words.push_back(static_cast<std::uint32_t>(std::stoul(hex.substr(i, 8), nullptr, 16)));
        out[{class_id, numeric_name(columns[1]), numeric_name(columns[3])}] = std::move(words);
    }
    return out;
}

void settings_tests(const std::filesystem::path& game_data, const std::filesystem::path& listing_path) {
    const auto db = game_data / "big" / "db.big";
    if (!std::filesystem::exists(db) || !std::filesystem::exists(listing_path)) {
        std::printf("skip: air settings check needs %s and %s\n", db.string().c_str(), listing_path.string().c_str());
        return;
    }
    const auto data = StockCollections::load(db);
    const auto listing = read_listing(listing_path);
    const auto expect = [&](const std::string& field) -> const std::vector<std::uint32_t>& {
        static const std::vector<std::uint32_t> empty;
        const auto it = listing.find(listing_key(field));
        check(it != listing.end(), "listing has " + field);
        return it == listing.end() ? empty : it->second;
    };
    const auto scalar = [&](float value, const std::string& field) {
        const auto& w = expect(field);
        check(w.size() == 1 && w[0] == word(value), "settings " + field);
    };
    const auto knots = [&](const auto& g, const std::string& field, std::size_t x_offset, std::size_t y_offset) {
        const auto& w = expect(field);
        bool ok = w.size() > y_offset + g.x.size() - 1;
        for (std::size_t i = 0; ok && i < g.x.size(); ++i) ok = w[x_offset + i] == word(g.x[i]) && w[y_offset + i] == word(g.y[i]);
        check(ok, "settings " + field + " knots");
    };

    const auto spin = air::load_spin_settings(data);
    knots(spin.map, "anim_motion/body_spin/spin_map", 0, 8);
    scalar(spin.blend_out, "anim_motion/body_spin/spin_influence_blendout");
    scalar(spin.blend_in, "anim_motion/body_spin/spin_influence_blendin");
    scalar(spin.maximum_acceleration, "anim_motion/body_spin/spin_clamp_influence_deltadelta");
    scalar(spin.maximum_delta, "anim_motion/body_spin/spin_clamp_influence_delta");
    scalar(spin.final_height, "anim_motion/inair_disttocog/preland_final_disttocom");
    scalar(spin.height_velocity, "anim_motion/inair_disttocog/preland_disttocom_vel");
    scalar(spin.on_deck_height, "anim_motion/inair_disttocog/landingondeck_disttocog");
    scalar(spin.override_x, "anim_motion/body_tilt/overide_preland_x");
    scalar(spin.override_velocity_y, "anim_motion/body_tilt/overide_preland_velY");
    knots(spin.landing_distance, "animation/default/LandingDistanceScalarVsNormalY", 0, 8);
    // Spot values from the listing (blend-out 0x3DCCCCCD, final distance 1.0, velY -2).
    check(word(spin.blend_out) == 0x3DCCCCCDu && word(spin.final_height) == 0x3F800000u &&
              word(spin.override_velocity_y) == 0xC0000000u,
          "spin settings spot values");

    const auto leg = air::load_air_leg_settings(data);
    scalar(leg.going_up_speed, "anim_motion/inair_disttocog/goingup_disttocog_speed");
    scalar(leg.going_down_speed, "anim_motion/inair_disttocog/goingdown_disttocog_speed");
    scalar(leg.minimum_height, "anim_motion/inair_disttocog/min_inair_disttocog");
    scalar(leg.preland_velocity, "anim_motion/inair_disttocog/preland_disttocom_vel");
    scalar(leg.preland_final_height, "anim_motion/inair_disttocog/preland_final_disttocom");
    scalar(leg.offboard_multiplier, "anim_motion/inair_disttocog/offboard_preland_disttocom_vel_multiplier");
    knots(leg.arm_extension, "anim_motion/inair_disttocog/lo_air_arm_extend", 4, 8);
    check(word(leg.going_up_speed) == 0x3E4CCCCDu && word(leg.arm_extension.x[2]) == 0x3E60160Cu,
          "air leg settings spot values");

    const auto hippy = air::load_hippy_jump_settings(data);
    knots(hippy.antic_length_to_hippy_height, "anim_motion/hippy_flip/antic_length_to_hippy_height", 4, 12);

    const auto flip = air::load_finger_flip_settings(data);
    const auto& flip_words = expect("anim_motion/Hash_41DB0C4F82003A15/Hash_E0C1407B688858AD");
    check(flip_words.size() == 20 && flip_words[0] == word(flip.minimum) && flip_words[2] == word(flip.maximum),
          "finger flip timer bounds");
    knots(flip.curve, "anim_motion/Hash_41DB0C4F82003A15/Hash_E0C1407B688858AD", 4, 12);
    check(word(flip.maximum) == 0x3F000000u && word(flip.curve.y[0]) == 0x3F800000u, "finger flip spot values");
    std::printf("air settings: body_spin, inair_disttocog, hippy_flip and finger flip match the listing\n");
}

// ---------------------------------------------------------------- data-gated: stock graph
void stock_graph_tests(const std::filesystem::path& root, const std::filesystem::path& game_data) {
    const auto graph_path = root / "private" / "stock" / "data" / "state" / "MotionGraph_OnBoard.stategraph";
    const auto db = game_data / "big" / "db.big";
    if (!std::filesystem::exists(graph_path) || !std::filesystem::exists(root / "private" / "stock" / "data" / "anim" / "OnBoard.abin") ||
        !std::filesystem::exists(db)) {
        std::printf("skip: stock air graph checks need the stock graph, banks and db.big\n");
        return;
    }
    const auto data = StockCollections::load(db);
    const auto motion_graph = graph::load_graph(graph_path);
    auto metadata = std::make_shared<const AnimationMetadata>(AnimationBanks::load(root).metadata());
    motion::MotionSettings settings;
    settings.spin = air::load_spin_settings(data);
    settings.air_leg = air::load_air_leg_settings(data);
    settings.hippy_jump = air::load_hippy_jump_settings(data);
    settings.finger_flip = air::load_finger_flip_settings(data);
    const auto finger_flip = *settings.finger_flip;
    const auto hippy = *settings.hippy_jump;
    PlaybackContext context;
    context.is_switch = false;
    context.is_mirrored = false;
    context.board_available = true;
    context.pro_skater = encode_name("");
    auto host = motion::MotionHost::from_graph(motion_graph, std::move(settings), metadata, context);
    const auto& behaviors = motion_graph.runtime.operations.behaviors;
    const auto operation = [&](std::size_t b) -> const motion::MotionOperation& { return host.operations[host.remap.behaviors[b]]; };

    // graph_host/tests/motion_finger_flip.rs stock_finger_flip_crash_node_3080_lifecycle_and_intent_source.
    const std::size_t behavior = 3080;
    const auto* flip_op = behavior < behaviors.size() ? std::get_if<motion::stock::Operation>(&operation(behavior)) : nullptr;
    check(flip_op && flip_op->kind == motion::stock::Operation::Kind::FingerFlipOut, "The reported stock behavior must bind FingerFlipOut");
    if (flip_op && flip_op->kind == motion::stock::Operation::Kind::FingerFlipOut) {
        const std::string intent = flip_op->grab_intent;
        check(!intent.empty() && intent.find('$') == std::string::npos, "authored intent must be resolved");
        const graph::Frame frame{0.125f, std::nullopt, std::nullopt, {}};
        const auto grabbing = encode_name("Grabbing");
        host.allocate(behavior, frame);
        host.execute(behavior, frame, motion::begin_phase);
        check(!host.animation.pending_parameter(grabbing), "finger flip Begin writes nothing");
        // Raw AG input cannot substitute for the MG intent read by virtual 16.
        host.action_intents.insert(intent, 1.f);
        host.execute(behavior, frame, motion::update_phase);
        const auto released = host.animation.pending_parameter(grabbing);
        check(released && *released >= 0.f && *released < 1.f, "finger flip released value in [0, 1)");
        // Native membership test treats zero as present and reverses the timer.
        host.animation.motion_intents.insert(intent, 0.f);
        host.execute(behavior, frame, motion::update_phase);
        check(host.animation.pending_parameter(grabbing) == 1.f, "finger flip zero-valued intent is present");
        host.animation.motion_intents.remove(intent);
        for (int i = 0; i < 6; ++i) host.execute(behavior, frame, motion::update_phase);
        check(host.animation.pending_parameter(grabbing) == 0.f, "finger flip runs out to the curve end");
        host.execute(behavior, frame, motion::end_phase);
        check(host.animation.pending_parameter(grabbing) == 0.f, "finger flip End writes nothing");
        // Reentry resets private time, but Begin/End do not publish a parameter.
        host.execute(behavior, frame, motion::begin_phase);
        check(host.animation.pending_parameter(grabbing) == 0.f, "finger flip reentry Begin writes nothing");
        host.execute(behavior, frame, motion::update_phase);
        check(host.animation.pending_parameter(grabbing) == released, "finger flip reentry restarts the timer");

        std::optional<std::size_t> second;
        for (std::size_t id = 0; id < host.remap.behaviors.size() && !second; ++id) {
            const auto* other = std::get_if<motion::stock::Operation>(&operation(id));
            if (id != behavior && other && other->kind == motion::stock::Operation::Kind::FingerFlipOut) second = id;
        }
        check(second.has_value(), "stock graph has separate finger-flip exit nodes");
        if (second) {
            host.allocate(*second, frame);
            host.execute(*second, frame, motion::begin_phase);
            host.execute(*second, frame, motion::update_phase);
            check(host.animation.pending_parameter(grabbing) == released, "second finger flip node has its own timer");
            host.execute(behavior, frame, motion::update_phase);
            const auto after = host.animation.pending_parameter(grabbing);
            check(after && released && *after < *released, "first finger flip node keeps advancing");
        }
        check(host.animation.motion_attributes.empty(), "writes a tree parameter, not a physics packet");
        std::printf("stock finger flip %zu: intent %s, released Grabbing %.9g (curve end %.9g)\n", behavior, intent.c_str(),
                    released ? static_cast<double>(*released) : -1.0, static_cast<double>(finger_flip.curve.y[7]));
    }

    // C++-only routing checks for the other air/gesture leaves on stock nodes.
    const graph::Frame frame{1.f / 60.f, std::nullopt, std::nullopt, {}};
    const auto find_behavior = [&](auto predicate) -> std::optional<std::size_t> {
        for (std::size_t b = 0; b < behaviors.size(); ++b)
            if (predicate(operation(b))) return b;
        return std::nullopt;
    };
    const auto run = [&](std::size_t b, motion::Phase phase) { return thrown([&] { host.execute(b, frame, phase); }); };
    host.animation.skater_animation_flags = 0u;

    if (const auto b = find_behavior([](const auto& op) { return std::holds_alternative<air::AirLegOperation>(op); })) {
        const auto& leg = std::get<air::AirLegOperation>(operation(*b));
        host.allocate(*b, frame);
        check(run(*b, motion::begin_phase).empty(), "ControlAirLegExtension Begin is empty");
        check(run(*b, motion::update_phase) == "Air leg extension requires completed physical output",
              "ControlAirLegExtension requires the physical output");
        air::AirLegPhysical p;
        p.com_velocity = {0.f, 1.f, 0.f, 0.f};
        p.system_up = {0.f, 1.f, 0.f, 0.f};
        p.animation_height = 0.75f;
        host.air_leg_physical = p;
        check(run(*b, motion::update_phase).empty(), "ControlAirLegExtension Update with its physical output");
        check(host.animation.pending_parameter(leg.height).has_value() && host.animation.pending_parameter(encode_name("extend")).has_value(),
              "ControlAirLegExtension writes its height and extend");
    } else {
        check(false, "stock graph has ControlAirLegExtension");
    }

    if (const auto b = find_behavior([](const auto& op) { return std::holds_alternative<motion::op::BodySpin>(op); })) {
        host.allocate(*b, frame);
        check(run(*b, motion::update_phase) == "BodySpin requires physicalcategory", "BodySpin requires the physical category");
        host.condition_inputs.physical_state = motion::PhysicalStateInputs{1u, false, {}};
        check(run(*b, motion::update_phase) == "BodySpin requires physicalstate", "BodySpin requires the gameplay state");
        host.gameplay_conditions = motion::stock::GameplayConditions{};
        check(run(*b, motion::update_phase).empty(), "BodySpin Update on the ground");
    } else {
        check(false, "stock graph has BodySpin");
    }

    if (const auto b = find_behavior([](const auto& op) {
            const auto* s = std::get_if<motion::stock::Operation>(&op);
            return s && s->kind == motion::stock::Operation::Kind::HippyJumpAntic;
        })) {
        host.allocate(*b, frame);
        check(run(*b, motion::begin_phase).empty() && run(*b, motion::update_phase).empty(), "HippyJumpAntic Begin/Update");
        const float expected = input::PointGraph<8>{hippy.antic_length_to_hippy_height.x, hippy.antic_length_to_hippy_height.y}.evaluate(1.f / 60.f);
        check(host.animation.pending_parameter(encode_name("TrickHeight")) == expected, "HippyJumpAntic writes the stock curve");
        check(run(*b, motion::end_phase).empty(), "HippyJumpAntic End");
    } else {
        check(false, "stock graph has HippyJumpAntic");
    }

    if (const auto b = find_behavior([](const auto& op) { return std::holds_alternative<motion::op::CharacterGesture>(op); })) {
        host.allocate(*b, frame);
        check(run(*b, motion::update_phase) == "CharacterGesture requires original physical and hostgesture publication",
              "CharacterGesture requires the gesture publication");
        host.gesture_physical = motion::native::GesturePhysical{true, false, std::array<std::uint32_t, 4>{0u, 1u, 2u, 3u}, false, false};
        host.playback_context.board_available.reset();
        check(run(*b, motion::update_phase) == "CharacterGesture requires boardheldbyte311", "CharacterGesture requires byte 311");
        host.playback_context.board_available = true;
        check(run(*b, motion::update_phase) == "CharacterGesture requires actualheight", "CharacterGesture requires the height");
        host.crouching_physical = motion::riding::crouching::Physical{};
        host.gesture_publication = gesture::GesturePublication{1u, true};
        check(run(*b, motion::update_phase).empty() && !host.gesture_publication, "idle CharacterGesture retires the publication");
    } else {
        check(false, "stock graph has CharacterGesture");
    }
    if (const auto b = find_behavior([](const auto& op) { return std::holds_alternative<motion::op::EndGesture>(op); })) {
        host.gesture_publication = gesture::GesturePublication{1u, true};
        check(run(*b, motion::begin_phase).empty() && !host.gesture_publication, "EndGesture tears down the owner");
    }
}
} // namespace

int main(int argc, char** argv) {
    try {
        point_graph_tests();
        hippy_jump_tests();
        finger_flip_tests();
        near_landing_tests();
        air_leg_tests();
        body_spin_tests();
        character_gesture_tests();
        const std::filesystem::path root = argc > 1 ? argv[1] : "";
        const std::filesystem::path game_data = argc > 2 ? argv[2] : "";
        const std::filesystem::path listing =
            argc > 3 ? std::filesystem::path(argv[3])
                     : std::filesystem::path(__FILE__).parent_path() / ".." / ".." / ".." / "research" / "private" / "anim-collections" /
                           "collections.tsv";
        settings_tests(game_data, listing);
        stock_graph_tests(root, game_data);
    } catch (const std::exception& error) {
        std::printf("FAIL exception: %s\n", error.what());
        return 1;
    }
    if (failures) {
        std::printf("%d failures\n", failures);
        return 1;
    }
    std::printf("anim motion family air: all passed\n");
    return 0;
}
