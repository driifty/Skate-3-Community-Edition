// FilterMotionGraphIntent (motion_intent_filter.rs, motion_filter_execute.rs).
#include "skate3/anim/motion/filter.hpp"
#include "skate3/anim/motion_host.hpp"

namespace skate3::anim::motion::filter {

std::uint32_t filter_kind(std::optional<std::string_view> value) {
    // 82BA0A48 and original initializers 82F847C0..4850 (FastString keys).
    static constexpr std::array<std::string_view, 7> names{"negate", "abs", "oneMinus", "clamp", "angleFlip",
                                                           "angleRot90", "angleRotN90"};
    const auto key = intent_key(value.value_or("none"));
    for (std::size_t i = 0; i < names.size(); ++i)
        if (intent_key(names[i]) == key) return static_cast<std::uint32_t>(i + 1);
    return 0;
}

Operation parse(const graph::Attributes& a) {
    // TU3 82BB12C8. Presence flags remain distinct from numeric defaults.
    Operation op;
    op.intent = text_attribute(a, "intent", "");
    op.filtered_intent = text_attribute(a, "filteredIntent", "");
    const float blend = float_attribute(a, "blend", 1.f);
    auto& s = op.settings;
    s.starting_value = float_attribute(a, "startingValue", 0.f);
    s.default_value = float_attribute(a, "defaultValue", 0.f);
    s.scale = float_attribute(a, "scale", 1.f);
    const auto filter1 = a.text("filter1");
    s.filters = {filter_kind(filter1 ? filter1 : a.text("filter")), filter_kind(a.text("filter2")),
                 filter_kind(a.text("fakieFilter")), filter_kind(a.text("mirrorFilter"))};
    s.ramp_time = optional_float(a, "rampTime");
    s.blend_rising = float_attribute(a, "blendRising", blend);
    s.blend_falling = float_attribute(a, "blendFalling", blend);
    s.blend_out = optional_float(a, "blendOut");
    s.clamp_velocity = optional_float(a, "clampVel");
    s.clamp_acceleration = optional_float(a, "clampAcc");
    return op;
}

void execute(MotionHost& host, BehaviorId behavior, const Operation& operation, const Frame& frame, Phase phase) {
    // motion_filter_execute.rs: live stock intent filtering shares the
    // existing MotionAnimation maps.
    if (behavior >= host.instances.size()) throw std::runtime_error("Unallocated intent-filter behavior");
    auto* state = std::get_if<State>(&host.instances[behavior]);
    if (!state) throw std::runtime_error("Intent-filter operation/instance mismatch");
    auto& output = host.animation.filtered_intents;
    if (phase == begin_phase) {
        output.insert(operation.filtered_intent, core::intent_filter::begin(*state, operation.settings));
    } else if (phase == update_phase) {
        // 82BB17D0 reads live ISkaterAnim v12/v28; earlier graph operations
        // can change these flags during the same traversal.
        const std::uint32_t flags =
            require(host.animation.skater_animation_flags, "FilterMotionGraphIntent requires live animation stance flags");
        const float value = core::intent_filter::update(*state, operation.settings,
                                                        host.animation.motion_intents.get(operation.intent), frame.dt,
                                                        {(flags & 0x20000000u) != 0, (flags & 0x40000000u) != 0});
        output.insert(operation.filtered_intent, value);
    } else {
        // End removes the key even when another active behavior wrote that
        // alias. Native map removal 82BC1068 has no per-behavior ownership counter.
        output.remove(operation.filtered_intent);
    }
}

} // namespace skate3::anim::motion::filter
