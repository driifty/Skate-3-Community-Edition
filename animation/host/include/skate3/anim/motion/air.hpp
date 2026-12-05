#pragma once
// Air family: ClearTrickAttr (End 82BB5DB0), ControlAirLegExtension
// (motion_air_leg.rs 82BAF450, skate-core animation/air_leg_extension.rs
// 82BAF538), BodySpin 82BAB640 (motion_spin.rs), AirDismounting
// (motion_air_dismounting.rs: Begin 82BB93E0, Update 82BB94C0), HippyJumpAntic
// (motion_hippy_jump.rs: ctor 82BCBF60, Update 82BBE900) and FingerFlipOut
// (motion_finger_flip.rs: Begin 82BB3198, Update 82BB7C40). Routed through
// motion_air_execute.rs and motion_execute_leaf.rs. RECOVERED per reference.
//
// PointGraph knots are evaluated with the already-ported skate-core
// point_graph.rs evaluator 82481E10 (input/native_math.hpp input::PointGraph).
// The stock settings are loaded by the load_* functions below from the game's
// own collections (StockCollections, the skate_data Collections API). A
// MotionSettings entry left empty is an absent producer: the consuming
// lifecycle throws "<operation> requires stock settings" at the point where
// the reference reads its always-loaded settings.
#include "skate3/anim/motion/common.hpp"

namespace skate3::anim {
class StockCollections;
}

namespace skate3::anim::motion {
class MotionHost;
}

