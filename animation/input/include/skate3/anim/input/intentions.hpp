#pragma once
// Controller-derived ActionGraph intents published by the TU3
// ActionGraphInputListener::Fill 825999F0 and its helpers. Port of skate-core
// input/{riding,steering,trick,anticipation,manual,grind,wipeout,offboard}_
// intentions.rs and gameplay_gestures.rs. Each producer reads the already
// updated DerivedControllerInput once; emission order is the reference's.
// Provenance: RECOVERED per reference (addresses cited at each producer).
#include "skate3/anim/input/controller.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace skate3::anim::input {

// One published intention. Names are static strings of the producer.
struct Intent {
    std::string_view name;
    float value{};
    bool operator==(const Intent&) const = default;
};

// riding_intentions.rs PushPreferences: profile component+52 byte58 and
// component+56 byte156. The host owns profile storage/selection.
struct PushPreferences {
    bool automatic_push_enabled{};
    bool automatic_push_right{};
};

// Push, brake, body-spin, kick-turn, steering, crouch, powerslide and world
// grab (825999F0). `actor_flags` is actor+1908.
std::vector<Intent> produce_riding(const DerivedControllerInput& controller, std::uint32_t actor_flags,
                                   PushPreferences preferences);

// TU3 Fill 8259A6C0..A75C (NoInput, emitted 8259ADC8): true when nothing is held / deflected. `pushing` is any final
// NewPush or Pushing intent; `air_reckoning_active` is PhysOut bundle+8 byte452.
bool no_input(const DerivedControllerInput& controller, bool pushing, bool air_reckoning_active);

// steering_intentions.rs: local Turn/HardTurn/HardTurnCrouch dataflow of
// 825999F0. Absence is retained: native never emits a zero Turn.
struct SteeringIntentions {
    std::optional<float> turn, hard_turn, hard_turn_crouch;
    bool operator==(const SteeringIntentions&) const = default;
};
SteeringIntentions produce_steering(std::array<float, 2> left, std::uint32_t actor_flags_1908);

// trick_intentions.rs: grabs, dismount, dark catch, board adjust, tweaks,
// GrabWorld and hand-plant inputs (825FB4C8/825999F0 lineage).
std::vector<Intent> produce_trick(const DerivedControllerInput& controller);

// anticipation_intentions.rs: AnticMag/AnticAngle (82599AD0..9C4C,
// emissions 8259AD0C..AD40); no actor gate.
std::vector<Intent> produce_anticipation(const DerivedControllerInput& controller);

// manual_intentions.rs: Manual/ManualBrake (producer 8259BA28); actor bit 9
// suppresses both. VERIFIED against the 8259BA28 listing: 0.9 at 820997B8,
// scale 822F9274 (0x411ffffe), strict >, Y-sign fsel, bit-9 gate, Manual
// emitted before ManualBrake. The length itself (82599BC8..9C40) is RECOVERED.
std::vector<Intent> produce_manual(const DerivedControllerInput& controller, std::uint32_t actor_flags);

// gameplay_gestures.rs: D-pad emote intents, Fill helper 8259BF50.
// VERIFIED against the 8259BF50 listing: bumper bits 29/28 gate everything;
// rises Down(26), Left(25), Right(24), Up(27), then helds in the same order;
// value 1.0 from 8231A844.
std::vector<Intent> produce_gameplay_gestures(const DerivedControllerInput& controller);

// grind_intentions.rs: emissions 8259ACF0..8259AD94 (Skate 3 sums both X axes).
std::vector<Intent> produce_grind(const DerivedControllerInput& controller);

// wipeout_intentions.rs: helper 8259BC28 called at 8259AA6C.
std::vector<Intent> produce_wipeout(const DerivedControllerInput& controller, std::uint32_t actor_flags_1908,
                                    std::uint32_t physical_flags_204);

// offboard_intentions.rs: discrete inputs (8259C260 and the toggle/sprint
// publications). `air_reckoning_active` is PhysOut bundle+8 byte452.
std::vector<Intent> produce_offboard_discrete(const DerivedControllerInput& controller, std::uint32_t actor_flags,
                                              bool air_reckoning_active);

// Completed physical publication read by 825999F0 for the analog off-board
// movement inputs.
struct OffboardAnalogObservation {
    // PhysOutSkeleton+0: effective animation root Z (processed 2476 bit 2).
    std::array<float, 4> effective_skeleton_z{};
    // OffBoard 288 iff OffBoard 333 is nonzero; not normalised here.
    std::optional<std::array<float, 4>> biped_correction;
};
// 8259A7A8..A9BC calculation and 8259AFFC..B088 ordered publications:
// OB_Mag, OB_BipedWorldZ, OB_BipedWorldX, OB_BipedStickMag.
std::array<Intent, 4> produce_offboard_analog(const DerivedControllerInput& controller,
                                              const OffboardAnalogObservation& observation);

} // namespace skate3::anim::input
