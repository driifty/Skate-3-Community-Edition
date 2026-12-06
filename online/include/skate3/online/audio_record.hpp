#pragma once
// Online play: a skater's audio record as the replay frame's audio lists (NetFrame audio_floats / audio_words), as the
// Skate 2 Rust port codes it (skate2-core `online/audio_record.rs`): the PhysOut values AudioPresentation::FillSkaterData
// (0x827f4c48) reads (Skate 2's SkaterAudioPhysOut), its floats in field order, its integers, then its flags packed 32 to
// a word. The world positions (the centre of mass, the deck, its wheels) travel as offsets from the skater's root.
//
// Every game that receives the record plays the remote skater from it (the Rust port: its second CSTATE_Player; this
// port: BoardRollingAudio's remote board), so both games hear each other's skaters. The field order is the Rust port's
// `visit`; a record of another layout (fewer values) does not decode.
#include <array>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace skate3::online {

struct SkaterAudioCollision {
    std::array<float, 8> contact_force{};
    std::array<float, 8> slide_speed{};
    std::array<std::int32_t, 8> audio_surface_type{};
    bool is_groin_contact = false, is_face_contact = false;
    float vehicle_impact = 0, skater_impact = 0, pedestrian_impact = 0;
    bool operator==(const SkaterAudioCollision&) const = default;
};

using Lanes = std::array<float, 4>;

// Skate 2's SkaterAudioPhysOut (the Rust port's names; vectors are four lanes, W unused).
struct SkaterAudioRecord {
    Lanes centre_of_mass{}, centre_of_mass_velocity{}, hips_mat_y{};
    Lanes foot_l_vel_deck_space{}, foot_r_vel_deck_space{}, foot_left_vel{}, foot_right_vel{};
    Lanes torso_angular_vel{}, right_foot_angular_vel{}, left_foot_angular_vel{};
    float absorption_compression = 0;
    Lanes average_limb_speed{};
    bool is_wipeout_over = false, is_left_foot_on_deck = false, is_right_foot_on_deck = false, is_grabbing_left = false,
         is_grabbing_right = false;
    Lanes effective_transform_y{}, deck_nose_dir{}, deck_position{};
    std::array<Lanes, 4> wheel_pos{};
    Lanes deck_velocity{};
    float skateboard_surface_speed = 0, deck_tilt = 0, wheel_hardness = 0, time_in_known_air = 0, traj_collision_time = 0,
          jump_height = 0;
    std::uint32_t foot_plant_surface_id = 0, hand_plant_surface_id = 0;
    bool is_skateboard_airborne = false, is_starting_to_jump = false, is_foot_planting = false, is_left_foot_planting = false,
         is_right_foot_planting = false, hand_plant_grabbing = false;
    std::int32_t num_wheels_in_contact = 0, front_truck_audio_surface_type = 0, back_truck_audio_surface_type = 0,
                 deck_audio_surface_type = 0;
    float deck_slide_speed = 0;
    std::array<std::int32_t, 4> wheel_audio_surface_type{}; // the wheels' surface tags (the physics' audio surface ids)
    std::array<std::int32_t, 4> wheel_surface_pattern{};
    bool is_front_truck_in_contact = false, is_back_truck_in_contact = false, is_deck_in_contact = false;
    std::int32_t physics_state = 0;
    bool is_foot_braking = false, is_manual_braking = false, is_physically_pushing = false, is_generally_pushing = false,
         is_generally_pushing_right_foot = false, is_wiping_out = false, is_manual = false, is_reverting = false;
    float turn = 0;
    Lanes ground_up_vector{}, deck_local_xyz_angular_speed{};
    float wheel_slide = 0, jump_fraction = 0;
    std::int32_t grind_type = 0;
    float grind_impact_speed = 0, averaged_deck_contact_force = 0;
    std::int32_t grind_audio_surface_type = 0, off_board_jump_landing = 0, hippy_jump_strength = 0;
    std::array<float, 4> wheel_impact_strength{};
    std::array<bool, 4> wheel_landed{};
    SkaterAudioCollision averaged_skeleton_collision_info{};
    bool is_grinding = false, is_on_stairs = false, is_walking_up = false, is_walking_down = false, push_mongo = false;
    std::int32_t line_score = 0, wipedout_trick_score = 0, banked_point_change_this_frame = 0, audio_banked_point_change = 0,
                 raw_scorable_id = -1;
    std::uint32_t left_foot_surface_id = 0, right_foot_surface_id = 0;
    bool is_grabbing_object = false, left_foot_down = false, right_foot_down = false, is_unmounting = false,
         is_air_dismount = false, is_holding_skateboard = false, is_jumping = false, is_starting_standing_jump = false;
    float momentum_meter_multiplier = 0, overall_wipeout_duration = 0, contact_force_total_during_wipeout = 0;
    bool hom_bail_in_progress = false, hom_effect_enabled = false;
    std::uint32_t hom_score = 0;
    // Not a field of Skate 2's record (kept out of `visit`): the board is dark side up (Skate 3's dark catch, the graph's IsDark),
    // which the Contacts of a game that hears this skater needs for the inverted catch, the flick-out scrape and the dark landing.
    // It travels in the top bit of the last flag word (kCeBoardDarkBit), which the record's 43 flags leave free and the Skate 2
    // port's unflatten never looks at (it reads the flags it knows by position), so a Skate 2 game is not affected by it.
    bool ce_board_dark = false;
    bool operator==(const SkaterAudioRecord&) const = default;
};

