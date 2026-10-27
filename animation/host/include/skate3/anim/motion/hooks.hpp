#pragma once
// Native MotionGraph transition hooks (motion_hooks.rs), dispatched by the
// stock controller between exiting End and entering Begin callbacks.
// RECOVERED per reference.
#include "skate3/anim/motion/common.hpp"
#include <variant>

namespace skate3::anim::motion::hooks {

// 82BBBB68 copies the authored transition into the next-play override.
struct Override {
    TransitionSettings settings;
    bool operator==(const Override& o) const {
        return settings.kind == o.settings.kind && settings.seconds == o.settings.seconds &&
               settings.under == o.settings.under && settings.matching == o.settings.matching &&
               settings.use_channels_from_weights == o.settings.use_channels_from_weights;
    }
};
// 82BBBBB8 passes the authored name for both channel and tree.
struct MongoPushToAntic {
    std::string animation;
    bool operator==(const MongoPushToAntic&) const = default;
};
// 82BBB848, factory 82BCA6A8 default right = true.
struct GrabSlide {
    bool right{};
    bool operator==(const GrabSlide&) const = default;
};
using MotionHook = std::variant<Override, MongoPushToAntic, GrabSlide>;
// GrabSlide / OverideNextAnimTransitionHook / MongoPushToAntic (untrimmed name).
std::optional<MotionHook> parse(const graph::Attributes& a);

} // namespace skate3::anim::motion::hooks
