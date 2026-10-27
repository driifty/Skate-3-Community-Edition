#pragma once
// Trick family (motion_tricks.rs): SetTrickAttr 82BC7848, SetTrickHeight
// 82BAEE90, handplant antic/score leaves, MonitorUnderflip, SetDark and
// UpdateIsWeightOnNose (82BB2670/26D0). RECOVERED per reference.
#include "skate3/anim/motion/common.hpp"

namespace skate3::anim::motion {
class MotionHost;
}

namespace skate3::anim::motion::tricks {

struct Operation {
    enum class Kind : std::uint8_t {
        FootPlantAbsorb,
        HandplantAntic, // SetHandPlantAnticLength
        HandplantScore, // ScoringHandPlants
        Height,         // SetTrickHeight
        Attribute,      // SetTrickAttr
        Scoring,        // ScoringTrick (unreachable from MotionFactory, kept as the reference declares it)
        MonitorUnderflip,
        Dark,         // SetDark
        WeightOnNose, // UpdateIsWeightOnNose
    };
    Kind kind{};
    // HandplantScore: handplantname, up/left/down/right, intentX/intentY.
    std::string base;
    std::array<std::optional<std::string>, 4> directions;
    std::array<std::string, 2> intents;
    // Height: from, rename, setToValue, trickFromManual / trickFromGrind presence.
    AttributeName from{}, rename{};
    std::optional<float> value;
    bool manual{}, grind{};
    // Attribute / Scoring: encode(trick, default "").
    AttributeName trick{};
    bool operator==(const Operation&) const = default;
};
std::optional<Operation> parse(const graph::Attributes& a);

struct Requests {
    bool underflip{};
    bool dark_catch{};
};

// motion_tricks.rs execute; `updates` is the Instance::Trick counter.
void execute(MotionHost& host, const Operation& operation, std::int32_t& updates, Phase phase);

} // namespace skate3::anim::motion::tricks