namespace audio_record_detail {

// The Rust port's `visit`: every field in one fixed order, for both directions.
template <class Fields>
void visit(SkaterAudioRecord& r, Fields& f) {
    const auto lanes = [&f](Lanes& values) { for (float& value : values) f.real(value); };
    lanes(r.centre_of_mass);
    lanes(r.centre_of_mass_velocity);
    lanes(r.hips_mat_y);
    lanes(r.foot_l_vel_deck_space);
    lanes(r.foot_r_vel_deck_space);
    lanes(r.foot_left_vel);
    lanes(r.foot_right_vel);
    lanes(r.torso_angular_vel);
    lanes(r.right_foot_angular_vel);
    lanes(r.left_foot_angular_vel);
    f.real(r.absorption_compression);
    lanes(r.average_limb_speed);
    f.flag(r.is_wipeout_over);
    f.flag(r.is_left_foot_on_deck);
    f.flag(r.is_right_foot_on_deck);
    f.flag(r.is_grabbing_left);
    f.flag(r.is_grabbing_right);
    lanes(r.effective_transform_y);
    lanes(r.deck_nose_dir);
    lanes(r.deck_position);
    for (Lanes& wheel : r.wheel_pos) lanes(wheel);
    lanes(r.deck_velocity);
    f.real(r.skateboard_surface_speed);
    f.real(r.deck_tilt);
    f.real(r.wheel_hardness);
    f.real(r.time_in_known_air);
    f.real(r.traj_collision_time);
    f.real(r.jump_height);
    f.word(r.foot_plant_surface_id);
    f.word(r.hand_plant_surface_id);
    f.flag(r.is_skateboard_airborne);
    f.flag(r.is_starting_to_jump);
    f.flag(r.is_foot_planting);
    f.flag(r.is_left_foot_planting);
    f.flag(r.is_right_foot_planting);
    f.flag(r.hand_plant_grabbing);
    f.integer(r.num_wheels_in_contact);
    f.integer(r.front_truck_audio_surface_type);
    f.integer(r.back_truck_audio_surface_type);
    f.integer(r.deck_audio_surface_type);
    f.real(r.deck_slide_speed);
    for (std::int32_t& value : r.wheel_audio_surface_type) f.integer(value);
    for (std::int32_t& value : r.wheel_surface_pattern) f.integer(value);
    f.flag(r.is_front_truck_in_contact);
    f.flag(r.is_back_truck_in_contact);
    f.flag(r.is_deck_in_contact);
    f.integer(r.physics_state);
    f.flag(r.is_foot_braking);
    f.flag(r.is_manual_braking);
    f.flag(r.is_physically_pushing);
    f.flag(r.is_generally_pushing);
    f.flag(r.is_generally_pushing_right_foot);
    f.flag(r.is_wiping_out);
    f.flag(r.is_manual);
    f.flag(r.is_reverting);
    f.real(r.turn);
    lanes(r.ground_up_vector);
    lanes(r.deck_local_xyz_angular_speed);
    f.real(r.wheel_slide);
    f.real(r.jump_fraction);
    f.integer(r.grind_type);
    f.real(r.grind_impact_speed);
    f.real(r.averaged_deck_contact_force);
    f.integer(r.grind_audio_surface_type);
    f.integer(r.off_board_jump_landing);
    f.integer(r.hippy_jump_strength);
    for (float& value : r.wheel_impact_strength) f.real(value);
    for (bool& value : r.wheel_landed) f.flag(value);
    auto& c = r.averaged_skeleton_collision_info;
    for (float& value : c.contact_force) f.real(value);
    for (float& value : c.slide_speed) f.real(value);
    for (std::int32_t& value : c.audio_surface_type) f.integer(value);
    f.flag(c.is_groin_contact);
    f.flag(c.is_face_contact);
    f.real(c.vehicle_impact);
    f.real(c.skater_impact);
    f.real(c.pedestrian_impact);
    f.flag(r.is_grinding);
    f.flag(r.is_on_stairs);
    f.flag(r.is_walking_up);
    f.flag(r.is_walking_down);
    f.flag(r.push_mongo);
    f.integer(r.line_score);
    f.integer(r.wipedout_trick_score);
    f.integer(r.banked_point_change_this_frame);
    f.integer(r.audio_banked_point_change);
    f.integer(r.raw_scorable_id);
    f.word(r.left_foot_surface_id);
    f.word(r.right_foot_surface_id);
    f.flag(r.is_grabbing_object);
    f.flag(r.left_foot_down);
    f.flag(r.right_foot_down);
    f.flag(r.is_unmounting);
    f.flag(r.is_air_dismount);
    f.flag(r.is_holding_skateboard);
    f.flag(r.is_jumping);
    f.flag(r.is_starting_standing_jump);
    f.real(r.momentum_meter_multiplier);
    f.real(r.overall_wipeout_duration);
    f.real(r.contact_force_total_during_wipeout);
    f.flag(r.hom_bail_in_progress);
    f.flag(r.hom_effect_enabled);
    f.word(r.hom_score);
}

struct Pack {
    std::vector<float> floats;
    std::vector<std::uint32_t> words, flags;
    std::uint32_t flag_count = 0;
    void real(float& value) { floats.push_back(value); }
    void integer(std::int32_t& value) { words.push_back(static_cast<std::uint32_t>(value)); }
    void word(std::uint32_t& value) { words.push_back(value); }
    void flag(bool& value) {
        if (flag_count % 32 == 0) flags.push_back(0);
        if (value) flags.back() |= 1u << (flag_count % 32);
        ++flag_count;
    }
};

struct Unpack {
    const std::vector<float>& floats;
    const std::vector<std::uint32_t>& words;
    std::size_t integers = 0; // words before the flag words
    std::size_t next_float = 0, next_word = 0, flag_count = 0;
    bool short_ = false;
    void real(float& value) {
        if (next_float < floats.size()) value = floats[next_float++];
        else short_ = true;
    }
    void integer(std::int32_t& value) {
        if (next_word < integers) value = static_cast<std::int32_t>(words[next_word++]);
        else short_ = true;
    }
    void word(std::uint32_t& value) {
        if (next_word < integers) value = words[next_word++];
        else short_ = true;
    }
    void flag(bool& value) {
        const std::size_t at = integers + flag_count / 32;
        if (at < words.size()) value = (words[at] & (1u << (flag_count % 32))) != 0;
        else short_ = true;
        ++flag_count;
    }
};

inline constexpr std::uint32_t kCeBoardDarkBit = 0x80000000u; // in the last flag word (SkaterAudioRecord::ce_board_dark)

inline std::array<Lanes*, 6> positions(SkaterAudioRecord& r) {
    return {&r.centre_of_mass, &r.deck_position, &r.wheel_pos[0], &r.wheel_pos[1], &r.wheel_pos[2], &r.wheel_pos[3]};
}

} // namespace audio_record_detail

