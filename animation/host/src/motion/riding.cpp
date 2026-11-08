// Riding family (motion_riding.rs, motion_riding_conditions.rs, motion_kickturn.rs,
// set_turning / crouching / body tilt / pumping / riding fakie / bump / FakieHead
// leaves of motion_execute_leaf.rs and motion_score_execute.rs).
#include "skate3/anim/motion/riding.hpp"
#include "skate3/anim/action/conditions.hpp"
#include "skate3/anim/core/board_motion_output.hpp"
#include "skate3/anim/core/bump.hpp"
#include "skate3/anim/motion_host.hpp"
#include "skate3/anim/stock_collections.hpp"
#include <bit>
#include <cstdio>
#include <cstdlib>

namespace skate3::anim::motion::riding {

std::uint32_t native_value(ForceMode mode) {
    switch (mode) {
    case ForceMode::AnimationData: return 0;
    case ForceMode::PhysicsBoard: return 1;
    case ForceMode::AnimationBoard: return 2;
    }
    throw std::logic_error("invalid ForceMode");
}

std::optional<RidingOperation> parse(const graph::Attributes& a) {
    const auto name = operation_name(a);
    if (!name) return std::nullopt;
    RidingOperation op;
    if (*name == "CreateAttribute") {
        // 82BAE918: the always branch returns before reading set and writes
        // Update twice, leaving End's initialized zero intact.
        op.kind = RidingOperation::Kind::CreateAttribute;
        if (const auto always = optional_float(a, "always")) {
            op.values = {always, always, 0.f};
            op.set = false;
        } else if (!a.get("begin") && !a.get("update") && !a.get("end")) {
            op.values = {std::nullopt, 0.f, std::nullopt};
            op.set = false;
        } else {
            op.values = {optional_float(a, "begin"), optional_float(a, "update"), optional_float(a, "end")};
            op.set = a.boolean_byte("set", 0) != 0;
        }
        op.name = name_attribute(a, "attName", "");
    } else if (*name == "SetDistComToBoard") {
        op.kind = RidingOperation::Kind::SetDistComToBoard;
        op.name = name_attribute(a, "attribute", "");
        op.manually = a.boolean_byte("setManually", 0) != 0;
        op.adjust_for_velocity = a.boolean_byte("adjustForVel", 0) != 0;
    } else if (*name == "ForcePhysics") {
        op.kind = RidingOperation::Kind::ForcePhysics;
        const auto force = a.text("force").value_or("FOLLOW_ANIMATION_DATA");
        op.mode = force == "FORCE_PHYSICS_SKATEBOARD" ? ForceMode::PhysicsBoard
                  : force == "FORCE_ANIM_SKATEBOARD"  ? ForceMode::AnimationBoard
                                                      : ForceMode::AnimationData;
    } else if (*name == "UpdateTimeSinceTeleport") {
        op.kind = RidingOperation::Kind::TimeSinceTeleport;
    } else if (*name == "UpdateTimeSinceKickturn") {
        op.kind = RidingOperation::Kind::TimeSinceKickturn;
    } else if (*name == "UpdateManualOutTimer") {
        op.kind = RidingOperation::Kind::ManualOutTimer;
    } else if (*name == "SetManualOutTimer") {
        op.kind = RidingOperation::Kind::SetManualOutTimer;
        op.length = float_attribute_bits(a, "length", 0x3e29fbe7u); // factory 82BCA0FC
    } else {
        return std::nullopt;
    }
    return op;
}

void execute(RidingState& state, const RidingOperation& operation, Phase phase, const Frame& frame,
             MotionAnimation& animation, std::optional<std::uint32_t> physical_category,
             std::optional<float> animation_height, bool manualing) {
    using Kind = RidingOperation::Kind;
    switch (operation.kind) {
    case Kind::CreateAttribute:
        if (const auto value = operation.values[phase]) {
            // 82BAEC90 emits the graph record before setting tree data.
            animation.emit_packet(operation.name, *value);
            if (operation.set) set_parameter(animation, operation.name, *value);
        }
        break;
    case Kind::SetDistComToBoard:
        if (phase == begin_phase) {
            // 82BB04E8: source literal 0.65 only when explicitly authored.
            const float height = operation.manually
                                     ? std::bit_cast<float>(0x3f266666u)
                                     : require(animation_height, "SetDistComToBoard requires actual PhysOutAnimation distance");
            float correction = 0.f;
            if (operation.adjust_for_velocity) {
                const float v = frame.dt * state.last_good_landing_velocity;
                const float cap = std::bit_cast<float>(0x3e19999au);
                correction = cap - v >= 0.f ? v : cap;
            }
            set_parameter(animation, operation.name, height - correction);
        }
        break;
    case Kind::ForcePhysics:
        if (phase == begin_phase) state.force_mode = operation.mode;
        break;
    case Kind::TimeSinceTeleport:
        if (phase == update_phase) {
            // 82BB9058: filtered category 5 resets; all others add the controller
            // delta through 8258F968, with no imposed maximum.
            if (require(physical_category, "UpdateTimeSinceTeleport needs filtered physical state") == 5)
                state.time_since_teleport = 0.f;
            else
                state.time_since_teleport += frame.dt;
        }
        break;
    case Kind::TimeSinceKickturn: // 82BAE848 / 8258F940
        if (phase == update_phase) state.time_since_kickturn += frame.dt;
        break;
    case Kind::ManualOutTimer:
        if (phase == end_phase) {
            state.manual_out_timer = 0.f; // 82BB9260 / 8258F980
        } else if (phase == update_phase && !manualing) {
            const float remaining = state.manual_out_timer - frame.dt; // 82BB91A8 / 8258F998
            state.manual_out_timer = remaining >= 0.f ? remaining : 0.f;
        }
        break;
    case Kind::SetManualOutTimer:
        // Vtable 8232090C: Begin/Update empty; End 82BB9158 sets the length.
        if (phase == end_phase) state.manual_out_timer = operation.length;
        break;
    }
}

// ---------------------------------------------------------------- MotionRandom
MotionRandom::MotionRandom()
    // Full MotionGraph 6000/6004 start at zero, then 6008..6031 receive the
    // original 24-byte literal 821642B0.
    : words_{0u, 0u, 0xf22d0e56u, 0x883126e9u, 0xc624dd2fu, 0x0702c49cu, 0x9e353f7du, 0x6fdf3b64u} {}

std::uint32_t MotionRandom::next_u32() {
    auto& words = words_;
    const std::uint32_t last = words[7];
    const std::uint32_t previous = words[6];
    std::uint32_t sum = previous + last;
    std::uint32_t carry = (sum < last || sum < previous) ? 1u : 0u;
    words[6] = sum;
    for (std::size_t index = 5; index >= 2; --index) {
        const std::uint32_t before = words[index];
        sum = before + sum + carry;
        carry = sum < before ? 1u : 0u;
        words[index] = sum;
    }
    words[7] = last + 1u;
    if (words[7] == 0) {
        for (std::size_t index = 6; index >= 2; --index) {
            words[index] += 1u;
            if (words[index] != 0) break;
        }
    }
    words[1] += 1u;
    return words[2];
}

namespace {
core::board_motion_output::Vector3 xyz(const std::array<float, 4>& v) { return {v[0], v[1], v[2]}; }

float slope(float up_y) {
    // 82BA4DD0 / 82BA4F90 inline the same original inverse-sine polynomial as
    // DisablePushBrake 82BA5150; no clamp or absolute value precedes asin.
    return 90.0f - action::native_asin(up_y) * std::bit_cast<float>(0x42652ee1u);
}
} // namespace

bool recognizes_condition(std::string_view name) {
    return name == "RandomCond" || name == "ComVelCompare" || name == "SkateSlope" || name == "SurfaceSlope";
}

MotionRidingCondition parse_condition(const graph::Attributes& a) {
    const auto name = a.text("name").value_or("");
    MotionRidingCondition condition;
    if (name == "RandomCond") {
        condition.kind = MotionRidingCondition::Kind::Random; // factory 82BC3CE8
    } else if (name == "ComVelCompare") {
        condition.kind = MotionRidingCondition::Kind::ComVelocity;
        // Ctor 82BA3ED0 examines only the first byte (an empty string has none).
        const auto axis = a.text("axis").value_or("0");
        const char first = axis.empty() ? '\0' : axis.front();
        condition.axis = (first == 'x' || first == 'X')   ? VelocityAxis::X
                         : (first == 'y' || first == 'Y') ? VelocityAxis::Y
                         : (first == 'z' || first == 'Z') ? VelocityAxis::Z
                                                          : VelocityAxis::All;
        condition.numeric = graph::parse_numeric_condition(a);
    } else if (name == "SkateSlope") {
        condition.kind = MotionRidingCondition::Kind::SkateSlope;
        condition.numeric = graph::parse_numeric_condition(a);
    } else if (name == "SurfaceSlope") {
        condition.kind = MotionRidingCondition::Kind::SurfaceSlope;
        condition.numeric = graph::parse_numeric_condition(a);
    } else {
        throw std::runtime_error("Unknown riding condition " + std::string(name));
    }
    return condition;
}

bool evaluate(const MotionRidingCondition& condition, MotionHost& host) {
    if (condition.kind == MotionRidingCondition::Kind::Random) {
        // 82BA4D50 -> ISkaterMotionGraph 256 -> 8258FB60 -> 82970628. Advances
        // only when the graph actually evaluates this leaf.
        return (host.condition_random.next_u32() & 1u) == 0;
    }
    const auto& p = require(host.riding_conditions, "MotionGraph requires the actual COM and slope publication");
    switch (condition.kind) {
    case MotionRidingCondition::Kind::ComVelocity: {
        // 82BA3FA8 uses relative X/Z but WORLD Y. The named Skate 2 counterpart
        // reads direct XYZ, so its axis behavior differs.
        using core::board_motion_output::dot;
        const auto velocity = xyz(p.com_velocity);
        float value = 0.0f;
        switch (condition.axis) {
        case VelocityAxis::X: value = dot(velocity, xyz(p.skeleton_x)); break;
        case VelocityAxis::Y: value = velocity[1]; break;
        case VelocityAxis::Z: value = dot(velocity, xyz(p.skeleton_z)); break;
        case VelocityAxis::All: value = core::board_motion_output::length(velocity); break;
        }
        return condition.numeric.matches(value);
    }
    case MotionRidingCondition::Kind::SkateSlope: return condition.numeric.matches(slope(p.skate_up_y));
    case MotionRidingCondition::Kind::SurfaceSlope: return condition.numeric.matches(slope(p.surface_up_y));
    case MotionRidingCondition::Kind::Random: break;
    }
    throw std::logic_error("Random condition evaluated above");
}

// ---------------------------------------------------------------- SetTurning
namespace turning {
void State::enter() {
    // Native enter and allocator 82BB4138 use the same three initial values.
    elapsed = 0.0f;
    smoothed = 0.0f;
    mode = 2;
}
} // namespace turning

void execute_set_turning(MotionHost& host, const std::array<AttributeName, 5>& names, turning::State& state,
                         const Frame& frame, Phase phase) {
    if (phase == begin_phase) {
        state.enter();
    } else if (phase == update_phase) {
        const auto& physical = require(host.physical, "SetTurning requires actual PhysOutAnimation and stance outputs");
        const turning::Intents intents{host.animation.motion_intent("FakieTurn"), host.animation.motion_intent("LeftSlide"),
                                       host.animation.motion_intent("RightSlide")};
        // ISkaterAnim v12 = 82B970D8 / v28 = 82B97140 read live bits 29/30.
        // UpdateRidingFakie may have changed them earlier in this graph tick.
        const std::uint32_t flags =
            require(host.animation.skater_animation_flags, "SetTurning requires actual animation stance flags");
        const auto& settings = require(host.settings.turning, "SetTurning requires anim_carving/default turning settings");
        input::set_turning::State native{state.elapsed, state.smoothed, state.mode};
        input::set_turning::update(
            native, host.slide_latch, physical.turning, {(flags & 0x2000'0000u) != 0, (flags & 0x4000'0000u) != 0},
            frame.dt, settings, intents, [&](turning::Attribute attribute, float value) {
                std::optional<std::size_t> index;
                switch (attribute) {
                case turning::Attribute::Angle: index = 0; break;
                case turning::Attribute::Direction: index = 1; break;
                case turning::Attribute::Quickness: index = 2; break;
                case turning::Attribute::Speed: index = 3; break;
                case turning::Attribute::Holding: index = 4; break;
                default: break;
                }
                if (index) {
                    set_parameter(host.animation, names[*index], value);
                } else {
                    host.animation.emit_packet(encode_name(attribute == turning::Attribute::Turn ? "Turn" : "Slide"), value);
                }
            });
        state.elapsed = native.elapsed;
        state.smoothed = native.smoothed;
        state.mode = native.mode;
    }
}

// ---------------------------------------------------------------- Crouching
void execute_crouching(MotionHost& host, const AttributeName& name, std::optional<crouching::State>& state,
                       const Frame& frame, Phase phase) {
    if (phase == begin_phase) {
        const auto& physical = require(host.crouching_physical, "Crouching Begin requires real physical height and speed");
        state = crouching::State::begin(
            physical, require(host.settings.crouching, "Crouching requires anim_motion/crouching settings"));
    } else if (phase == update_phase) {
        const crouching::Intents intents{host.animation.motion_intent("AutoPumpAngle"),
                                         host.animation.motion_intent("AutoPumpMag"),
                                         host.animation.motion_intent("Crouch"),
                                         host.animation.motion_intent("HardTurnCrouch"),
                                         host.animation.motion_intent("Manual"),
                                         host.is_power_sliding};
        auto& current = require(state, "Crouching updated before Begin");
        const auto& physical = require(host.crouching_physical, "Crouching requires actual physical outputs");
        const auto result = current.update(physical, intents, frame.dt,
                                           require(host.settings.crouching, "Crouching requires anim_motion/crouching settings"));
        // Diagnostic (no effect on the result): SKATE3_TRACE_CROUCH=1 prints the Crouching update's
        // published height (DISTTOCOG), its state and the physical inputs every tick (stdout).
        static const bool trace = [] {
#ifdef _MSC_VER
            char* value = nullptr;
            std::size_t size = 0;
            const bool set = _dupenv_s(&value, &size, "SKATE3_TRACE_CROUCH") == 0 && value != nullptr;
            std::free(value);
            return set;
#else
            return std::getenv("SKATE3_TRACE_CROUCH") != nullptr;
#endif
        }();
        if (trace)
            std::fprintf(stdout,
                         "CROUCH height %.6f fraction %.6f delta %.6f absorbed_v %.6f filtered %.6f auto %u/%.4f | body84 %.5f "
                         "body164 %.5f body188 %.5f force516 %.5f ground520 %.5f min528 %.5f deck532 %.5f height72 %.5f\n",
                         result.height, current.fraction, current.delta_fraction, current.absorbed_velocity,
                         current.filtered_input, current.auto_state, current.auto_fraction, physical.body_84,
                         physical.body_164, physical.body_188, physical.force_516, physical.ground_force_520,
                         physical.minimum_crouch_528, physical.deck_angle_532, physical.animation_height_72);
        if (result.new_auto_pump) host.animation.emit_packet(encode_name("NewAutoPump"), 1.0f);
        if (result.player_controlled_pump) host.animation.emit_packet(encode_name("PlayerControlledPump"), 1.0f);
        set_parameter(host.animation, name, result.height);
    }
}

// ---------------------------------------------------------------- body tilt
void execute_setting_body_tilt(MotionHost& host, const AttributeName& name, body_tilt::State& state, Phase phase) {
    if (phase == update_phase && host.applying_body_tilt) {
        const bool mirrored = require(host.playback_context.is_mirrored, "SettingBodyTilt needs actual mirrored stance");
        const auto& physical = require(host.body_tilt_physical, "SettingBodyTilt needs actual PhysOut tilt and spin");
        const auto& settings = require(host.settings.body_tilt, "SettingBodyTilt requires anim_motion/body_tilt settings");
        if (const auto value = state.update(true, mirrored, physical, settings)) set_parameter(host.animation, name, *value);
    } else if (phase == update_phase) {
        // Disabled native branch updates the enable latch without reading
        // physics or emitting a parameter.
        state.disable();
    }
}

// ---------------------------------------------------------------- pumping
void execute_pumping(MotionHost& host, pumping::State& state, Phase phase) {
    static constexpr std::array<const char*, 5> names{"PUMP0", "PUMP1", "PUMP2", "PUMP3", "PUMP4"}; // 82F883C8
    if (phase == end_phase) {
        for (const char* name : names) host.animation.channels.end(name);
    } else if (phase == update_phase && host.allow_pumping) {
        std::array<bool, 5> occupied{};
        for (std::size_t i = 0; i < names.size(); ++i) occupied[i] = host.animation.channels.has(names[i]);
        const float acceleration =
            require(host.pumping_acceleration, "Pumping requires actual ground pumping acceleration");
        const auto& settings = require(host.settings.pumping, "Pumping requires anim_motion/anim_pump settings");
        const auto update = state.update(acceleration, occupied, settings);
        if (update.start) {
            ChannelSettings channel;
            channel.priority = 0;
            channel.keep_alive = false;
            channel.mirrored = false;
            channel.speed = 1.0f;
            channel.blend_in = settings.blend_in;
            channel.hold_during_blend_in = false;
            channel.blend_out = settings.blend_out;
            channel.hold_during_blend_out = true;
            channel.use_attributes = false;
            host.animation.new_channel(names[*update.start], "B_PUMP", channel);
        }
        if (update.influence) host.animation.channels.influence(names[update.influence->first], update.influence->second);
    }
}

// ---------------------------------------------------------------- riding fakie
void execute_update_riding_fakie(MotionHost& host, const riding_fakie::Settings& settings, riding_fakie::State& state,
                                 const Frame& frame, Phase phase) {
    if (phase != update_phase) return;
    auto physical = require(host.fakie_physical, "UpdateRidingFakie requires actual physical outputs");
    physical.doing_trick = host.flags.doing_trick;
    if (const auto fakie = state.update(physical, frame.dt, settings)) {
        auto& flags = require(host.animation.skater_animation_flags, "UpdateRidingFakie requires actual animation flags");
        flags = (flags & ~0x2000'0000u) | (*fakie ? 0x2000'0000u : 0u);
    }
}

// ---------------------------------------------------------------- bump
namespace bump {
std::array<float, 2> coefficients(const Settings& settings, const std::array<float, 4>& acceleration, bool mirrored) {
    core::bump::Settings native;
    native.scale_x_acc = settings.scale_x_acc;
    native.min_bump_mag = settings.min_bump_mag;
    native.min_bump_blend_value = settings.min_bump_blend_value;
    native.max_bump_mag = settings.max_bump_mag;
    return core::bump::coefficients(acceleration, mirrored, native);
}
} // namespace bump

void execute_bump_coefficients(MotionHost& host, const AttributeName& x, const AttributeName& y, Phase phase) {
    // motion_score_execute.rs: Begin only; Update/End must not recapture the impact.
    if (phase != begin_phase) return;
    const auto& acceleration = require(host.bump_acceleration, "SetBumpCoefficients requires completed acceleration");
    const bool mirrored =
        (require(host.animation.skater_animation_flags, "SetBumpCoefficients requires actual stance") & 0x4000'0000u) != 0;
    const auto values = bump::coefficients(
        require(host.settings.bump, "SetBumpCoefficients requires anim_motion/bumps settings"), acceleration, mirrored);
    set_parameter(host.animation, x, values[0]);
    set_parameter(host.animation, y, values[1]);
}

// ---------------------------------------------------------------- FakieHeadChannel
void FakieHead::update(MotionAnimation& animation, bool manualing, bool power_sliding, bool fakie) {
    const float target = manualing ? 1.0f : power_sliding ? 0.0f : 0.5f;
    if (!was_fakie && fakie) {
        ChannelSettings settings;
        settings.priority = 0;
        settings.keep_alive = true;
        settings.mirrored = false;
        settings.speed = 1.0f;
        settings.blend_in = std::bit_cast<float>(0x3e99999au);
        settings.hold_during_blend_in = false;
        settings.blend_out = std::bit_cast<float>(0x3e99999au);
        settings.hold_during_blend_out = false;
        settings.use_attributes = false;
        // Actual vtable 8231E128+16 is TransitionTo 82D1D090. The source
        // permits both resurrection and creation when missing.
        TransitionSettings transition;
        transition.kind = 2;
        transition.seconds = std::bit_cast<float>(0x3dcccccdu);
        transition.under = 0;
        transition.matching = 0;
        transition.use_channels_from_weights = false;
        animation.transition_channel("fakie", "B_FAKIE_CHANNEL", settings, transition, true, true);
        value = target;
    } else if (was_fakie && !fakie) {
        animation.channels.end("fakie");
    }
    was_fakie = fakie;
    if (fakie) {
        float delta = target - value;
        const float limit = std::bit_cast<float>(0x3c23d70au);
        const float lower = -limit - delta >= 0.0f ? -limit : delta;
        delta = limit - lower >= 0.0f ? lower : limit;
        value += delta;
        set_parameter(animation, encode_name("torso"), value);
    }
}

void execute_fakie_head(MotionHost& host, FakieHead& state, Phase phase) {
    if (phase != update_phase) return;
    const bool fakie =
        (require(host.animation.skater_animation_flags, "FakieHeadChannel requires actual animation flags") & 0x2000'0000u) != 0;
    state.update(host.animation, host.flags.manualing, host.is_power_sliding, fakie);
}

// ---------------------------------------------------------------- Collections loaders
namespace {
// turning_settings.rs curve16 / curve8 (anim_carving/default).
input::PointGraph<16> carving_curve16(const StockCollections& data, std::string_view name) {
    const auto words = data.words<36>("anim_carving", "default", name);
    input::PointGraph<16> graph;
    for (std::size_t i = 0; i < 16; ++i) {
        graph.x[i] = std::bit_cast<float>(words[4 + i]);
        graph.y[i] = std::bit_cast<float>(words[20 + i]);
    }
    return graph;
}
input::PointGraph<8> carving_curve8(const StockCollections& data, std::string_view name) {
    const auto words = data.words<20>("anim_carving", "default", name);
    input::PointGraph<8> graph;
    for (std::size_t i = 0; i < 8; ++i) {
        graph.x[i] = std::bit_cast<float>(words[4 + i]);
        graph.y[i] = std::bit_cast<float>(words[12 + i]);
    }
    return graph;
}
// crouching_settings.rs negative8 / negative4 / plain8 (anim_motion/<key>).
input::PointGraph<8> negative8(const StockCollections& data, std::string_view key, std::string_view name) {
    const auto w = data.words<20>("anim_motion", key, name);
    input::PointGraph<8> graph;
    for (std::size_t i = 0; i < 8; ++i) {
        graph.x[i] = std::bit_cast<float>(w[4 + i]);
        graph.y[i] = std::bit_cast<float>(w[12 + i]);
    }
    return graph;
}
input::PointGraph<4> negative4(const StockCollections& data, std::string_view key, std::string_view name) {
    const auto w = data.words<12>("anim_motion", key, name);
    input::PointGraph<4> graph;
    for (std::size_t i = 0; i < 4; ++i) {
        graph.x[i] = std::bit_cast<float>(w[4 + i]);
        graph.y[i] = std::bit_cast<float>(w[8 + i]);
    }
    return graph;
}
input::PointGraph<8> plain8(const StockCollections& data, std::string_view key, std::string_view name) {
    const auto w = data.words<16>("anim_motion", key, name);
    input::PointGraph<8> graph;
    for (std::size_t i = 0; i < 8; ++i) {
        graph.x[i] = std::bit_cast<float>(w[i]);
        graph.y[i] = std::bit_cast<float>(w[8 + i]);
    }
    return graph;
}
} // namespace

turning::Settings load_turning_settings(const StockCollections& data) {
    const auto real = [&](std::string_view name) { return data.real("anim_carving", "default", name); };
    turning::Settings settings;
    // Mode 0 selects layout 288/432/744; mode 1 selects 0/144/740.
    settings.remaps[0].magnitude = carving_curve16(data, "quickMagMap");
    settings.remaps[0].angle = carving_curve16(data, "quickAngleMap");
    settings.remaps[0].angle_offset = real("quickAngleOffset");
    settings.remaps[1].magnitude = carving_curve16(data, "slowMagMap");
    settings.remaps[1].angle = carving_curve16(data, "slowAngleMap");
    settings.remaps[1].angle_offset = real("slowAngleOffset");
    settings.speed_tuck = carving_curve8(data, "speed_tuck");
    settings.blend = carving_curve8(data, "blend_lean_in");
    settings.speed_threshold = real("speed_tuck_start");
    settings.maximum_delta = real("clamp_curr_lean");
    // Global 332 is anim_motion/power_slide, layout 1680.
    settings.override_turn = data.real("anim_motion", "power_slide", "slide_turn_value");
    return settings;
}

crouching::Settings load_crouching_settings(const StockCollections& data) {
    const auto c = [&](std::string_view name) { return data.real("anim_motion", "crouching", name); };
    const auto a = [&](std::string_view name) { return data.real("anim_motion", "auto_pump", name); };
    crouching::Settings settings;
    settings.maximum_height = negative8(data, "crouching", "crouching_max_height");
    settings.absorption_upforce = plain8(data, "crouching", "absorption_upforce");
    settings.pump_maxspeed = plain8(data, "crouching", "pump_maxspeed");
    settings.minimum_height = c("crouching_min_height");
    settings.maximum_ratio = c("crouch_max_ratio");
    settings.maximum_delta_delta = c("crouch_max_delta_delta");
    settings.maximum_delta = c("crouch_max_delta");
    settings.input_blend = c("crouch_blend_input");
    settings.pump_vertical_speed = c("pump_maxspeed_yaxis");
    settings.maximum_crouch_from_deck = c("MaxCrouchFromDeckAngle");
    settings.skateboard_damping = c("absorption_skateboard_damping");
    settings.maximum_force = c("absorption_maxforce");
    settings.maximum_ground_force = c("absorption_ground_maxforce");
    settings.absorption_factor = c("absorption_factor");
    auto& p = settings.auto_pump;
    p.maximum_crouch = negative4(data, "auto_pump", "auto_pump_max_crouch");
    p.sufficient_crouch = a("auto_pump_sufficient_crouch");
    p.standing_threshold = a("auto_pump_standing_thresh");
    p.rise_speed = a("auto_pump_rise_speed");
    p.pump_speed = a("auto_pump_pump_speed");
    p.potential_threshold = a("auto_pump_potential_thresh");
    p.potential_blend = a("auto_pump_potential_blend");
    p.intent_magnitude_start = a("auto_pump_intent_mag_start");
    p.intent_angle_region = a("auto_pump_intent_angle_region");
    p.crouch_time = a("auto_pump_crouch_time");
    p.crouch_speed = a("auto_pump_crouch_speed");
    return settings;
}

body_tilt::Settings load_body_tilt_settings(const StockCollections& data) {
    const auto words = data.words<12>("anim_motion", "body_tilt", "body_tilt_bodyspin_factor");
    const auto real = [&](std::string_view name) { return data.real("anim_motion", "body_tilt", name); };
    body_tilt::Settings settings;
    for (std::size_t i = 0; i < 4; ++i) {
        settings.body_spin_factor.x[i] = std::bit_cast<float>(words[4 + i]);
        settings.body_spin_factor.y[i] = std::bit_cast<float>(words[8 + i]);
    }
    settings.ground_velocity = real("body_tilt_ground_clamp_vel");
    settings.ground_acceleration = real("body_tilt_ground_clamp_acc");
    settings.air_velocity = real("body_tilt_air_clamp_vel");
    settings.air_acceleration = real("body_tilt_air_clamp_acc");
    return settings;
}

pumping::Settings load_pumping_settings(const StockCollections& data) {
    // Stock anim_motion/anim_pump; TU3 global 308 layout offsets 1152 / 1708..1784.
    const auto f = [&](std::string_view name) { return data.real("anim_motion", "anim_pump", name); };
    const auto w = data.words<16>("anim_motion", "anim_pump", "pump_amplify");
    pumping::Settings settings;
    for (std::size_t i = 0; i < 8; ++i) {
        settings.amplify.x[i] = std::bit_cast<float>(w[i]);
        settings.amplify.y[i] = std::bit_cast<float>(w[8 + i]);
    }
    settings.input_blend = f("pump_prop_blend");
    settings.maximum_physics_pump = f("max_phys_pump");
    settings.new_pump_threshold = f("new_pump_thresh");
    settings.blend_in = f("pump_blendin");
    settings.blend_out = f("pump_blendout");
    return settings;
}

bump::Settings load_bump_settings(const StockCollections& data) {
    const auto value = [&](std::string_view name) { return data.real("anim_motion", "bumps", name); };
    bump::Settings settings;
    settings.scale_x_acc = value("scale_x_acc");
    settings.min_bump_mag = value("min_bump_mag");
    settings.max_bump_mag = value("max_bump_mag");
    settings.min_bump_blend_value = value("min_bump_blend_value");
    return settings;
}

kickturn::Settings load_kickturn_settings(const StockCollections& data) {
    // Original 8289FB90..FBB0 binds Globals 324 to A168897919752875, the
    // independently verified stock anim_motion/kickturn collection key.
    const auto curve = [&](std::string_view name) {
        const auto words = data.words<20>("anim_motion", "kickturn", name);
        input::PointGraph<8> graph;
        for (std::size_t i = 0; i < 8; ++i) {
            graph.x[i] = std::bit_cast<float>(words[4 + i]);
            graph.y[i] = std::bit_cast<float>(words[12 + i]);
        }
        return graph;
    };
    kickturn::Settings settings;
    settings.spin = curve("kickturn_spin");      // layout 240, source X 256 / Y 288
    settings.height = curve("kickturn_balance"); // layout 320, X 336 / Y 368
    return settings;
}

manual::Settings load_manual_settings(const StockCollections& data) {
    const auto words = data.words<16>("anim_motion", "manual", "manual_balance");
    manual::Settings settings;
    for (std::size_t i = 0; i < 8; ++i) {
        settings.balance.x[i] = std::bit_cast<float>(words[i]);
        settings.balance.y[i] = std::bit_cast<float>(words[8 + i]);
    }
    settings.velocity_limit = data.real("anim_motion", "manual", "manual_clamp_vel");
    settings.acceleration_limit = data.real("anim_motion", "manual", "manual_clamp_acc");
    return settings;
}

namespace kickturn {
std::optional<Operation> parse(const graph::Attributes& a) {
    const auto name = operation_name(a);
    if (!name) return std::nullopt;
    if (*name == "ResetTimeSinceKickturn") return Operation{Operation::Kind::ResetTimer, {}};
    if (*name == "KickTurnSteering") {
        // 82BC7218: both constructor defaults are literal 8209975C = 0.5.
        return Operation{Operation::Kind::Steering,
                         {float_attribute_bits(a, "maxHeight", 0x3f000000u), float_attribute_bits(a, "spinScale", 0x3f000000u)}};
    }
    return std::nullopt;
}
void execute(State& state, const Parameters& parameters, const std::optional<Settings>& settings,
             MotionAnimation& animation, float dt, Phase phase) {
    if (phase == begin_phase) {
        state.begin(require(settings, "KickTurnSteering requires anim_motion/kickturn settings"));
        return;
    }
    // Native End 82B61BB8 is the no-op lifecycle method.
    if (phase != update_phase) return;
    const auto& curves = require(settings, "KickTurnSteering requires anim_motion/kickturn settings");
    if (state.needs_animation_length()) {
        // 82BAE51C..560: IAnimatable 84 applies pending parameters through
        // 82D18F98, then v48 supplies the tree for GetLength(v20).
        animation.apply_parameters();
        state.capture_animation_length(animation.current_length());
    }
    // Original 830BE1E0 initializer 82F84BC8 identifies KickTurn. HasIntent's
    // destination is initialized to 0; an absent/zero intent retains the sign.
    const auto output = state.update(dt, animation.motion_intent("KickTurn").value_or(0.0f), parameters, curves);
    // MG specific v16 = 8258F6E0 appends attributes, not animation parameters.
    // 82F85A08 / 82F858D0 identify the two original names and this order.
    animation.emit_packet(encode_name("Balance"), output.balance);
    animation.emit_packet(encode_name("Spin"), output.spin);
}
} // namespace kickturn

} // namespace skate3::anim::motion::riding
