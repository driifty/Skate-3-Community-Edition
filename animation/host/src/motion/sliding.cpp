// Slide family (motion_sliding.rs, motion_sliding_execute.rs).
#include "skate3/anim/motion/sliding.hpp"
#include "skate3/anim/input/native_math.hpp"
#include "skate3/anim/motion_host.hpp"
#include "skate3/anim/stock_collections.hpp"
#include <bit>
#include <cmath>

namespace skate3::anim::motion::sliding {

std::optional<Operation> parse(const graph::Attributes& a) {
    const auto name = operation_name(a);
    if (!name) return std::nullopt;
    using Kind = Operation::Kind;
    if (*name == "PowerSliding") return Operation{Kind::Update, false};
    // Factory 82BC9100 explicitly defaults authored right to true.
    if (*name == "CreateSlide") return Operation{Kind::Create, a.boolean_byte("right", 1) != 0};
    if (*name == "PowerSlideManualAtt") return Operation{Kind::ManualAttribute, false};
    if (*name == "PowerSlideDecel") return Operation{Kind::Deceleration, false};
    if (*name == "PowerSlideSpin") return Operation{Kind::Spin, false};
    if (*name == "InCandidateSlidingState") return Operation{Kind::Candidate, false};
    if (*name == "IsPowerSliding") return Operation{Kind::IsPowerSliding, false};
    return std::nullopt;
}

namespace {
// skate-core point_graph.rs evaluate (TU3 0x82481E10), through the input
// module's existing port of the same evaluator.
template <std::size_t N>
float evaluate(const PointGraph<N>& graph, float input) {
    return input::PointGraph<N>{graph.x, graph.y}.evaluate(input);
}
// skate-core riding/ground_correction_math.rs dot_product ->
// physics/native_arithmetic.rs dot3 (separate multiplies and adds, no fma).
float dot_product(const std::array<float, 4>& left, const std::array<float, 4>& right) {
    return left[0] * right[0] + left[1] * right[1] + left[2] * right[2];
}
void set(MotionAnimation& animation, std::string_view name, float value) {
    animation.set_attribute(SettableAttribute{encode_name(name), value, false, -1});
}
const Settings& require_settings(const MotionHost& host) {
    return require(host.settings.sliding, "Slide graph requires anim_motion power_slide settings");
}
// MotionHost::slide_direction (motion_sliding_execute.rs).
float slide_direction(const MotionHost& host) {
    const auto& velocity = require(host.fakie_physical, "Slide direction requires actual Motion80 velocity").deck_velocity;
    if (!host.physical || !host.physical->foot_frame)
        throw std::runtime_error("Slide direction requires actual Motion273 orientation flag");
    const bool flipped = host.physical->foot_frame->skateboard_flipped;
    const auto& z = require(host.native_physical, "Slide direction requires actual Reckoning Ground Z").board_reckoning_z;
    return direction(velocity, z, flipped);
}
} // namespace

Settings load_sliding_settings(const StockCollections& data) {
    const auto real = [&](std::string_view name) { return data.real("anim_motion", "power_slide", name); };
    const auto curve = [&](std::string_view name) {
        const auto w = data.words<12>("anim_motion", "power_slide", name);
        PointGraph<4> graph;
        for (std::size_t i = 0; i < 4; ++i) {
            graph.x[i] = std::bit_cast<float>(w[4 + i]);
            graph.y[i] = std::bit_cast<float>(w[8 + i]);
        }
        return graph;
    };
    const auto curve8 = [&](std::string_view name) {
        const auto w = data.words<20>("anim_motion", "power_slide", name);
        PointGraph<8> graph;
        for (std::size_t i = 0; i < 8; ++i) {
            graph.x[i] = std::bit_cast<float>(w[4 + i]);
            graph.y[i] = std::bit_cast<float>(w[12 + i]);
        }
        return graph;
    };
    Settings settings;
    settings.speed_threshold = real("slide_speed_threshold");
    settings.well_into_slide = real("well_into_slide_time");
    settings.speed_factor = curve("slide_speed_factor");
    settings.time_threshold = curve("not_sliding_time_thresh");
    settings.threshold = curve("not_sliding_threshold");
    // Native layout 0, 80, 1688, 1692, 1680 respectively.
    settings.speed_to_lean = curve8("slide_speed_to_lean");
    settings.phys_to_anim_spin = curve8("slide_phys_to_anim_spin");
    settings.smooth = real("slide_smooth");
    settings.minimum_entry = real("slide_min_entry");
    settings.turn = real("slide_turn_value");
    return settings;
}

void State::update(const MotionAnimation& animation, std::uint32_t category, float speed, float direction_value, float dt,
                   const Settings& settings, riding::turning::SlideLatch& output) {
    const auto right = animation.motion_intent("RightSlide");
    const auto left = animation.motion_intent("LeftSlide");
    const float right_value = right.value_or(0.0f);
    const float left_value = left.value_or(0.0f);
    const bool ground = category == 1;
    if (ground && !was_ground) {
        not_sliding_time = 0.0f;
        previous_right = right_value;
        previous_left = left_value;
        was_right_start = false;
        was_left_start = false;
    }
    was_ground = ground;
    if (!ground) return;
    const bool fast = speed > settings.speed_threshold;
    const bool right_start = animation.motion_intent("RightSlideStart").has_value();
    output.set_start(true, fast && right_start && !was_right_start && previous_right < right_value);
    previous_right = right_value;
    was_right_start = right_start;
    const bool left_start = animation.motion_intent("LeftSlideStart").has_value();
    output.set_start(false, fast && left_start && !was_left_start && previous_left > left_value);
    previous_left = left_value;
    was_left_start = left_start;
    const float limit = evaluate(settings.time_threshold, direction_value);
    const float sliding = evaluate(settings.speed_factor, speed) * (1.0f - std::fabs(direction_value));
    not_sliding_time = sliding >= evaluate(settings.threshold, direction_value) ? 0.0f : not_sliding_time + dt;
    const bool stop = not_sliding_time > limit;
    output.advance_elapsed(true, dt);
    output.advance_elapsed(false, dt);
    output.set_end(true, output.elapsed(true) > settings.well_into_slide && (!right || !fast || stop));
    output.set_end(false, output.elapsed(false) > settings.well_into_slide && (!left || !fast || stop));
}

float direction(const std::array<float, 4>& velocity, std::array<float, 4> z, bool flipped) {
    const float squared = dot_product(velocity, velocity);
    // 825959D4 ble also takes the unordered branch after fcmpu.
    if (!(squared > std::bit_cast<float>(0x3a83126fu))) return 1.0f;
    if (flipped)
        for (auto& v : z) v = -v;
    float root = 1.0f / std::sqrt(squared);
    for (int i = 0; i < 2; ++i) {
        const float error = std::fma(-squared, root * root, 1.0f);
        root = std::fma(root * 0.5f, error, root);
    }
    const float length = squared * root;
    float inverse = 1.0f / length;
    for (int i = 0; i < 2; ++i) inverse = std::fma(inverse, std::fma(-inverse, length, 1.0f), inverse);
    std::array<float, 4> unit{};
    for (std::size_t i = 0; i < 4; ++i) unit[i] = velocity[i] * inverse;
    return dot_product(unit, z);
}

std::array<float, 2> create(const riding::turning::SlideLatch& latch, bool authored_right, std::optional<float> right_intent,
                            std::optional<float> left_intent, const Settings& settings) {
    const bool right = authored_right != latch.captured_fakie();
    float slide = (right ? right_intent : left_intent).value_or(0.0f);
    if (!(latch.elapsed(right) > settings.well_into_slide)) {
        if (right) {
            slide = settings.minimum_entry - slide >= 0.0f ? settings.minimum_entry : slide;
        } else {
            const float minimum = -settings.minimum_entry;
            slide = minimum - slide >= 0.0f ? slide : minimum;
        }
    }
    float turn = right ? settings.turn : -settings.turn;
    if (latch.captured_fakie()) {
        turn = -turn;
        const float negative = -slide;
        const float absolute = std::fabs(negative);
        const float wrapped = absolute > 0.5f ? 1.0f - absolute : absolute;
        slide = negative >= 0.0f ? wrapped : -wrapped;
    }
    return {slide, turn};
}

float deceleration(float& previous, const std::array<float, 4>& velocity, const std::array<std::array<float, 4>, 4>& ground,
                   const Settings& settings) {
    std::array<float, 4> local{};
    for (std::size_t lane = 0; lane < 4; ++lane) {
        const float x = ground[lane][0] * velocity[0];
        const float y = std::fma(ground[lane][1], velocity[1], x);
        local[lane] = std::fma(ground[lane][2], velocity[2], y);
    }
    local[1] = 0.0f;
    const float squared = dot_product(local, local);
    float length = 0.0f;
    if (squared != 0.0f) {
        float inverse = 1.0f / std::sqrt(squared);
        for (int i = 0; i < 2; ++i) {
            const float error = std::fma(-squared, inverse * inverse, 1.0f);
            inverse = std::fma(inverse * 0.5f, error, inverse);
        }
        length = squared * inverse;
    }
    const float target = evaluate(settings.speed_to_lean, length);
    const float retained = (1.0f - settings.smooth) * previous;
    previous = std::fma(target, settings.smooth, retained);
    return previous;
}

float spin(float direction_value, const Settings& settings) { return -evaluate(settings.phys_to_anim_spin, direction_value); }

void execute(MotionHost& host, BehaviorId behavior, const Operation& operation, const Frame& frame, Phase phase) {
    using Kind = Operation::Kind;
    switch (operation.kind) {
    case Kind::Update: {
        if (phase != update_phase) return;
        const std::uint32_t category =
            require(host.condition_inputs.physical_state, "PowerSliding requires actual filtered physical category").category;
        // Native returns before speed/direction reads outside category 1.
        float speed = 0.0f;
        float direction_value = 0.0f;
        if (category == 1) {
            speed = require(host.fakie_physical, "PowerSliding requires actual Motion164 speed").ground_projected_speed;
            direction_value = slide_direction(host);
        }
        auto* state = std::get_if<State>(&host.instance(behavior));
        if (!state) throw std::runtime_error("PowerSliding has an invalid instance");
        state->update(host.animation, category, speed, direction_value, frame.dt, require_settings(host), host.slide_latch);
        return;
    }
    case Kind::Create:
        if (phase == begin_phase) {
            // ISkaterAnim virtual12 = 82B970D8 reads the live bit29.
            const bool fakie =
                (require(host.animation.skater_animation_flags, "CreateSlide requires actual animation stance flags") & 0x20000000u) != 0;
            host.slide_latch.begin_slide(fakie);
        } else if (phase == update_phase) {
            const auto values = create(host.slide_latch, operation.right, host.animation.motion_intent("RightSlide"),
                                       host.animation.motion_intent("LeftSlide"), require_settings(host));
            host.animation.emit_packet(encode_name("slide"), values[0]);
            host.animation.emit_packet(encode_name("turn"), values[1]);
        }
        return;
    case Kind::ManualAttribute:
        if (phase == update_phase) {
            // 82BB34D8 uses Manual 830BE900; only a negative present value emits.
            if (const auto value = host.animation.motion_intent("Manual"); value && *value < 0.0f)
                host.animation.emit_packet(encode_name("balance"), *value);
        }
        return;
    case Kind::Deceleration: {
        auto* previous = std::get_if<instance::SlideDeceleration>(&host.instance(behavior));
        if (!previous) throw std::runtime_error("PowerSlideDecel has an invalid instance");
        if (phase == begin_phase) {
            // Begin 82BB3198; same zero in the native instance constructor.
            previous->value = 0.0f;
        } else if (phase == update_phase) {
            const auto& velocity = require(host.fakie_physical, "PowerSlideDecel requires actual Motion80 velocity").deck_velocity;
            const auto& ground =
                require(host.native_physical, "PowerSlideDecel requires actual Reckoning Ground frame").board_reckoning;
            const float value = deceleration(previous->value, velocity, ground, require_settings(host));
            set(host.animation, "decel", value);
        }
        return;
    }
    case Kind::Spin:
        if (phase == begin_phase) {
            const float direction_value = slide_direction(host);
            const float value = spin(direction_value, require_settings(host));
            set(host.animation, "slidespin", value);
        }
        return;
    case Kind::Candidate:
        if (phase != update_phase) host.slide_latch.set_candidate_enabled(phase == begin_phase);
        return;
    case Kind::IsPowerSliding:
        // Begin 82BACD20 / End 82BACD70 -> specific setter 8258F910.
        if (phase != update_phase) host.is_power_sliding = phase == begin_phase;
        return;
    }
}

} // namespace skate3::anim::motion::sliding