// The record's floats, and its integers followed by its packed flags.
inline std::pair<std::vector<float>, std::vector<std::uint32_t>> flatten(const SkaterAudioRecord& record) {
    audio_record_detail::Pack pack;
    SkaterAudioRecord copy = record;
    audio_record_detail::visit(copy, pack);
    std::vector<std::uint32_t> words = std::move(pack.words);
    words.insert(words.end(), pack.flags.begin(), pack.flags.end());
    if (record.ce_board_dark && !pack.flags.empty()) words.back() |= audio_record_detail::kCeBoardDarkBit;
    return {std::move(pack.floats), std::move(words)};
}

// The record again; none when the lists are shorter than a record of this layout.
inline std::optional<SkaterAudioRecord> unflatten(const std::vector<float>& floats, const std::vector<std::uint32_t>& words) {
    static const auto layout = [] {
        audio_record_detail::Pack pack;
        SkaterAudioRecord empty;
        audio_record_detail::visit(empty, pack);
        return std::pair<std::size_t, std::size_t>{pack.words.size(), pack.flags.size()};
    }();
    const auto [integer_count, flag_words] = layout;
    if (words.size() < flag_words) return std::nullopt;
    audio_record_detail::Unpack unpack{floats, words, words.size() - flag_words};
    if (unpack.integers < integer_count) return std::nullopt;
    SkaterAudioRecord record;
    audio_record_detail::visit(record, unpack);
    if (unpack.short_) return std::nullopt;
    record.ce_board_dark = flag_words > 0 && (words.back() & audio_record_detail::kCeBoardDarkBit) != 0;
    return record;
}

// The record's world positions as offsets from the skater's root position (they stay small and change slowly).
inline SkaterAudioRecord relative_to_root(SkaterAudioRecord record, const std::array<float, 3>& root) {
    for (Lanes* position : audio_record_detail::positions(record))
        for (std::size_t axis = 0; axis < 3; ++axis) (*position)[axis] -= root[axis];
    return record;
}

// relative_to_root's offsets as world positions again, about the root position shown.
inline SkaterAudioRecord at_root(SkaterAudioRecord record, const std::array<float, 3>& root) {
    for (Lanes* position : audio_record_detail::positions(record))
        for (std::size_t axis = 0; axis < 3; ++axis) (*position)[axis] += root[axis];
    return record;
}

} // namespace skate3::online
