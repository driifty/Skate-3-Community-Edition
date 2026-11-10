#include "skate3/anim/input/intentions.hpp"
#include "skate3/anim/input/native_math.hpp"

namespace skate3::anim::input {

namespace {
float axis(const DerivedControllerInput& controller, std::size_t slot) { return bits(controller.words()[slot]); }
constexpr float pi = bits(0x40490fdb);
} // namespace

// ---- riding_intentions.rs ---------------------------------------------------
std::vector<Intent> produce_riding(const DerivedControllerInput& controller, std::uint32_t actor_flags,
                                   PushPreferences preferences) {
    const auto& words = controller.words();
    const std::uint32_t previous = words[6];
    const std::uint32_t current = words[13];
    const std::array<float, 2> left{bits(words[7]), bits(words[8])};
    const bool allowed = (actor_flags & (1u << 11)) == 0;
    const auto held = [&](unsigned bit) { return (current & (1u << bit)) != 0 && allowed; };
    const auto is_new = [&](unsigned bit, std::size_t timer) {
        return held(bit) && ((previous & (1u << bit)) == 0 || bits(words[timer]) < bits(0x3e99999a) /* 0.3 */);
    };
    bool right = held(21);
    bool left_push = held(23);
    bool new_right = is_new(21, 20);
    bool new_left = is_new(23, 22);
    const float angle = left_stick_angle(left[0], left[1]);
    const float from_forward = angle >= 0.0f ? pi - angle : -pi - angle;
    const float length = magnitude(std::fma(left[1], left[1], left[0] * left[0]));
    if (preferences.automatic_push_enabled && allowed && !(right || left_push || new_right || new_left) &&
        std::fabs(from_forward) < bits(0x3f19999a) /* 0.6 */ && length > bits(0x3f4ccccd) /* 0.8 */) {
        if (preferences.automatic_push_right) {
            right = true;
            new_right = true;
        } else {
            left_push = true;
            new_left = true;
        }
    }
    if ((actor_flags & (1u << 6)) != 0 && (right || new_right) && (left_push || new_left)) {
        right = left_push = new_right = new_left = false;
    }
    std::vector<Intent> output;
    output.reserve(20);
    const auto emit = [&](std::string_view name, float value) { output.push_back({name, value}); };
    if ((current & (1u << 20)) != 0 && (actor_flags & (1u << 7)) == 0) emit("Brake", 1.0f);
    // ==== skate3-phys ==== (Skate 2 port's Skate 3 riding_intentions.rs; TU3 Fill 825999F0 checked)
    // 8259A214..A2C8, emitted at 8259AAA4: a new press of either push button or the brake.
    const auto rising = [&](unsigned bit) { return (current & (1u << bit)) != 0 && (previous & (1u << bit)) == 0; };
    if (rising(23) || rising(21) || rising(20)) emit("ExitGrind", 1.0f);
    // 8259A510..A53C, emitted at 8259AD94: the left stick's angle from forward and its magnitude drive the stick
    // pump, unless the automatic push owns the stick.
    if (!(preferences.automatic_push_enabled && allowed) && (left[0] != 0.0f || left[1] != 0.0f)) {
        emit("AutoPumpAngle", from_forward);
        emit("AutoPumpMag", length);
    }
    if (new_right || new_left) emit("NewPush", 1.0f);
    if (right) {
        emit("RightPush", 1.0f);
        emit("Pushing", 1.0f);
    }
    if (left_push) {
        emit("LeftPush", 1.0f);
        emit("Pushing", 1.0f);
    }
    // 8259AC1C..AC54: ordered pair from current left X; actor 1908 bit 1 gates both.
    if (left[0] != 0.0f && (actor_flags & (1u << 1)) == 0) {
        emit("BodySpin", left[0]);
        emit("PhysBodySpin", left[0]);
    }
    // 8259ACDC..ACE8: KickTurn from current left X, not shaped Turn.
    if (left[0] != 0.0f && (actor_flags & 1u) == 0) emit("KickTurn", left[0]);
    const SteeringIntentions steering = produce_steering(left, actor_flags);
    if (steering.hard_turn_crouch) emit("HardTurnCrouch", *steering.hard_turn_crouch);
    if (steering.hard_turn) emit("HardTurn", *steering.hard_turn);
    // 8259A398..A424, key 8259AE30..AE3C: the stick crouch ramp is multiplied by
    // literal zero (f24); two fsel select the MAXIMUM of it and the triggers. An
    // active gate can therefore emit Crouch with value zero.
    const float absolute = std::fabs(angle);
    const float start = bits(0x3ff5c28f); // 1.92
    const float end = bits(0x40166666);   // 2.35
    float ramp;
    if (absolute <= start) ramp = 0.0f;
    else if (absolute < end) ramp = ((absolute - start) * bits(0x4014d655)) * length;
    else ramp = length;
    const float stick_crouch = ramp * 0.0f;
    const float left_trigger = bits(words[11]);
    const float right_trigger = bits(words[12]);
    if (absolute > start || left_trigger > 0.0f || right_trigger != 0.0f) {
        const float trigger = left_trigger - right_trigger >= -0.0f ? left_trigger : right_trigger;
        emit("Crouch", stick_crouch - trigger >= -0.0f ? stick_crouch : trigger);
    }
    if (steering.turn) emit("Turn", *steering.turn);
    // 8259A430..A50C windows; 8259AECC..AF5C gates only actor bit 8.
    if ((actor_flags & (1u << 8)) == 0 && length > bits(0x3f666666) /* 0.89999998 */) {
        const float slide_scale = bits(0x3e8f62a8); // 0.28004956
        const float half_pi = bits(0x3fc90fdb);
        const float window = bits(0x3f68f5c3); // 0.91000003
        if (angle > 0.0f && angle < window) emit("RightSlideStart", 1.0f);
        if (angle > -window && angle < 0.0f) emit("LeftSlideStart", 1.0f);
        if (angle > -2.0f && angle < half_pi) emit("LeftSlide", -((angle + 2.0f) * slide_scale));
        if (angle > -half_pi && angle < 2.0f) emit("RightSlide", (2.0f - angle) * slide_scale);
    }
    // 8259A54C/554 current raw flags bit 28; 8259AF68..7C GrabWorld while held.
    if ((current & (1u << 28)) != 0) emit("GrabWorld", 1.0f);
    return output;
}

// ==== skate3-phys ==== TU3 Fill 8259A6C0..A75C, emitted at 8259ADC8 as `NoInput` 1.0 (Skate 2 port's Skate 3
// riding_intentions.rs no_input): no stick, push, trigger, brake (bit 20), right bumper (bit 28) or board toggle (bit 22
// without bit 29, off a locked air trajectory). `pushing` = any final NewPush / Pushing after the automatic push and the
// simultaneous-push suppression. The graph attaches it as the `NoInput` attribute (Processed2472 bit 23), which runs the
// coasting friction's no-input timer (physics_friction NoInputTime / FrictionVsSpeed_NoInput).
bool no_input(const DerivedControllerInput& controller, bool pushing, bool air_reckoning_active) {
    const auto& words = controller.words();
    const auto held = [&](unsigned bit) { return (words[13] & (1u << bit)) != 0; };
    const bool toggle = !air_reckoning_active && !held(29) && held(22);
    return !(axis(controller, 7) != 0.0f || axis(controller, 8) != 0.0f || axis(controller, 9) != 0.0f ||
             axis(controller, 10) != 0.0f || held(20) || pushing || axis(controller, 11) == 1.0f ||
             axis(controller, 12) == 1.0f || axis(controller, 11) > 0.0f || axis(controller, 12) > 0.0f || held(28) || toggle);
}

// ---- steering_intentions.rs -------------------------------------------------
SteeringIntentions produce_steering(std::array<float, 2> left, std::uint32_t actor_flags_1908) {
    const float x = left[0], y = left[1];
    const float angle = left_stick_angle(x, y);
    const float absolute = std::fabs(angle);
    const float length = (x == 0.0f && y == 0.0f) ? 0.0f : magnitude(std::fma(y, y, x * x));
    const float signed_length = x >= 0.0f ? length : -length;
    float turn;
    if (y > 0.0f) {
        if (absolute > bits(0x40433333)) turn = 0.0f;
        else if (absolute > bits(0x40166666)) turn = ((bits(0x40433333) - absolute) * bits(0x3fb6db6d)) * signed_length;
        else turn = signed_length;
    } else {
        turn = x;
    }
    const bool active = length > bits(0x3f666666) && !(absolute > bits(0x3fb1eb85)) && !(absolute < bits(0x3f68f5c3));
    float hard = (absolute - bits(0x3fb1eb85)) * bits(0xc0055556);
    const float minimum = bits(0x3a83126f);
    hard = hard - minimum >= 0.0f ? hard : minimum;
    hard = angle >= 0.0f ? hard : -hard;
    const bool allowed = (actor_flags_1908 & 1u) == 0;
    SteeringIntentions result;
    if (turn != 0.0f && allowed) result.turn = turn;
    if (active && allowed) {
        result.hard_turn = hard;
        result.hard_turn_crouch = std::fabs(hard * bits(0x3f59999a));
    }
    return result;
}

// ---- trick_intentions.rs ----------------------------------------------------
std::vector<Intent> produce_trick(const DerivedControllerInput& controller, std::uint32_t actor_flags, bool rust_reference) {
    const auto& words = controller.words();
    const float left_trigger = bits(words[11]);
    const float right_trigger = bits(words[12]);
    const float right_x = bits(words[9]);
    const float right_y = bits(words[10]);
    // 825992D8 advances grab timers only at exactly 1.0; air grabs use > 0.
    const bool left_ground = left_trigger == 1.0f;
    const bool right_ground = right_trigger == 1.0f;
    const bool left_air = left_trigger > 0.0f;
    const bool right_air = right_trigger > 0.0f;
    std::vector<Intent> output;
    output.reserve(12);
    const auto emit = [&](std::string_view name, float value) { output.push_back({name, value}); };
    if (left_ground) emit("LeftGroundGrab", 1.0f);
    if (left_air) emit("LeftAirGrab", 1.0f);
    if (right_ground) emit("RightGroundGrab", 1.0f);
    if (right_air) emit("RightAirGrab", 1.0f);
    const std::uint32_t previous_flags = words[6];
    const std::uint32_t current_flags = words[13];
    // 8259A9E4..AA54: B publishes Dismount while held, NewDismount on the rise
    // (names 82F84B20 -> 830BE378, 82F84B08 -> 830C07AC).
    constexpr std::uint32_t dismount_button = 1u << 20;
    if ((current_flags & dismount_button) != 0) {
        emit("Dismount", 1.0f);
        if ((previous_flags & dismount_button) == 0) emit("NewDismount", 1.0f);
    }
    // 8259AE44..AE8C: DarkCatch while B or RB is held (r25, 8259A5E0..A600) unless actor+1908 bit 4 is set (extrwi 1,27
    // of the word saved at 82599A38..A44); NewDarkCatch inside that block on a rising edge of either button on its own
    // (r24, 8259A57C..A5DC: B rose or RB rose), so pressing RB while B is held is a new catch.
    constexpr std::uint32_t b_button = 1u << 20, rb_button = 1u << 28;
    const auto rose = [&](std::uint32_t bit) { return (current_flags & bit) != 0 && (previous_flags & bit) == 0; };
    if (rust_reference) {
        constexpr std::uint32_t dark_flags = b_button | rb_button;
        if ((current_flags & dark_flags) != 0) emit("DarkCatch", 1.0f);
        if ((current_flags & dark_flags) != 0 && (previous_flags & dark_flags) == 0) emit("NewDarkCatch", 1.0f);
    } else if ((current_flags & (b_button | rb_button)) != 0 && (actor_flags & 0x10u) == 0) {
        emit("DarkCatch", 1.0f);
        if (rose(b_button) || rose(rb_button)) emit("NewDarkCatch", 1.0f);
    }
    // F_825999F0 (Hex-Rays 714-727): BoardAdjustAngle / BoardAdjustMag are the same native atan (atan(x / -y) with the
    // quadrant selections) and refined-rsqrt magnitude of the right stick that AnticAngle / AnticMag publish, gated on
    // the magnitude != 0.
    if (rust_reference) {
        const float magnitude_rust = std::sqrt(std::fma(right_x, right_x, right_y * right_y));
        if (magnitude_rust > 0.0f) {
            emit("BoardAdjustAngle", std::atan2(right_x, -right_y));
            emit("BoardAdjustMag", magnitude_rust);
        }
        if (right_x != 0.0f) emit("TweakX", right_x);
        if (right_y != 0.0f) emit("TweakY", right_y);
    } else {
        const float board_adjust_magnitude = magnitude(std::fma(right_x, right_x, right_y * right_y));
        if (board_adjust_magnitude != 0.0f) {
            emit("BoardAdjustAngle", left_stick_angle(right_x, right_y));
            emit("BoardAdjustMag", board_adjust_magnitude);
        }
        // 8259AC5C..AC90: TweakX / TweakY are published together when either right-stick axis is non-zero.
        if (right_x != 0.0f || right_y != 0.0f) {
            emit("TweakX", right_x);
            emit("TweakY", right_y);
        }
    }
    // 8259A554/8259AF60: current packed bit 28 (RB), no actor gate.
    if ((current_flags & (1u << 28)) != 0) emit("GrabWorld", 1.0f);
    // 8259BB18 with the CURRENT raw input; names 82F84F28..82F84F98.
    if (right_x != 0.0f) emit("HandPlantTweakX", right_x);
    if (right_y != 0.0f) emit("HandPlantTweakY", right_y);
    for (const auto& [bit, name] : {std::pair<unsigned, std::string_view>{20, "HandPlantDismount"},
                                    {21, "HandPlantOneFootRight"}, {23, "HandPlantOneFootLeft"}})
        if ((current_flags & (1u << bit)) != 0) emit(name, 1.0f);
    return output;
}

// ---- anticipation_intentions.rs ---------------------------------------------
std::vector<Intent> produce_anticipation(const DerivedControllerInput& controller) {
    const float x = axis(controller, 9);
    const float y = axis(controller, 10);
    if (x == 0.0f && y == 0.0f) return {};
    return {{"AnticMag", magnitude(std::fma(x, x, y * y))}, {"AnticAngle", left_stick_angle(x, y)}};
}

// ---- manual_intentions.rs ---------------------------------------------------
std::vector<Intent> produce_manual(const DerivedControllerInput& controller, std::uint32_t actor_flags) {
    std::vector<Intent> intents;
    intents.reserve(2);
    if ((actor_flags & (1u << 9)) != 0) return intents;
    const float x = axis(controller, 9);
    const float y = axis(controller, 10);
    // 82599BC8..9C40: x*x + rounded(y*y), then two rsqrt refinements.
    const float length = magnitude(std::fma(x, x, y * y));
    if (y != 0.0f) intents.push_back({"Manual", y > 0.0f ? length : -length});
    // 820997B8/822F9274: strictly greater, independent of the Manual gate.
    const float threshold = bits(0x3f666666);
    if (length > threshold) {
        const float brake = (length - threshold) * bits(0x411ffffe);
        intents.push_back({"ManualBrake", y > 0.0f ? brake : -brake});
    }
    return intents;
}

// ---- gameplay_gestures.rs ---------------------------------------------------
std::vector<Intent> produce_gameplay_gestures(const DerivedControllerInput& controller) {
    const std::uint32_t previous = controller.words()[6];
    const std::uint32_t current = controller.words()[13];
    if ((current & ((1u << 29) | (1u << 28))) != 0) return {};
    struct Direction { unsigned bit; std::string_view start, held; };
    constexpr std::array<Direction, 4> directions{{{26, "GestureDownStart", "GestureDownHeld"},
                                                   {25, "GestureLeftStart", "GestureLeftHeld"},
                                                   {24, "GestureRightStart", "GestureRightHeld"},
                                                   {27, "GestureUpStart", "GestureUpHeld"}}};
    std::vector<Intent> out;
    out.reserve(8);
    // All starts precede held intents.
    for (const auto& d : directions)
        if ((current & (1u << d.bit)) != 0 && (previous & (1u << d.bit)) == 0) out.push_back({d.start, 1.0f});
    for (const auto& d : directions)
        if ((current & (1u << d.bit)) != 0) out.push_back({d.held, 1.0f});
    return out;
}

// ---- grind_intentions.rs ----------------------------------------------------
std::vector<Intent> produce_grind(const DerivedControllerInput& controller) {
    const float left_x = axis(controller, 7);
    const float right_x = axis(controller, 9);
    const float right_y = axis(controller, 10);
    // Skate 3 adds both X axes (Skate 2 825FB4C8 uses right X alone).
    const float sum = left_x + right_x;
    const float lower = -1.0f - sum >= 0.0f ? -1.0f : sum;
    const float translation = 1.0f - lower >= 0.0f ? lower : 1.0f;
    std::vector<Intent> out;
    for (const Intent& intent : {Intent{"GrindBalanceX", -left_x}, Intent{"PhysGrindTranslation", translation},
                                 Intent{"PhysGrindStabilityNudge", left_x}, Intent{"PhysGrindUpDown", right_y}})
        if (intent.value != 0.0f) out.push_back(intent);
    return out;
}

// ---- wipeout_intentions.rs --------------------------------------------------
std::vector<Intent> produce_wipeout(const DerivedControllerInput& controller, std::uint32_t actor_flags_1908,
                                    std::uint32_t physical_flags_204) {
    const auto& words = controller.words();
    const std::uint32_t old_buttons = words[6];
    const std::uint32_t buttons = words[13];
    const auto value = [&](std::size_t slot) { return bits(words[slot]); };
    const auto rising = [&](unsigned bit) { return (old_buttons & (1u << bit)) == 0 && (buttons & (1u << bit)) != 0; };
    const auto trigger_edge = [&](std::size_t previous, std::size_t current) {
        return value(previous) != 1.0f && value(current) == 1.0f;
    };
    std::vector<Intent> output;
    output.reserve(7);
    // 8259BC7C..BCEC: both names always exist, including disabled zeros.
    const bool gesture = (physical_flags_204 & 0x80u) != 0;
    output.push_back({"WipeoutGestureX", gesture ? value(9) : 0.0f});
    output.push_back({"WipeoutGestureY", gesture ? value(10) : 0.0f});
    const bool control = (physical_flags_204 & 0x100u) != 0;
    const float x = control ? value(7) : 0.0f;
    const float y = control ? value(8) : 0.0f;
    if (x != 0.0f) output.push_back({"WipeoutControlX", x});
    if (y != 0.0f) output.push_back({"WipeoutControlY", y});
    // 8259BD28..BDBC: raw rising edges.
    if (rising(21) || rising(23)) output.push_back({"WipeOutRecover", 1.0f});
    // 8259BDCC..BEF0: full triggers, both stick buttons and a fresh edge;
    // actor disable bit 6 gates the request.
    if ((actor_flags_1908 & 0x40u) == 0 && value(11) == 1.0f && value(12) == 1.0f &&
        (buttons & 0xC000'0000u) == 0xC000'0000u &&
        (trigger_edge(4, 11) || trigger_edge(5, 12) || rising(31) || rising(30)))
        output.push_back({"WipeOutRequest", 1.0f});
    // 8259BEFC..BF3C: only the second trigger's new full endpoint.
    if ((physical_flags_204 & 0x40u) != 0 && trigger_edge(5, 12)) output.push_back({"WipeOutPushOff", 1.0f});
    return output;
}

// ---- offboard_intentions.rs -------------------------------------------------
std::array<Intent, 3> produce_object_move(const DerivedControllerInput& controller, const ObjectMoveCurves& curves) {
    const float lx = axis(controller, 7);
    const float ly = axis(controller, 8);
    const float rx = axis(controller, 9);
    // Fill 82599C4C..82599DB8: the active byte (either axis nonzero, unordered counts as nonzero) and the magnitude
    // fma(ly, ly, lx * lx) with two rsqrt refinements; Fill passes both (84(r1), f21) to 8259C4B0.
    const bool active = lx != 0.0f || ly != 0.0f;
    float z = 0.0f, x = 0.0f, rotate = 0.0f; // 82165A10
    if (active) {
        const float magnitude_left = magnitude(std::fma(ly, ly, lx * lx));
        // 8259C504..8259C60C: atan(lx / -ly) with the quadrant / vertical selections (the shared left-stick angle).
        const float angle = left_stick_angle(lx, ly);
        // 8259C618..8259C644: turns * 0x3E22F983 (82139A60), the fraction above floor, minus 1 above 0.5, * 2 pi (82139A50).
        const float turns = angle * bits(0x3e22f983);
        const float fraction = turns - std::floor(turns);
        const float wrapped = (fraction - (fraction > 0.5f ? 1.0f : 0.0f)) * bits(0x40c90fdb);
        const float sign = wrapped >= 0.0f ? 1.0f : -1.0f; // fsel f29: 8231A844 / 8216DEE0
        const float input = std::fabs(wrapped) * bits(0x3ea2f983); // 1 / pi (822F8610)
        rotate = (curves.rotate.evaluate(input) * sign) * magnitude_left; // 8259C694..8259C6B4
        x = curves.x.evaluate(input) * lx;                                 // 8259C6EC..8259C70C
        z = curves.z.evaluate(input) * ly;                                 // 8259C74C..8259C764
    }
    // 8259C768..8259C7B4: Rot = clamp(right X + rotate, -1, 1) with the native fsel pair.
    const float sum = rx + rotate;
    const float lower = -1.0f - sum >= 0.0f ? -1.0f : sum;
    const float rotation = 1.0f - lower >= 0.0f ? lower : 1.0f;
    return {Intent{"OB_ObjectMvZ", z}, Intent{"OB_ObjectMvX", x}, Intent{"OB_ObjectMvRot", rotation}};
}

std::vector<Intent> produce_offboard_discrete(const DerivedControllerInput& controller, std::uint32_t actor_flags,
                                              bool air_reckoning_active, const ObjectMoveCurves* object_move) {
    const auto& words = controller.words();
    const std::uint32_t previous = words[6];
    const std::uint32_t current = words[13];
    const auto value = [&](std::size_t slot) { return bits(words[slot]); };
    const auto held = [&](unsigned bit) { return (current & (1u << bit)) != 0; };
    const auto rising = [&](unsigned bit) { return held(bit) && (previous & (1u << bit)) == 0; };
    std::vector<Intent> output;
    output.reserve(12);
    const auto emit = [&](std::string_view name, float v) { output.push_back({name, v}); };
    // 8259AA8C invokes 8259C260 before the later toggle/sprint publications.
    if (rising(23)) emit("OB_Jump", 1.0f);
    const float right_x = value(9);
    const float right_y = value(10);
    if (right_x != 0.0f) emit("OB_LookAtX", right_x);
    if (right_y != 0.0f) emit("OB_LookAtY", right_y);
    const bool drop_board = value(4) != 1.0f && value(11) == 1.0f;
    const bool throw_board = value(5) != 1.0f && value(12) == 1.0f;
    if (drop_board) emit("OB_DropBoard", 1.0f);
    if (throw_board) emit("OB_ThrowBoard", 1.0f);
    if (drop_board || throw_board) emit("OB_RetrieveBoard", 1.0f);
    if (held(28) || held(30)) emit("OB_DoAirBodyTweak", 1.0f);
    emit("OB_AirBodyTweakX", right_x);
    emit("OB_AirBodyTweakY", right_y);
    // 8259AAA0: 8259C4B0 runs right after 8259C260 returns.
    if (object_move)
        for (const Intent& i : produce_object_move(controller, *object_move)) output.push_back(i);
    // 8259A604..A6C0 computes both; 8259AF80 gates only NewToggle by actor bit 10.
    if (!air_reckoning_active && !held(29) && held(22)) {
        // Native bge does not take the branch for unordered timer values.
        if ((rising(22) || !(value(23) >= bits(0x3cf5c28f))) && (actor_flags & (1u << 10)) == 0)
            emit("NewToggleOffBoardState", 1.0f);
        emit("ToggleOffBoardState", 1.0f);
    }
    if (!(value(21) > 0.0f) && value(20) > 0.0f) emit("OB_Sprint", 1.0f);
    return output;
}

namespace {
float dot3(const std::array<float, 4>& a, const std::array<float, 4>& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

std::array<float, 4> safe_unit(const std::array<float, 4>& vector) {
    const float squared = dot3(vector, vector);
    float inverse = reciprocal_square_root_estimate(squared);
    for (int i = 0; i < 2; ++i) {
        const float correction = std::fma(-squared, inverse * inverse, 1.0f);
        inverse = std::fma(inverse * 0.5f, correction, inverse);
    }
    const float length = squared == 0.0f ? 0.0f : squared * inverse;
    // Initializer 82F826F8 supplies 830BD350 from 82181A88: length threshold 1e-6.
    if (length > bits(0x358637bd))
        return {vector[0] * inverse, vector[1] * inverse, vector[2] * inverse, vector[3] * inverse};
    return {};
}
} // namespace

std::array<Intent, 4> produce_offboard_analog(const DerivedControllerInput& controller,
                                              const OffboardAnalogObservation& observation) {
    const std::array<float, 4> stick{axis(controller, 7), 0.0f, axis(controller, 8), 0.0f};
    std::array<float, 4> horizontal = observation.effective_skeleton_z;
    horizontal[1] = 0.0f;
    const auto forward = safe_unit(horizontal);
    float result;
    if (observation.biped_correction) {
        const auto& normal = *observation.biped_correction;
        std::array<float, 4> negative{};
        for (std::size_t i = 0; i < 4; ++i) negative[i] = bits(word(normal[i]) ^ 0x8000'0000u);
        const float projection = dot3(stick, negative);
        const float lower = -projection >= 0.0f ? 0.0f : projection;
        const float coefficient = 1.0f - lower >= 0.0f ? lower : 1.0f;
        // 8259A994 ble takes only ordered <=; unordered follows the zero branch.
        if (!(dot3(safe_unit(stick), negative) <= bits(0x3f666666))) {
            result = 0.0f;
        } else {
            std::array<float, 4> corrected{};
            for (std::size_t i = 0; i < 4; ++i) corrected[i] = std::fma(normal[i], coefficient, stick[i]);
            result = dot3(forward, corrected);
        }
    } else {
        result = dot3(forward, stick);
    }
    return {Intent{"OB_Mag", result}, Intent{"OB_BipedWorldZ", stick[2]}, Intent{"OB_BipedWorldX", stick[0]},
            Intent{"OB_BipedStickMag", magnitude(dot3(stick, stick))}};
}

} // namespace skate3::anim::input
