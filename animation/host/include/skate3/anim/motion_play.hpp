#pragma once
// MotionGraph PlayAnimation construction from its authored attributes and
// `param` children (skate-game graph_host/motion_nodes.rs `play`, `transition`,
// `add_parameter`). Ctor 82BB4B38, AddParam 82BB56B8.
#include "skate3/anim/playback.hpp"
#include "skate3/anim/state_graph.hpp"

namespace skate3::anim {

// transType play/sequence/channelblend -> 1/4/3, anything else (blend) -> 2.
// Default `time` is the source literal 82099280 = 0.2 s (VERIFIED in the TU3 image).
TransitionSettings transition_from(const graph::Attributes&);
PlayAnimation play_animation_from(const graph::Attributes&);
// 82BB56B8: `from` intent / lastAnim; every other `from` string takes filteredIntent.
PlaybackParameter play_parameter_from(const graph::Attributes&);
AttributeName attribute_key(const graph::Attributes&, std::string_view name, std::string_view fallback);

} // namespace skate3::anim
