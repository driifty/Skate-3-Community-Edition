#pragma once
// FilterMotionGraphIntent (motion_intent_filter.rs, ctor 82BB12C8; skate-core
// animation/intent_filter.rs) routed by motion_filter_execute.rs.
// RECOVERED per reference.
#include "skate3/anim/core/intent_filter.hpp"
#include "skate3/anim/motion/common.hpp"

namespace skate3::anim::motion {
class MotionHost;
}

namespace skate3::anim::motion::filter {

// skate-core intent_filter::Settings / State (startingValue, defaultValue,
// scale, filter1|filter / filter2 / fakieFilter / mirrorFilter, rampTime,
// blendRising, blendFalling, blendOut, clampVel, clampAcc).
using Settings = core::intent_filter::Settings;
using State = core::intent_filter::State;

struct Operation {
    std::string intent;
    std::string filtered_intent;
    Settings settings;
    bool operator==(const Operation&) const = default;
};
Operation parse(const graph::Attributes& a);
// 82BA0A48 ordinal: none 0, negate 1, abs 2, oneMinus 3, clamp 4, angleFlip 5,
// angleRot90 6, angleRotN90 7 (FastString-keyed comparison).
std::uint32_t filter_kind(std::optional<std::string_view> value);

// MotionHost::execute_intent_filter (motion_filter_execute.rs): Begin publishes
// startingValue, Update filters the live MG intent with the live ISkaterAnim
// stance (82BB17D0), End removes the filtered key (82BC1068).
void execute(MotionHost& host, BehaviorId behavior, const Operation& operation, const Frame& frame, Phase phase);

} // namespace skate3::anim::motion::filter
