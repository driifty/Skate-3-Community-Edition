// Push family (pushing.rs, pushing_settings.rs) and the skate-core riding push
// records it drives (riding/push_behaviors.rs, riding/push_animation.rs).
#include "skate3/anim/motion/push.hpp"
#include "skate3/anim/animation_banks.hpp"
#include "skate3/anim/input/native_math.hpp"
#include "skate3/anim/motion_host.hpp"
#include "skate3/anim/stock_collections.hpp"
#include <cmath>

namespace skate3::anim::motion::push {

std::optional<PushOperation> parse(const graph::Attributes& a) {
    const auto name = operation_name(a);
    if (!name) return std::nullopt;
    using Kind = PushOperation::Kind;
    PushOperation op;
    if (*name == "InitPush") op.kind = Kind::InitPush;
    else if (*name == "ComputeFirstPushStrength") op.kind = Kind::ComputeFirstPushStrength;
    else if (*name == "ComputeTargetCoefsFromSpeedAndStrength") {
        op.kind = Kind::ComputeTargetCoefsFromSpeedAndStrength;
        op.regular_attributes = a.boolean_byte("regularAttributes", 1) != 0;
    } else if (*name == "ComputeRepushDeadline") {
        op.kind = Kind::ComputeRepushDeadline;
        op.regular_attributes = a.boolean_byte("regularAttributes", 1) != 0;
    } else if (*name == "SetPushCoefs") {
        op.kind = Kind::SetPushCoefs;
        op.on_first_update_only = a.boolean_byte("onFirstUpdateOnly", 0) != 0;
    } else if (*name == "PushCycle") {
        op.kind = Kind::PushCycle;
        op.new_push_name = text_attribute(a, "newPushName", "LeftPush");
    } else if (*name == "PushOut") {
        op.kind = Kind::PushOut;
        op.is_right_foot = a.boolean_byte("isRightFoot", 1) != 0;
    } else {
        return std::nullopt;
    }
    return op;
}

namespace {
constexpr float bits(std::uint32_t word) { return std::bit_cast<float>(word); }

// point_graph.rs PointGraph::evaluate (TU3 0x82481E10), through the existing
// input::PointGraph port of the same evaluator.
float evaluate(const PointGraph<8>& graph, float value) { return input::PointGraph<8>{graph.x, graph.y}.evaluate(value); }

// push_animation.rs unit_interval: the native fsel sequence also
// canonicalizes negative zero to positive zero. push_behaviors.rs `unit` is
// the same sequence.
float unit_interval(float value) {
    const float lower = -value >= 0.0f ? 0.0f : value;
    return 1.0f - lower >= 0.0f ? lower : 1.0f;
}
float unit(float value) { return unit_interval(value); }

float approach(float current, float target, float rate, float dt) {
    const float difference = target - current;
    float result;
    if (std::fabs(difference) > 0.001f) {
        if (difference > 0.0f) {
            const float candidate = std::fma(dt, rate, current);
            result = candidate - target >= 0.0f ? target : candidate;
        } else {
            // Native fnmsubs, followed by fsel; preserve the fused operation.
            const float candidate = -std::fma(dt, rate, -current);
            result = candidate - target >= 0.0f ? candidate : target;
        }
    } else {
        result = target;
    }
    return unit_interval(result);
}

float native_min(float a, float b) { return a - b >= 0.0f ? b : a; }
float native_max(float a, float b) { return a - b >= 0.0f ? a : b; }
float bounded(float value, float minimum, float maximum) { return native_min(maximum, native_max(minimum, value)); }
float nonnegative(float value) { return value >= 0.0f ? value : 0.0f; }

float velocity_blend(float speed, float low_length, float low_velocity, float high_length, float high_velocity) {
    const float low_distance = low_length * low_velocity;
    const float speed_distance = speed * low_length;
    const float sum = std::fma(high_length, high_velocity, speed_distance);
    const float numerator = speed_distance - low_distance;
    const float denominator = -std::fma(speed, high_length, -(sum - low_distance));
    return unit(numerator / denominator);
}

float blended_end(float coefficient, const PushClipMetrics& low, const PushClipMetrics& high) {
    coefficient = unit(coefficient);
    const float high_weight = coefficient * high.length;
    const float low_weight = (1.0f - coefficient) * low.length;
    return std::fma(high.end_velocity, high_weight, low.end_velocity * low_weight) / (high_weight + low_weight);
}

// native_arithmetic.rs dot3 (reference HOST policy: unfused, left to right).
float dot3(const std::array<float, 4>& left, const std::array<float, 4>& right) {
    return left[0] * right[0] + left[1] * right[1] + left[2] * right[2];
}

void publish(PushAnimationSink& sink, std::string_view name, float value, bool normalized) {
    sink.set_attribute(PushSettableAttribute{name, value, normalized, -1});
}
} // namespace

// ---------------------------------------------------------------- push_animation.rs
float PushAnimationCurves::strength(float held_seconds, float speed) const {
    const float duration = evaluate(button_time_max, speed);
    return evaluate(button_time_to_dv, unit_interval(held_seconds / duration));
}

PushBlendParameters PushAnimationCurves::update_blend(PushBlendParameters current, PushBlendParameters target,
                                                      float forward_speed, float delta_seconds) const {
    if (current.vel_e < 0.0f) current = target;
    // This factor is a native constant at 0x820849C8, not the graph dt.
    const float frame_seconds = bits(0x3C888889u);
    const float velocity_rate = 1.0f / (evaluate(blend_speed_over_frames, current.vel_e) * frame_seconds);
    const float speed = forward_speed >= 0.0f ? forward_speed : 0.0f;
    const float strength_rate = 1.0f / (evaluate(blend_acc_over_frames, speed) * frame_seconds);
    return {approach(current.hstr_vel_b, target.hstr_vel_b, velocity_rate, delta_seconds),
            approach(current.lstr_vel_b, target.lstr_vel_b, velocity_rate, delta_seconds),
            approach(current.vel_e, target.vel_e, strength_rate, delta_seconds)};
}

// ---------------------------------------------------------------- push_behaviors.rs
PushAttributes PushAttributes::from_clips(const std::array<PushClipMetrics, 4>& clips) {
    std::array<float, 4> begin{}, delta{};
    for (std::size_t i = 0; i < 4; ++i) {
        begin[i] = clips[i].begin_velocity;
        delta[i] = clips[i].end_velocity - clips[i].begin_velocity;
    }
    PushAttributes attributes;
    attributes.clips = clips;
    attributes.minimum_begin_velocity = native_min(native_min(begin[0], begin[1]), native_min(begin[2], begin[3]));
    attributes.maximum_begin_velocity = native_max(native_max(begin[0], begin[1]), native_max(begin[2], begin[3]));
    attributes.minimum_delta_velocity = native_min(native_min(delta[0], delta[1]), native_min(delta[2], delta[3]));
    attributes.maximum_delta_velocity = native_max(native_max(delta[0], delta[1]), native_max(delta[2], delta[3]));
    return attributes;
}

PushBlendParameters PushAttributes::target(float forward_speed, float strength_in) const {
    const float speed = bounded(nonnegative(forward_speed), minimum_begin_velocity, maximum_begin_velocity);
    const float strength = bounded(strength_in, minimum_delta_velocity, maximum_delta_velocity);
    const auto& [slow_strong, fast_strong, slow_gentle, fast_gentle] = clips;
    const float strong_speed = bounded(speed, slow_strong.begin_velocity, fast_strong.begin_velocity);
    const float gentle_speed = bounded(speed, slow_gentle.begin_velocity, fast_gentle.begin_velocity);
    const float strong = velocity_blend(strong_speed, slow_strong.length, slow_strong.begin_velocity, fast_strong.length,
                                        fast_strong.begin_velocity);
    const float gentle = velocity_blend(gentle_speed, slow_gentle.length, slow_gentle.begin_velocity, fast_gentle.length,
                                        fast_gentle.begin_velocity);
    const float strong_length = std::fma(1.0f - strong, slow_strong.length, fast_strong.length * strong);
    const float gentle_length = std::fma(1.0f - gentle, slow_gentle.length, fast_gentle.length * gentle);
    const float strong_end = blended_end(strong, slow_strong, fast_strong);
    const float gentle_end = blended_end(gentle, slow_gentle, fast_gentle);
    const float target_end = bounded(strength + speed, gentle_end, strong_end);
    const float strength_blend = velocity_blend(target_end, gentle_length, gentle_end, strong_length, strong_end);
    return {unit(strong), unit(gentle), unit(strength_blend)};
}

float PushAttributes::out_factor(float forward_speed, float strength_in, float speed_weight, float maximum_out) const {
    const float first_speed = minimum_begin_velocity + minimum_delta_velocity;
    const float speed = bounded(nonnegative(forward_speed), first_speed, maximum_begin_velocity);
    const float strength = bounded(strength_in, minimum_delta_velocity, maximum_delta_velocity);
    const float strength_factor =
        unit((strength - minimum_delta_velocity) / (maximum_delta_velocity - minimum_delta_velocity));
    const float speed_factor = unit((speed - first_speed) / (maximum_begin_velocity - first_speed));
    const float combined = std::fma(strength_factor, 1.0f - speed_weight, speed_factor * speed_weight);
    const float lower = -combined >= 0.0f ? 0.0f : combined;
    return native_min(maximum_out, lower);
}

void PushState::initialize_push() {
    continue_push = false;
    current_push_dv = 0.0f;
    current = PushBlendParameters{-1.0f, -1.0f, -1.0f};
    target = current;
}

FirstPushStrength FirstPushStrength::begin(float time_since_teleport, float teleport_window) {
    return FirstPushStrength{0.0f, time_since_teleport < teleport_window, true, true};
}

void FirstPushStrength::update(PushState& state, const PushAnimationCurves& curves, std::optional<float> pushing,
                               float forward_speed, float dt) {
    if (!pushing) first_push = false;
    if (first_push || push_from_teleport) {
        float held;
        if (push_from_teleport) {
            held = simulated_held_seconds;
            simulated_held_seconds = dt + simulated_held_seconds;
        } else {
            held = pushing.value_or(0.0f);
        }
        const float strength = curves.strength(held, nonnegative(forward_speed));
        if (strength > state.current_push_dv) state.current_push_dv = strength;
    }
    first_update = false;
}

PushCycle PushCycle::begin(PushState& state, const PushAnimationCurves& curves, const PushIntents& intents) {
    const bool holding = intents.pushing.has_value() && intents.configured_foot;
    state.continue_push = holding;
    return PushCycle{holding ? PushCyclePhase::HoldingFirst : PushCyclePhase::WaitingNext,
                     evaluate(curves.button_time_to_dv, 0.0f)};
}

void PushCycle::update(PushState& state, const PushAnimationCurves& curves, const PushIntents& intents,
                       float forward_speed, float maximum_holding_acceleration) {
    const float speed = nonnegative(forward_speed);
    if (phase == PushCyclePhase::HoldingFirst) {
        if (intents.pushing) {
            next_push_dv = curves.strength(*intents.pushing, speed);
            if (next_push_dv > maximum_holding_acceleration) {
                next_push_dv = maximum_holding_acceleration;
                state.current_push_dv = maximum_holding_acceleration;
            }
            if (state.current_push_dv < next_push_dv) state.current_push_dv = next_push_dv;
        } else {
            phase = PushCyclePhase::WaitingNext;
            next_push_dv = evaluate(curves.button_time_to_dv, 0.0f);
            state.continue_push = false;
        }
    }
    if (phase == PushCyclePhase::WaitingNext && intents.new_push && intents.configured_foot)
        phase = PushCyclePhase::HoldingNext;
    if (phase == PushCyclePhase::HoldingNext && !intents.configured_foot) {
        phase = PushCyclePhase::NextReleased;
        state.current_push_dv = next_push_dv;
    }
    if (phase == PushCyclePhase::HoldingNext) {
        next_push_dv = curves.strength(intents.pushing.value_or(0.0f), speed);
        if (state.current_push_dv < next_push_dv) state.current_push_dv = next_push_dv;
        state.continue_push = true;
    }
}

std::array<float, 2> PushFootFrame::out_distance(bool right) const {
    // TU3 82595B28. Reuses the isolated, approximation-derived Xenon dot
    // lowering; independent hardware arithmetic validation remains pending.
    const auto& foot = right ? right_foot : left_foot;
    std::array<float, 4> relative{};
    for (std::size_t i = 0; i < 4; ++i) relative[i] = foot[i] - deck_position[i];
    std::array<float, 4> z = deck_z;
    if (skateboard_flipped)
        for (auto& v : z) v = -v;
    return {dot3(relative, z), dot3(relative, deck_y)};
}

// ---------------------------------------------------------------- pushing_settings.rs
const PushAttributes& PushingSettings::attributes(bool regular_attributes, bool is_switch) const {
    return regular_attributes != is_switch ? regular : mongo;
}

PushTreeMetadata push_tree_metadata(const AnimationMetadata& metadata, std::string_view tree_name,
                                    std::uint32_t attribute_mask) {
    const ClipMetadata& clip = metadata.clip(tree_name);
    const float frames = std::bit_cast<float>(clip.frames_bits);
    const float fps = std::bit_cast<float>(clip.fps_bits);
    const float base_speed = std::bit_cast<float>(clip.base_speed_bits);
    // Init 827B8AB0 sets speed 1/time 0, then recomputes length with this
    // specific multiply order (different from later SetSpeed).
    const float length = (frames - 1.0f) / ((1.0f * base_speed) * fps);
    ClipClock clock;
    clock.frames = frames;
    clock.fps = fps;
    clock.base_speed = base_speed;
    clock.speed = 1.0f;
    clock.length = length;
    clock.time = 0.0f;
    clock.previous_time = 0.0f;
    clock.loops_since_evaluation = 0;
    clock.looping = (clip.flags_word & 0x10000000u) != 0;
    clock.phase_controlled = (clip.flags_word & 0x40000000u) != 0;
    PushTreeMetadata out;
    out.length = length;
    // GetAttributes 82D25E30 appends in stored order. Untimed records bypass
    // both mask tests; timed records use GetAttributeStatus.
    for (const auto& attribute : clip.attributes) {
        const float begin = std::bit_cast<float>(attribute.begin_bits);
        if (begin != -1.0f) {
            const std::uint32_t status = clock.attribute_status(begin, std::bit_cast<float>(attribute.end_bits));
            if ((attribute_mask & 0x1cu & status) == 0 || (attribute_mask & 3u & status) == 0) continue;
        }
        // Attribute::Init 82D164F8 copies lane 0 for types 0/1/3. Type 2
        // samples a curve; unknown types leave lane 0 untouched. Neither can
        // be replaced by the first serialized word as a fallback.
        if (attribute.type_id != 0 && attribute.type_id != 1 && attribute.type_id != 3)
            throw std::runtime_error(std::string(tree_name) + ": attribute " + attribute.name + " needs type" +
                                     std::to_string(attribute.type_id) + " evaluation");
        if (attribute.payload_words.empty())
            // Rust indexes payload_words[0] (a panic on an empty payload).
            throw std::runtime_error(std::string(tree_name) + ": attribute " + attribute.name + " has no payload lane");
        out.attributes.push_back({attribute.name, std::bit_cast<float>(attribute.payload_words[0])});
    }
    return out;
}

PushAttributes push_attributes(PushTreeSource& trees, const std::array<std::string_view, 4>& names) {
    const auto begin_high = encode_name("HStr_Vel_B");
    const auto begin_low = encode_name("LStr_Vel_B");
    const auto end_key = encode_name("Vel_E");
    std::array<PushClipMetrics, 4> metrics{};
    for (std::size_t i = 0; i < 4; ++i) {
        const auto name = names[i];
        const PushTreeMetadata tree = trees.metadata(name, 15);
        std::optional<float> begin, end;
        for (const auto& attribute : tree.attributes) {
            // Native compares five-word FastStrings, whose encoding folds
            // ASCII case. Decoded bank names are uppercase; XML need not be.
            const auto key = encode_name(attribute.name);
            if (key == begin_high || key == begin_low) begin = attribute.first_payload;
            else if (key == end_key) end = attribute.first_payload;
        }
        // Native leaves missing outputs untouched. The host loader rejects
        // incomplete metadata rather than supplying arbitrary initial values.
        if (!begin) throw std::runtime_error(std::string(name) + ": missing begin-velocity attribute");
        if (!end) throw std::runtime_error(std::string(name) + ": missing Vel_E attribute");
        metrics[i] = PushClipMetrics{tree.length, *begin, *end};
    }
    return PushAttributes::from_clips(metrics);
}

PushingSettings load_pushing_settings(const StockCollections& data, PushTreeSource& trees) {
    return detail::load_pushing_settings(data, trees);
}

PushingSettings load_pushing_settings(const StockCollections& data, const AnimationMetadata& metadata) {
    MetadataPushTrees trees(metadata);
    return detail::load_pushing_settings(data, trees);
}

PushingSettings load_stock_pushing_settings(const StockCollections& data, const std::filesystem::path& asset_root) {
    const AnimationMetadata metadata = AnimationBanks::load(asset_root).metadata();
    return load_pushing_settings(data, metadata);
}

// ---------------------------------------------------------------- pushing.rs
void PushAttributeList::set_attribute(const PushSettableAttribute& attribute) {
    for (auto& existing : entries) {
        if (existing.name == attribute.name && existing.sequence_id == attribute.sequence_id) {
            existing = attribute;
            return;
        }
    }
    entries.push_back(attribute);
}

void MotionAnimationPushSink::set_attribute(const PushSettableAttribute& attribute) {
    animation_.set_attribute({encode_name(attribute.name), attribute.value, attribute.normalized, attribute.sequence_id});
}

PushIntents PushContext::intents(std::string_view configured_name) const {
    return PushIntents{motion_intents.get("Pushing"), motion_intents.contains("NewPush"),
                       motion_intents.contains(configured_name)};
}

void PushInstance::begin(PushContext& context, PushAnimationSink& sink) {
    using Kind = PushOperation::Kind;
    switch (operation.kind) {
    case Kind::InitPush:
        context.shared.initialize_push(); // 82BAD5B8
        break;
    case Kind::ComputeFirstPushStrength:
        first_strength = FirstPushStrength::begin(context.time_since_teleport, context.settings.teleport_window); // 82BAD6E8
        break;
    case Kind::SetPushCoefs:
        first_update = true; // 82BACEF0
        break;
    case Kind::PushCycle:
        cycle = PushCycle::begin(context.shared, context.settings.curves, context.intents(operation.new_push_name));
        break;
    case Kind::PushOut: {
        // 82BAE210 -> 82595B28; output writes are begin-only and ordered X, Y.
        // An absent foot frame (actor without a physical interface) gives 0, 0.
        std::array<float, 2> distance{0.0f, 0.0f};
        if (context.foot_frame) distance = context.foot_frame->out_distance(operation.is_right_foot);
        publish(sink, "OutDistanceX", distance[0], false);
        publish(sink, "OutDistanceY", distance[1], false);
        break;
    }
    default:
        break;
    }
}

void PushInstance::update(PushContext& context, PushAnimationSink& sink) {
    using Kind = PushOperation::Kind;
    switch (operation.kind) {
    case Kind::ComputeFirstPushStrength:
        require(first_strength, "ComputeFirstPushStrength updated before Begin")
            .update(context.shared, context.settings.curves, context.motion_intents.get("Pushing"), context.forward_speed,
                    context.delta_seconds);
        break;
    case Kind::ComputeTargetCoefsFromSpeedAndStrength:
        context.shared.target = context.settings.attributes(operation.regular_attributes, context.is_switch)
                                    .target(context.forward_speed, context.shared.current_push_dv); // 82BAD258/82BAD260
        break;
    case Kind::SetPushCoefs:
        if (!operation.on_first_update_only || first_update) {
            context.shared.current = context.settings.curves.update_blend(context.shared.current, context.shared.target,
                                                                          context.forward_speed,
                                                                          context.delta_seconds); // 82BACF50
            const PushBlendParameters values = context.shared.current;
            publish(sink, "HStr_Vel_B", values.hstr_vel_b, true);
            publish(sink, "LStr_Vel_B", values.lstr_vel_b, true);
            publish(sink, "Vel_E", values.vel_e, true);
        }
        first_update = false; // 82BACF00
        break;
    case Kind::PushCycle: {
        const PushIntents intents = context.intents(operation.new_push_name);
        require(cycle, "PushCycle updated before Begin")
            .update(context.shared, context.settings.curves, intents, context.forward_speed,
                    context.settings.maximum_holding_acceleration);
        break;
    }
    default:
        break;
    }
}

void PushInstance::end(PushContext& context) {
    if (operation.kind == PushOperation::Kind::ComputeRepushDeadline)
        context.shared.out_factor = context.settings.attributes(operation.regular_attributes, context.is_switch)
                                        .out_factor(context.forward_speed, context.shared.current_push_dv,
                                                    context.settings.out_speed_weight,
                                                    context.settings.maximum_out_factor); // 82BADA90
}

void execute(MotionHost& host, PushInstance& instance, const Frame& frame, Phase phase) {
    // motion_execute_leaf.rs Push arm.
    const MotionPhysical& physical = require(host.physical, "Push behavior requires actual skater physical outputs");
    // The reference MotionHost always owns its loaded PushingSettings; here an
    // unwired settings producer is the same absent-producer error class.
    const PushingSettings& settings = require(
        host.settings.pushing, "Push behavior requires the stock pushing settings (anim_motion/pushing and R_PUSH* metadata)");
    PushState& shared = require(host.push_state, "Native push state initialization has not been published");
    // The reference snapshots the canonical MG intent map because its sink
    // borrows the animation mutably; the sink here never touches the map.
    PushContext context{settings,          shared,          host.animation.motion_intents, physical.forward_speed,
                        frame.dt,          host.riding.time_since_teleport, physical.is_switch, physical.foot_frame};
    MotionAnimationPushSink sink(host.animation);
    if (phase == begin_phase) instance.begin(context, sink);
    else if (phase == update_phase) instance.update(context, sink);
    else instance.end(context);
}

} // namespace skate3::anim::motion::push
