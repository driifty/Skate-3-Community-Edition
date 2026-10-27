// Gesture family (input/gesture_catalog.rs, motion_character_gesture.rs).
#include "skate3/anim/motion/gesture.hpp"
#include "skate3/anim/motion_host.hpp"
#include <bit>
#include <string>

namespace skate3::anim::motion::gesture {

namespace {
// Square 82B99060..99DAC; Tail 82B99E20..9AAD0; Nose 82B9AB40..9B7F0.
constexpr std::array<std::string_view, 30> common_keys{
    "Ollie",          "PopShuvit",         "FSPopShuvit",       "VarialKickflip",    "VarialHeelflip",
    "Hardflip",       "InwardHeelflip",    "360PopShuvit",      "FS360PopShuvit",    "360Flip",
    "Laserflip",      "360Hardflip",       "360InwardHeelflip", "Kickflip",          "Heelflip",
    "Nollie",         "N_PopShuvit",       "N_FSPopShuvit",     "N_VarialKickflip",  "N_VarialHeelflip",
    "N_Hardflip",     "N_InwardHeelflip",  "N_360PopShuvit",    "N_FS360PopShuvit",  "N_360Flip",
    "N_Laserflip",    "N_360Hardflip",     "N_360InwardHeelflip", "N_Kickflip",      "N_Heelflip",
};
// Tail90 map 5676, 82B9B864..9BE84.
constexpr std::array<std::string_view, 15> tail_90{
    "90_Ollie",     "90_PopShuvit", "90_FSPopShuvit", "90_VarialKickflip", "90_VarialHeelflip",
    "90_Hardflip",  "90_InwardHeelflip", "90_360PopShuvit", "90_FS360PopShuvit", "90_360Flip",
    "90_Laserflip", "90_360Hardflip", "90_360InwardHeelflip", "90_Kickflip", "90_Heelflip",
};
// TailN90 map 9460, 82B9CC18..9D238.
constexpr std::array<std::string_view, 15> tail_n90{
    "N90_Ollie",     "N90_PopShuvit", "N90_FSPopShuvit", "N90_VarialKickflip", "N90_VarialHeelflip",
    "N90_Hardflip",  "N90_InwardHeelflip", "N90_360PopShuvit", "N90_FS360PopShuvit", "N90_360Flip",
    "N90_Laserflip", "N90_360Hardflip", "N90_360InwardHeelflip", "N90_Kickflip", "N90_Heelflip",
};
// Nose90 map 3784, 82B9DFCC..9E5EC.
constexpr std::array<std::string_view, 15> nose_90{
    "90_Nollie",       "90_N_PopShuvit", "90_N_FSPopShuvit", "90_N_VarialKickflip", "90_N_VarialHeelflip",
    "90_N_Hardflip",   "90_N_InwardHeelflip", "90_N_360PopShuvit", "90_N_FS360PopShuvit", "90_N_360Flip",
    "90_N_Laserflip",  "90_N_360Hardflip", "90_N_360InwardHeelflip", "90_N_Kickflip", "90_N_Heelflip",
};
// NoseN90 map 7568, 82B9F380..9F9A0.
constexpr std::array<std::string_view, 15> nose_n90{
    "N90_Nollie",      "N90_N_PopShuvit", "N90_N_FSPopShuvit", "N90_N_VarialKickflip", "N90_N_VarialHeelflip",
    "N90_N_Hardflip",  "N90_N_InwardHeelflip", "N90_N_360PopShuvit", "N90_N_FS360PopShuvit", "N90_N_360Flip",
    "N90_N_Laserflip", "N90_N_360Hardflip", "N90_N_360InwardHeelflip", "N90_N_Kickflip", "N90_N_Heelflip",
};
} // namespace

Group parse_group(std::string_view name) {
    if (name == "Square") return Group::Square;
    if (name == "Nose") return Group::Nose;
    if (name == "Tail") return Group::Tail;
    if (name == "90Nose") return Group::Nose90;
    if (name == "90Tail") return Group::Tail90;
    if (name == "N90Nose") return Group::NoseN90;
    if (name == "N90Tail") return Group::TailN90;
    throw std::runtime_error("HasGestureIntent has undefined group `" + std::string(name) + "`");
}

bool has_intent(Group group, const std::function<bool(std::string_view)>& has) {
    for (const auto key : common_keys)
        if (has(key)) return true;
    std::span<const std::string_view> additional;
    switch (group) {
    case Group::Square:
    case Group::Nose:
    case Group::Tail: break;
    case Group::Nose90: additional = nose_90; break;
    case Group::Tail90: additional = tail_90; break;
    case Group::NoseN90: additional = nose_n90; break;
    case Group::TailN90: additional = tail_n90; break;
    }
    for (const auto key : additional)
        if (has(key)) return true;
    return false;
}

// ---------------------------------------------------------------- CharacterGesture
// motion_character_gesture.rs (82BAA320, instance 82BAADD0, helpers
// 82BAAFB0/82BAB080/82BAB258/82BAAED8).

namespace {

constexpr std::array<const char*, 3> channel_names{"GestureBoth", "GestureRight", "GestureLeft"};
constexpr float tenth = std::bit_cast<float>(0x3DCCCCCDu);

// 82F881D0..83C4 constructs this exact 37-entry table at 830BF5D8.
constexpr std::array<std::string_view, 37> gesture_names{
    "B_GSTR_AIRGUITAR",   "B_GSTR_AIRPLANE",  "B_GSTR_BOXING",     "B_GSTR_BRUCE_LEE",    "B_GSTR_CHECKTIME",
    "B_GSTR_DEVIL",       "B_GSTR_DBLE_GUN",  "B_GSTR_DUNNO",      "B_GSTR_FINGERWAG",    "B_GSTR_FISTS",
    "B_GSTR_BICEPFLEX",   "B_GSTR_FLIPTABLE", "B_GSTR_FONZ_EH",    "B_GSTR_FREEDOM",      "B_GSTR_FU_FIST",
    "B_GSTR_GETAWAY",     "B_GSTR_GETOUTTAHERE", "B_GSTR_HANDCUFFS", "B_GSTR_HIGHPUMP",   "B_GSTR_LOWPUMP",
    "B_GSTR_PREWIND",     "B_GSTR_PEACE",     "B_GSTR_POINT",      "B_GSTR_RAISEROOF",    "B_GSTR_SHAKA",
    "B_GSTR_SHRUG",       "B_GSTR_POINT_SKY", "B_GSTR_SNAP",       "B_GSTR_SOULARCH",     "B_GSTR_SPOCK",
    "B_GSTR_SURFSUP",     "B_GSTR_SWINGHIGH", "B_GSTR_SWINGLOW",   "B_GSTR_THROWARMS",    "B_GSTR_THMB_DWN",
    "B_GSTR_WINGS",       "B_GSTR_YARDSALE",
};

ChannelSettings gesture_settings(bool keep_alive, bool hold_in) {
    ChannelSettings s;
    s.priority = 0;
    s.keep_alive = keep_alive;
    s.mirrored = false;
    s.speed = 1.f;
    s.blend_in = tenth;
    s.hold_during_blend_in = hold_in;
    s.blend_out = tenth;
    s.hold_during_blend_out = true;
    s.use_attributes = false;
    return s;
}

void end_all(MotionAnimation& animation) {
    for (const std::size_t index : {std::size_t{2}, std::size_t{1}, std::size_t{0}}) animation.channels.end(channel_names[index]);
}

bool has(const IntentMap& intents, std::string_view name) { return intents.contains(name); }

std::int32_t select_start(const IntentMap& intents) {
    constexpr std::array<std::pair<std::int32_t, std::string_view>, 4> starts{{
        {3, "GestureDownStart"}, {0, "GestureLeftStart"}, {2, "GestureUpStart"}, {1, "GestureRightStart"}}};
    for (const auto& [direction, name] : starts)
        if (has(intents, name)) return direction;
    return -1;
}

// 82BAB258: suppress occupied special channels/mount actions, then choose the
// actual available hand. Offboard states 6/7 have a separate board rule.
std::int32_t select_hands(const MotionAnimation& animation, const CharacterGestureInputs& input) {
    for (const char* name : {"RetrieveBoard", "Shove", "WipeoutPushOff"})
        if (animation.channels.has(name)) return -1;
    if (has(input.motion_intents, "OB_Mount") || has(input.motion_intents, "OB_Dismount")) return -1;
    if ((input.filtered_state == 6 || input.filtered_state == 7) && !input.ground321) return input.board_held311 ? 2 : 0;
    // match (busy_hands[0] != 0, busy_hands[1] != 0).
    const bool first_busy = input.busy_hands[0] != 0;
    const bool second_busy = input.busy_hands[1] != 0;
    if (!first_busy && !second_busy) return 0;
    if (!first_busy && second_busy) return 1;
    if (first_busy && !second_busy) return 2;
    return -1;
}

std::uint32_t selection(std::int32_t direction, const std::optional<std::array<std::uint32_t, 4>>& selections) {
    std::size_t index{};
    switch (direction) {
    case 0: index = 2; break;
    case 1: index = 3; break;
    case 2: index = 0; break;
    case 3: index = 1; break;
    default: return 37;
    }
    return require(selections, "CharacterGesture needs the actual skater gesture selections")[index];
}

std::string animation_name(std::int32_t direction, std::int32_t hands, std::int32_t stage,
                           const std::optional<std::array<std::uint32_t, 4>>& selections) {
    const std::uint32_t id = selection(direction, selections);
    if (id >= gesture_names.size()) throw std::runtime_error("Invalid stock gesture selection " + std::to_string(id));
    constexpr std::array<std::string_view, 3> hand_names{"BOTH", "RIGHT", "LEFT"};
    constexpr std::array<std::string_view, 3> stage_names{"INTO", "CYC", "OUT"};
    std::string name(gesture_names[id]);
    name += '_';
    name += hand_names.at(static_cast<std::size_t>(hands));
    name += '_';
    name += stage_names.at(static_cast<std::size_t>(stage));
    return name;
}

} // namespace

void CharacterGesture::end(MotionAnimation& animation) {
    end_all(animation);
    clear_active();
    stage = -1;
}

std::optional<GesturePublication> CharacterGesture::update(MotionAnimation& animation, const CharacterGestureInputs& input) {
    bool any_channel = false;
    for (const char* name : channel_names)
        if (animation.channels.has(name)) any_channel = true;
    if (active && !any_channel) {
        stage = -1;
        clear_active();
    } else if (!active && any_channel) {
        end_all(animation);
        clear_active();
    }
    const std::array<bool, 4> held{has(input.motion_intents, "GestureLeftHeld"), has(input.motion_intents, "GestureRightHeld"),
                                   has(input.motion_intents, "GestureUpHeld"), has(input.motion_intents, "GestureDownHeld")};
    const auto held_at = [&](std::int32_t index) { return held.at(static_cast<std::size_t>(index)); };
    std::int32_t selected = select_start(input.motion_intents);
    const std::int32_t hand_choice = select_hands(animation, input);
    if (selected == -1 && direction != -1 && !held_at(direction)) {
        selected = -1;
        for (const std::int32_t candidate : {3, 0, 2, 1})
            if (held_at(candidate)) {
                selected = candidate;
                break;
            }
    }
    const bool braking = has(input.motion_intents, "ForceBrake") && !input.force_brake_bypass;
    const bool start = selected != -1 && hand_choice != -1 && !braking && (!input.suppress_up || selected != 2) &&
                       (direction == -1 || !held_at(direction)) && (!active || selected != direction);
    if (start) {
        const std::string name = animation_name(selected, hand_choice, 0, input.selections);
        direction = selected;
        stage = 0;
        TransitionSettings transition;
        transition.kind = 2;
        transition.seconds = std::bit_cast<float>(0x3E4CCCCDu);
        transition.under = 0;
        transition.matching = 0;
        transition.use_channels_from_weights = false;
        animation.transition_channel(channel_names[static_cast<std::size_t>(hand_choice)], name, gesture_settings(false, true),
                                     transition, true, true);
        // 82BAA954..AA4C ends the other two channels, in source order.
        switch (hand_choice) {
        case 0:
            animation.channels.end(channel_names[2]);
            animation.channels.end(channel_names[1]);
            break;
        case 1:
            animation.channels.end(channel_names[2]);
            animation.channels.end(channel_names[0]);
            break;
        case 2:
            animation.channels.end(channel_names[0]);
            animation.channels.end(channel_names[1]);
            break;
        default: throw std::logic_error("CharacterGesture hand selection is unreachable"); // reference unreachable!()
        }
        hands = hand_choice;
        active = true;
    } else if (active) {
        if (hands != hand_choice) {
            end_all(animation);
            // The native context-change branch preserves stage 12.
            clear_active();
        } else {
            const char* channel = channel_names[static_cast<std::size_t>(hands)];
            if (!animation.channels.in_transition(channel) && animation.channels.remaining(channel) < tenth) {
                switch (stage) {
                case 0: next_stage(animation, input, 1); break;
                case 1:
                    if (!held_at(direction)) next_stage(animation, input, 2);
                    break;
                case 2:
                    stage = -1;
                    clear_active();
                    break;
                default: break;
                }
            }
        }
    }
    if (!active) return std::nullopt;
    const std::uint32_t gesture = selection(direction, input.selections);
    set_parameter(animation, encode_name("GstrDistToCog"), input.state_offboard75 ? 1.f : input.distance_to_cog);
    return GesturePublication{gesture, direction == 3};
}

void CharacterGesture::next_stage(MotionAnimation& animation, const CharacterGestureInputs& input, std::int32_t next) {
    const std::string name = animation_name(direction, hands, next, input.selections);
    stage = next;
    // 82BAAED8 -> channel virtual 20 = 82D1D030 chooses embedded Sequence,
    // vtable 8231E1F8. It waits for the old clip's actual end; it is not a
    // zero-duration blend. The helper enables resurrection and creation.
    TransitionSettings transition;
    transition.kind = 4;
    transition.seconds = 0.f;
    transition.under = 0;
    transition.matching = 0;
    transition.use_channels_from_weights = false;
    animation.transition_channel(channel_names[static_cast<std::size_t>(hands)], name, gesture_settings(next == 1, false),
                                 transition, true, true);
}

void CharacterGesture::clear_active() {
    active = false;
    direction = -1;
    hands = -1;
}

void execute_character_gesture(MotionHost& host, CharacterGesture& state, Phase phase) {
    // motion_execute_leaf.rs: only Update has an effect (Begin/End are empty).
    if (phase != update_phase) return;
    const native::GesturePhysical physical =
        require(host.gesture_physical, "CharacterGesture requires original physical and hostgesture publication");
    const IntentMap gesture_intents = host.animation.motion_intents;
    // Braced initialization evaluates in order: the reference's field order.
    const CharacterGestureInputs inputs{
        gesture_intents,
        host.hand_services.busy_hands,
        require(host.condition_inputs.physical_state, "CharacterGesture requires filteredcategory").category,
        physical.ground321,
        require(host.playback_context.board_available, "CharacterGesture requires boardheldbyte311"),
        physical.state_offboard75,
        require(host.crouching_physical, "CharacterGesture requires actualheight").animation_height_72,
        physical.selections,
        physical.suppress_up,
        physical.force_brake_bypass,
    };
    // An inactive CharacterGesture must retire the previous publication.
    host.gesture_publication = state.update(host.animation, inputs);
}

} // namespace skate3::anim::motion::gesture
