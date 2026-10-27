#pragma once
// Slide family: PowerSliding Update 82BB28E8, instance 82BB2D70 and helper
// 82595930 (motion_sliding.rs, motion_sliding_execute.rs). The slide packet
// itself is riding::turning::SlideLatch. RECOVERED per reference.
#include "skate3/anim/motion/common.hpp"
#include "skate3/anim/motion/riding.hpp"

namespace skate3::anim {
class StockCollections;
}
namespace skate3::anim::motion {
class MotionHost;
}

namespace skate3::anim::motion::sliding {

// anim_motion/power_slide (native layout 0, 80, 1688, 1692, 1680).
struct Settings {
    float speed_threshold{};
    float well_into_slide{};
    PointGraph<4> speed_factor;
    PointGraph<4> time_threshold;
    PointGraph<4> threshold;
    PointGraph<8> speed_to_lean;
    PointGraph<8> phys_to_anim_spin;
    float smooth{};
    float minimum_entry{};
    float turn{};
};

struct Operation {
    enum class Kind : std::uint8_t {
        Update,          // PowerSliding
        Create,          // CreateSlide (factory 82BC9100: right defaults true)
        ManualAttribute, // PowerSlideManualAtt
        Deceleration,    // PowerSlideDecel
        Spin,            // PowerSlideSpin
        Candidate,       // InCandidateSlidingState
        IsPowerSliding,  // IsPowerSliding
    };
    Kind kind{};
    bool right{};
    bool operator==(const Operation&) const = default;
};
std::optional<Operation> parse(const graph::Attributes& a);

// motion_sliding.rs Settings::load (anim_motion/power_slide).
Settings load_sliding_settings(const StockCollections& data);

// Native instance 8..20; the three high flags initialize clear.
struct State {
    float not_sliding_time{};
    float previous_right{};
    float previous_left{};
    bool was_ground{};
    bool was_right_start{};
    bool was_left_start{};
    // PowerSliding Update 82BB28E8 (RightSlide/LeftSlide[Start] motion intents).
    void update(const MotionAnimation& animation, std::uint32_t category, float speed, float direction, float dt,
                const Settings& settings, riding::turning::SlideLatch& output);
};

// 82595930 normalizes Motion80 with two root and reciprocal refinements, then
// dots the authored Reckoning Z, reversing for Motion273.
float direction(const std::array<float, 4>& velocity, std::array<float, 4> z, bool flipped);
// CreateSlide Update 82BB2F60, ordered packet values (Slide, Turn).
std::array<float, 2> create(const riding::turning::SlideLatch& latch, bool authored_right, std::optional<float> right_intent,
                            std::optional<float> left_intent, const Settings& settings);
// PowerSlideDecel 82BB31B0: inverse Ground basis rotates velocity without
// translation; local Y is zeroed before measuring the horizontal speed.
float deceleration(float& previous, const std::array<float, 4>& velocity, const std::array<std::array<float, 4>, 4>& ground,
                   const Settings& settings);
// PowerSlideSpin Begin 82BB33C8; the input is GetSlideDirection 82595930.
float spin(float direction, const Settings& settings);

// MotionHost::execute_slide (motion_sliding_execute.rs). Settings are required
// where the reference passes them (PowerSliding / CreateSlide / PowerSlideDecel
// Update, PowerSlideSpin Begin).
void execute(MotionHost& host, BehaviorId behavior, const Operation& operation, const Frame& frame, Phase phase);

} // namespace skate3::anim::motion::sliding
