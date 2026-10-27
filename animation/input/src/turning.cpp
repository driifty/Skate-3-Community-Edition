#include "skate3/anim/input/turning.hpp"

namespace skate3::anim::input {

// ---- turn_conditioner.rs ----------------------------------------------------
namespace turn_conditioner {
namespace {
float clamp(float value, float low, float high) {
    const float lowered = low - value >= 0.0f ? low : value;
    return high - lowered >= 0.0f ? lowered : high;
}

float filter(std::array<float, 9>& state, const std::array<float, 4>& coefficients, float input) {
    for (std::size_t i = 0; i < 4; ++i) state[i] = coefficients[i];
    const float difference = input - state[4];
    const float input_difference = input - state[5];
    const float complement = 1.0f - state[3];
    state[5] = input;
    state[8] = std::fma(input_difference, state[3], state[8] * complement);
    state[6] = std::fma(difference, state[3], complement * state[6]);
    float term = std::fma(state[8] - state[7], state[2], state[1] * state[6]);
    term = std::fma(difference, state[0], term);
    const float result = term + state[4];
    state[7] = result - state[4];
    state[4] = result;
    return result;
}
} // namespace

void State::reset_history() {
    history.fill(0.0f);
    for (auto& f : filters)
        for (std::size_t i = 4; i < f.size(); ++i) f[i] = 0.0f;
}

Output update(State& state, const Input& input, const Settings& settings) {
    const auto& p = settings.parameters;
    const float sign = input.animation_156 != 0 ? -1.0f : 1.0f;
    const float scaled = input.bundle_32_field_264 * sign;
    const float speed_fraction = clamp(input.body_160 / p[11], 0.0f, 1.0f);
    const float other_fraction = clamp((input.bundle_36_field_160 / p[10]) * sign, -1.0f, 1.0f);
    const float base = settings.input_curve.evaluate(speed_fraction) * scaled;
    const float attenuated = std::fma(-(1.0f - p[8]), input.body_176, 1.0f) * other_fraction;
    const float target = std::fma(attenuated, p[9], (1.0f - p[9]) * base);
    float first = filter(state.filters[0], settings.filter_coefficients[0], target);
    const float epsilon = bits(0x3c23d70a);
    first = std::fabs(first) > epsilon ? first : 0.0f;
    float second = filter(state.filters[1], settings.filter_coefficients[1], target);
    second = std::fabs(second) > epsilon ? second : 0.0f;
    const float third = filter(state.filters[2], settings.filter_coefficients[2], (target - second) / p[12]);
    float movement = input.animation_152 != 0 ? scaled : 0.0f;
    float difference = movement - state.history[0];
    state.history[0] = movement;
    state.history[2] = std::fma(std::fabs(difference), p[2], (1.0f - p[2]) * state.history[2]);
    const float ratio = state.history[2] / p[1];
    const float squared = ratio * ratio;
    const float bounded = squared - 1.0f >= 0.0f ? 1.0f : squared;
    state.history[3] = clamp(bounded, state.history[3] - p[0], state.history[3] + p[0]);
    float quick = settings.quickness_curve.evaluate(state.history[3]);
    quick = clamp(quick, 0.0f, 1.0f);
    quick = settings.speed_curve.evaluate(input.body_160) * quick;
    movement = input.animation_152 != 0 ? second : 0.0f;
    difference = movement - state.history[1];
    state.history[1] = movement;
    state.history[5] = std::fma(std::fabs(difference), p[5], (1.0f - p[5]) * state.history[5]);
    const float hold = state.history[5] < p[3] ? 1.0f : 0.0f;
    float alpha = std::fma(1.0f - hold, p[7], p[6] * hold);
    const float next = std::fma(1.0f - alpha, state.history[4], alpha * hold);
    difference = next - state.history[4];
    state.history[6] = clamp(difference, state.history[6] - p[4], state.history[6] + p[4]);
    state.history[4] = clamp(state.history[4] + state.history[6], 0.0f, 1.0f);
    alpha = settings.smoothing_curve.evaluate(input.body_176);
    state.history[7] = std::fma(1.0f - alpha, state.history[7], alpha * first);
    const float turn = clamp(state.history[7], -1.0f, 1.0f);
    return {turn, clamp(target, -1.0f, 1.0f), base, turn * sign, base * sign, quick, clamp(third, -1.0f, 1.0f),
            clamp(state.history[4], 0.0f, 1.0f)};
}
} // namespace turn_conditioner

// ---- turn_remap.rs ----------------------------------------------------------
namespace {
float remap_clamp(float value) {
    const float lower = -1.0f - value >= 0.0f ? -1.0f : value;
    return 1.0f - lower >= 0.0f ? lower : 1.0f;
}

float remap_angle(float x, float y, float length) {
    if (!(length > bits(0x37800000))) return 0.0f;
    float reciprocal = reciprocal_estimate(x);
    reciprocal = std::fma(reciprocal, std::fma(-reciprocal, x, 1.0f), reciprocal);
    const float basic = native_atan(std::fma(y, reciprocal, 0.0f));
    const std::uint32_t sign = word(y) & 0x8000'0000u;
    const float result = x < 0.0f ? bits(0x40490fdbu | sign) + basic : basic;
    return x == 0.0f ? bits(0x3fc90fdbu | sign) : result;
}
} // namespace

float turn_remap_cosine(float angle) {
    const float turns = std::nearbyint(angle * bits(0x3e22f983));
    const float x = std::fma(-bits(0x40c90fdb), turns, angle);
    const float x2 = x * x;
    const float x4 = x2 * x2;
    const float x6 = x4 * x2;
    const float x8 = x4 * x4;
    const float x10 = x6 * x4;
    const float x12 = x6 * x6;
    const float x14 = x8 * x6;
    const float x16 = x8 * x8;
    const float x18 = x10 * x8;
    const float x22 = x12 * x10;
    const float x20 = x10 * x10;
    float value = std::fma(-0.5f, x2, 1.0f);
    const std::array<std::pair<float, std::uint32_t>, 10> terms{{{x4, 0x3d2aaaab},
                                                                 {x6, 0xbab60b61},
                                                                 {x8, 0x37d00d01},
                                                                 {x10, 0xb493f27e},
                                                                 {x12, 0x310f76c8},
                                                                 {x14, 0xad49cba5},
                                                                 {x16, 0x29573f9f},
                                                                 {x18, 0xa53413c3},
                                                                 {x20, 0x20f2a15d},
                                                                 {x22, 0x9c8671cb}}};
    for (const auto& [power, coefficient] : terms) value = std::fma(bits(coefficient), power, value);
    return value;
}

std::array<float, 4> TurnRemap::apply(std::array<float, 2> input) const {
    const float pi = bits(0x40490fdb);
    // `magnitude` / `angle` name the remap graphs inside this member function.
    const float first_length = input::magnitude(input[0] * input[0] + input[1] * input[1]);
    const float first_angle = remap_angle(input[0], input[1], first_length);
    float graph_input = first_angle >= 0.0f ? first_angle : first_angle + pi;
    const float scaled = first_length * magnitude.evaluate(graph_input);
    const float x = remap_clamp(turn_remap_cosine(first_angle) * scaled);
    const float y = remap_clamp(native_sin(first_angle) * scaled);
    const float second_length = input::magnitude(x * x + y * y);
    const float second_angle = remap_angle(x, y, second_length);
    graph_input = second_angle >= 0.0f ? second_angle : second_angle + pi;
    float mapped = angle.evaluate(graph_input);
    mapped = second_angle >= 0.0f ? mapped : mapped + pi;
    const float result_angle = angle_offset + mapped;
    return {remap_clamp(turn_remap_cosine(result_angle) * second_length),
            remap_clamp(native_sin(result_angle) * second_length), 0.0f, 0.0f};
}

// ---- set_turning.rs ---------------------------------------------------------
namespace set_turning {
namespace {
std::size_t elapsed_slot(bool right) { return right ? 2 : 0; }
std::size_t flag_slot(bool right) { return right ? 3 : 1; }
} // namespace

void SlideLatch::set_candidate_enabled(bool enabled) {
    words_[4] = (words_[4] & ~0x4000'0000u) | (static_cast<std::uint32_t>(enabled) << 30);
}
float SlideLatch::elapsed(bool right) const { return bits(words_[elapsed_slot(right)]); }
bool SlideLatch::start(bool right) const { return (words_[flag_slot(right)] & 0x8000'0000u) != 0; }
bool SlideLatch::end(bool right) const { return (words_[flag_slot(right)] & 0x4000'0000u) != 0; }
void SlideLatch::set_start(bool right, bool value) {
    auto& w = words_[flag_slot(right)];
    w = (w & ~0x8000'0000u) | (static_cast<std::uint32_t>(value) << 31);
}
void SlideLatch::set_end(bool right, bool value) {
    auto& w = words_[flag_slot(right)];
    w = (w & ~0x4000'0000u) | (static_cast<std::uint32_t>(value) << 30);
}
void SlideLatch::advance_elapsed(bool right, float dt) {
    auto& w = words_[elapsed_slot(right)];
    w = word(dt + bits(w));
}
void SlideLatch::begin_slide(bool fakie) {
    words_[0] = 0;
    words_[2] = 0;
    words_[4] = (words_[4] & ~0x8000'0000u) | (static_cast<std::uint32_t>(fakie) << 31);
}
void SlideLatch::grab(bool authored_right) {
    const bool right = authored_right != captured_fakie();
    words_[flag_slot(right)] |= 0x2000'0000u;
}
bool SlideLatch::should_leave(bool authored_right) const { return end(authored_right != captured_fakie()); }
void SlideLatch::reset() {
    words_[0] = 0;
    words_[2] = 0;
    words_[1] &= 0x1fff'ffffu;
    words_[3] &= 0x1fff'ffffu;
    words_[4] &= 0x3fff'ffffu;
}

void State::enter() {
    elapsed = 0.0f;
    smoothed = 0.0f;
    mode = 2;
}

void update(State& state, SlideLatch& slide_latch, const Physical& physical, std::pair<bool, bool> stance, float dt,
            const Settings& settings, const Intents& intents, const std::function<void(Attribute, float)>& emit) {
    auto& latch = slide_latch.words();
    const auto a = settings.remaps[0].apply({physical.field_32, physical.field_56});
    (void)settings.remaps[0].apply({physical.field_36, physical.field_56});
    const auto b = settings.remaps[1].apply({physical.field_32, physical.field_56});
    (void)settings.remaps[1].apply({physical.field_36, physical.field_56});
    const float complement = 1.0f - physical.field_52;
    float target = -std::fma(a[0], physical.field_52, b[0] * complement);
    const float direction = -std::fma(a[1], physical.field_52, b[1] * complement);
    const std::uint32_t old_0 = latch[1];
    const std::uint32_t old_1 = latch[3];
    latch[1] &= ~0x2000'0000u;
    latch[3] &= ~0x2000'0000u;
    const bool prior_0 = (old_0 & 0x2000'0000u) != 0;
    const bool prior_1 = (old_1 & 0x2000'0000u) != 0;
    const bool enabled = (latch[4] & 0x4000'0000u) != 0;
    std::uint32_t mode = state.mode;
    if (mode == 2) {
        const bool first = enabled && ((latch[3] & 0x8000'0000u) != 0 || prior_1);
        const bool second = enabled && ((latch[1] & 0x8000'0000u) != 0 || prior_0);
        if (first || second) {
            if (!prior_0 && !prior_1) {
                latch[0] = 0;
                latch[2] = 0;
                latch[4] = (latch[4] & 0x7fff'ffffu) | (static_cast<std::uint32_t>(stance.first) << 31);
            }
            mode = first ? 1u : 0u;
        }
    } else if ((mode == 1 && (!enabled || (latch[3] & 0x4000'0000u) != 0)) ||
               (mode == 0 && (!enabled || (latch[1] & 0x4000'0000u) != 0))) {
        mode = 2;
    }
    if (mode <= 1) {
        target = ((mode == 1) != stance.second) ? 1.0f : -1.0f;
        if ((latch[4] & 0x8000'0000u) != 0) target = -target;
    }
    if (mode != state.mode) state.elapsed = 0.0f;
    state.mode = mode;
    const float blend = settings.blend.evaluate(state.elapsed);
    const float lower = state.smoothed - settings.maximum_delta;
    const float upper = state.smoothed + settings.maximum_delta;
    float value = std::fma(1.0f - blend, state.smoothed, blend * target);
    value = lower - value >= 0.0f ? lower : value;
    state.elapsed += dt;
    state.smoothed = upper - value >= 0.0f ? value : upper;
    const float speed = std::fabs(physical.body_168);
    const float tuck =
        speed > settings.speed_threshold ? settings.speed_tuck.evaluate(speed - settings.speed_threshold) : 0.0f;
    emit(Attribute::Angle, state.smoothed);
    emit(Attribute::Direction, direction);
    emit(Attribute::Quickness, physical.field_52);
    emit(Attribute::Speed, tuck);
    emit(Attribute::Holding, physical.field_60);
    if (mode <= 1) {
        const bool flip = (latch[4] & 0x8000'0000u) != 0;
        emit(Attribute::Turn, ((mode == 1) != flip) ? settings.override_turn : -settings.override_turn);
        float slide = (mode == 0 ? intents.mode_0_slide : intents.mode_1_slide).value_or(0.0f);
        if (flip) {
            const float negative = -slide;
            const float absolute = std::fabs(negative);
            const float v = absolute > 0.5f ? 1.0f - absolute : absolute;
            slide = negative >= 0.0f ? v : -v;
        }
        emit(Attribute::Slide, slide);
    } else if (intents.fakie_turn) {
        emit(Attribute::Turn, *intents.fakie_turn);
    }
}
} // namespace set_turning

} // namespace skate3::anim::input