namespace skate3::anim::motion::air {

// ClearTrickAttr: End -> IAnimatable 112 -> 82531278 erases the "Trick"
// construction key; Begin/Update are 82B61BB8 (implemented).
void clear_trick_attribute(MotionAnimation& animation, Phase phase);

// ---------------------------------------------------------------- air leg
enum class Bone : std::uint8_t { Board, LeftToe, RightToe };
struct AirLegOperation {
    AttributeName height{}; // driveDistToCom, default "disttocog"
    Bone bone{};            // bone: LeftToeBase / RightToeBase / else (default Skateboard_Root) Board
    bool operator==(const AirLegOperation&) const = default;
};
AirLegOperation parse_air_leg(const graph::Attributes& a);
struct AirLegSettings { // anim_motion/inair_disttocog (Globals 336)
    float going_up_speed{}, going_down_speed{}, minimum_height{}, preland_velocity{}, preland_final_height{},
        offboard_multiplier{};
    PointGraph<4> arm_extension;
};
// All vectors are preceding completed physical output in stock coordinates.
struct AirLegPhysical {
    std::array<float, 4> com_velocity{}, com_position{}, system_up{}, right_toe{}, left_toe{};
    float animation_height{};
    bool offboard_316{};
    float remaining_air_time{};
};
// CreateInstance 82BAF980 zeros mode 8, distance 12 and descending_time 16.
struct AirLegState {
    std::uint32_t mode{};
    float height{};
    float descending_time{};
    bool needs_initial_attribute() const { return mode == 0; }
    bool needs_prelanding_query(const AirLegPhysical& p) const {
        return mode == 2 || (mode == 1 && p.com_velocity[1] < 0.f);
    }
    // ControlAirLegExtension 82BAF538: returns {height, extension}. The first
    // update seeds the height but does not also advance its new mode.
    std::array<float, 2> update(Bone bone, const AirLegPhysical& p, const AirLegSettings& settings, float dt,
                                const std::optional<AnimationAttribute>& initial_attribute, bool prepare_to_land);
    void preland(Bone bone, const AirLegSettings& settings, float dt);
};
// 82BAFDB8 checks the named FullExtension attribute after the physical query.
bool prepare_to_land(bool physical_query, const std::optional<AnimationAttribute>& full_extension,
                     const AirLegPhysical& p, const AirLegSettings& s);
// motion_air_execute.rs AirLeg arm (Update only).
void execute_air_leg(MotionHost& host, const AirLegOperation& operation, AirLegState& state, const Frame& frame,
                     Phase phase);

// ---------------------------------------------------------------- body spin
struct SpinSettings { // anim_motion/body_spin, inair_disttocog, body_tilt; animation/default
    PointGraph<8> map;
    float blend_out{}, blend_in{}, maximum_acceleration{}, maximum_delta{}, final_height{}, height_velocity{},
        on_deck_height{}, override_x{}, override_velocity_y{};
    PointGraph<8> landing_distance;
    float host_direction = 1.f; // ==== Realistic Mod ==== x the BodySpin intent the shoulder channels follow (Krinsher's "Spin Shoulder Direction")
};
// Publication fields used only by the native airborne prelanding query.
struct PrelandingPhysical {
    bool air_444{};
    float air_normal_144_y{};
    float animation_16_x{};
    float com_velocity_y{};
    bool offboard_316{};
    bool offboard_319{};
    float offboard_time_32{};
    bool air_437{};
    float air_normal_36{};
    float air_remaining_184{};
    float animation_height_72{};
    // 825954C0 -> 82595670 (implemented).
    bool override_prelanding(const SpinSettings& settings) const;
    bool near_landing(const SpinSettings& settings) const;
};
// 82BABE20 zero-initializes every scalar and the state enum.
struct SpinState {
    std::uint32_t mode{};
    float previous_spin{}, back{}, back_delta{}, front{}, front_delta{};
    // BodySpin 82BAB640 Update with its five-state channel controller.
    void update(MotionAnimation& animation, std::uint32_t category, std::uint32_t physical_state, bool doing_trick,
                std::array<std::uint32_t, 2> busy_hands, bool mirrored,
                const std::optional<PrelandingPhysical>& prelanding, const SpinSettings& settings);
};
void execute_body_spin(MotionHost& host, SpinState& state, const Frame& frame, Phase phase);

// ---------------------------------------------------------------- air dismounting
struct AirDismountState {
    std::int32_t frames{};
    // Begin: (length - time) * 59.999996, fsel clamp to 1, fctiwz (implemented).
    void begin(float length, float time);
    // Collected-tree membership of "airdismountrevert" (implemented).
    std::optional<std::int32_t> request(std::span<const AnimationAttribute> attributes) const;
};
void execute_air_dismounting(MotionHost& host, AirDismountState& state, Phase phase);

// ---------------------------------------------------------------- hippy jump
struct HippyJumpSettings {
    PointGraph<8> antic_length_to_hippy_height; // anim_motion/hippy_flip
};
struct HippyJumpState {
    bool active{};
    float elapsed{};
    void begin();
    // Update 82BBE900: advance by exactly 1/60 s and write TrickHeight.
    void update(MotionAnimation& animation, const HippyJumpSettings& settings);
    void end();
};
void execute_hippy_jump(MotionHost& host, HippyJumpState& state, Phase phase);

// ---------------------------------------------------------------- finger flip
struct FingerFlipSettings { // anim_motion Hash_41DB0C4F82003A15 / Hash_E0C1407B688858AD
    float minimum{}, maximum{};
    PointGraph<8> curve;
};
struct FingerFlipState {
    float elapsed{};
    void begin();
    // Update 82BB7C40: returns the Grabbing value.
    float update(bool grab_present, float dt, const FingerFlipSettings& settings);
};
void execute_finger_flip(MotionHost& host, const std::string& grab_intent, FingerFlipState& state, const Frame& frame,
                         Phase phase);

// ---------------------------------------------------------------- stock settings
// motion_spin.rs Settings::load (Global 304 body_spin, 336 inair_disttocog,
// 328 body_tilt; animation/default LandingDistanceScalarVsNormalY).
SpinSettings load_spin_settings(const StockCollections& data);
// motion_air_leg.rs load (Globals 336 anim_motion/inair_disttocog).
AirLegSettings load_air_leg_settings(const StockCollections& data);
// motion_hippy_jump.rs Settings::load (anim_motion/hippy_flip).
HippyJumpSettings load_hippy_jump_settings(const StockCollections& data);
// motion_finger_flip.rs Settings::load (GlobalAttributeCollection 164);
// throws "FingerFlipOut has invalid stock timer bounds".
FingerFlipSettings load_finger_flip_settings(const StockCollections& data);

} // namespace skate3::anim::motion::air
