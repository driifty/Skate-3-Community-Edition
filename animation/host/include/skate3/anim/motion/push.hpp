#pragma once
// Push family: MotionGraph pushing operations (pushing.rs; factories
// 82BC7ED0/7F98/80B8/8180/8248), stock pushing settings (pushing_settings.rs,
// TU3 82B953E8..82B9584C) and the skate-core riding push records
// (riding/push_behaviors.rs, riding/push_animation.rs). RECOVERED per reference.
// Arithmetic follows the reference: binary32 throughout, std::fma exactly where
// it uses mul_add, the native fsel min/max/clamp forms, and the reference HOST
// policy for the Xenon dot lowering (native_arithmetic.rs dot3: unfused,
// left to right). Not bit-exact Xenon emulation.
#include "skate3/anim/motion/common.hpp"
#include <bit>
#include <filesystem>
#include <vector>

namespace skate3::anim {
class AnimationMetadata;
class StockCollections;
} // namespace skate3::anim

namespace skate3::anim::motion {
class MotionHost;
}

namespace skate3::anim::motion::push {

struct PushOperation {
    enum class Kind : std::uint8_t {
        InitPush,
        ComputeFirstPushStrength,
        ComputeTargetCoefsFromSpeedAndStrength, // regularAttributes, default 1
        ComputeRepushDeadline,                  // regularAttributes, default 1
        SetPushCoefs,                           // onFirstUpdateOnly, default 0
        PushCycle,                              // newPushName, default "LeftPush"
        PushOut,                                // isRightFoot, default 1
    };
    Kind kind{};
    bool regular_attributes{};
    bool on_first_update_only{};
    std::string new_push_name;
    bool is_right_foot{};
    bool operator==(const PushOperation&) const = default;
};
std::optional<PushOperation> parse(const graph::Attributes& a);

// ---------------------------------------------------------------- push_animation.rs
// 0x82BAD658 maps held time to strength; 0x82BACF50 updates the three Andale
// parameters. These do not select an animation or synthesize root motion.
struct PushBlendParameters {
    float hstr_vel_b{};
    float lstr_vel_b{};
    float vel_e{}; // negative current value: native uninitialized sentinel
    bool operator==(const PushBlendParameters&) const = default;
};
struct PushAnimationCurves {
    PointGraph<8> button_time_max;         // anim_motion/pushing +640 (x +656, y +688)
    PointGraph<8> button_time_to_dv;       // +560 (x +576, y +608)
    PointGraph<8> blend_speed_over_frames; // +720 (x +736, y +768)
    PointGraph<8> blend_acc_over_frames;   // +800 (x +816, y +848)

    // button_time_to_dv(unit(held / button_time_max(speed))).
    float strength(float held_seconds, float speed) const;
    // The values written to shared properties +8/+12/+16 and then published
    // as HSTR_VEL_B, LSTR_VEL_B, VEL_E, in that order. The frame factor is the
    // native constant 0x820849C8 (0x3C888889), not the graph dt.
    PushBlendParameters update_blend(PushBlendParameters current, PushBlendParameters target, float forward_speed,
                                     float delta_seconds) const;
};

// ---------------------------------------------------------------- push_behaviors.rs
struct PushClipMetrics {
    float length{}, begin_velocity{}, end_velocity{};
    bool operator==(const PushClipMetrics&) const = default;
};
struct PushAttributes {
    // Native order: low-speed/high-strength, high-speed/high-strength,
    // low-speed/low-strength, high-speed/low-strength.
    std::array<PushClipMetrics, 4> clips{};
    float minimum_begin_velocity{}, maximum_begin_velocity{}, minimum_delta_velocity{}, maximum_delta_velocity{};
    bool operator==(const PushAttributes&) const = default;

    // 82B954D8, after 82B95620 obtains each tree's length and its last
    // HStr_Vel_B/LStr_Vel_B and Vel_E attributes. No fitted clip coefficients.
    static PushAttributes from_clips(const std::array<PushClipMetrics, 4>& clips);
    // ComputeTargetCoefsFromSpeedAndStrength 82BAD260: distance-weighted
    // velocity blend (accounts for differing clip lengths).
    PushBlendParameters target(float forward_speed, float strength) const;
    // ComputeRepushDeadline::End 82BADA90: writes PushState.out_factor.
    float out_factor(float forward_speed, float strength, float speed_weight, float maximum_out) const;
};
// 8258F488 and final reset 825953B0 zero the complete push state.
struct PushState {
    float out_factor{};
    float current_push_dv{};
    PushBlendParameters current;
    PushBlendParameters target;
    bool continue_push{};
    bool operator==(const PushState&) const = default;
    // InitPush::Begin 82BAD5B8, preserves out_factor.
    void initialize_push();
};
struct FirstPushStrength {
    float simulated_held_seconds{};
    bool push_from_teleport{}, first_push{}, first_update{};
    bool operator==(const FirstPushStrength&) const = default;
    // Begin 82BAD6E8: capture teleport eligibility once per activation.
    static FirstPushStrength begin(float time_since_teleport, float teleport_window);
    // Update 82BAD7A8: the teleport path evaluates the old simulated time
    // before adding dt. A released first push cannot be resumed here.
    void update(PushState& state, const PushAnimationCurves& curves, std::optional<float> pushing, float forward_speed,
                float dt);
};
// A snapshot of the authored MG intent list, not raw controller buttons.
struct PushIntents {
    std::optional<float> pushing;
    bool new_push{};
    // Presence of the configured newPushName (RightPush or LeftPush in stock).
    bool configured_foot{};
};
enum class PushCyclePhase : std::uint8_t { HoldingFirst, WaitingNext, HoldingNext, NextReleased };
struct PushCycle {
    PushCyclePhase phase{};
    float next_push_dv{};
    // Begin 82BADCD0.
    static PushCycle begin(PushState& state, const PushAnimationCurves& curves, const PushIntents& intents);
    // Update 82BADE38. Separate phase checks allow the release and next-press
    // path to run in one graph update, as in the recovered code.
    void update(PushState& state, const PushAnimationCurves& curves, const PushIntents& intents, float forward_speed,
                float maximum_holding_acceleration);
};
// Physics outputs consumed by GetFootPos 82595B28. All positions are world
// space; deck axes come from the live reckoning transform, not a render pose.
struct PushFootFrame {
    std::array<float, 4> left_foot{}, right_foot{}, deck_position{}, deck_y{}, deck_z{};
    bool skateboard_flipped{};
    // TU3 82595B28: [dot3(foot - deck, +-deck_z), dot3(foot - deck, deck_y)],
    // deck_z negated when the skateboard is flipped.
    std::array<float, 2> out_distance(bool right) const;
};

// ---------------------------------------------------------------- pushing_settings.rs
// PushingSettings (anim_motion/pushing + authored clip metadata of the eight
// R_PUSH* trees).
struct PushingSettings {
    PushAnimationCurves curves;
    float teleport_window{};              // pushing_usemaxpushfromteleporttime (+1704)
    float maximum_holding_acceleration{}; // max_holding_acc (+1788)
    float out_speed_weight{};             // dynamic_out_factor_speed_vs_acc (+1840)
    float maximum_out_factor{};           // last_push_out_time (+1808)
    PushAttributes regular;
    PushAttributes mongo;
    // TU3 82BAD3B4..3DC / 82BADBB8..BE0; GetIsSwitch, not natural stance:
    // regular when regular_attributes != is_switch, else mongo.
    const PushAttributes& attributes(bool regular_attributes, bool is_switch) const;
};

// A tree's ordered attributes. The value is its first payload lane, including
// non-scalar types: native 82B95620 does not filter the attribute type.
struct PushTreeAttribute {
    std::string name;
    float first_payload{};
};
struct PushTreeMetadata {
    float length{};
    std::vector<PushTreeAttribute> attributes;
};
// pushing_settings.rs PushTreeSource: the actual animation tree's length and
// GetAttributes(mask) result in stored order. Missing assets must throw.
class PushTreeSource {
public:
    virtual ~PushTreeSource() = default;
    virtual PushTreeMetadata metadata(std::string_view tree_name, std::uint32_t attribute_mask) = 0;
};
// impl PushTreeSource for AnimationMetadata: Init 827B8AB0 length with its
// (frames - 1) / ((1 * base_speed) * fps) order, then GetAttributes 82D25E30
// in stored order (untimed records bypass both mask tests, timed records use
// GetAttributeStatus). Throws "<tree>: attribute <name> needs type<id>
// evaluation" for a type other than 0/1/3 (Attribute::Init 82D164F8).
PushTreeMetadata push_tree_metadata(const AnimationMetadata& metadata, std::string_view tree_name,
                                    std::uint32_t attribute_mask);
class MetadataPushTrees final : public PushTreeSource {
public:
    explicit MetadataPushTrees(const AnimationMetadata& metadata) : metadata_(metadata) {}
    PushTreeMetadata metadata(std::string_view tree_name, std::uint32_t attribute_mask) override {
        return push_tree_metadata(metadata_, tree_name, attribute_mask);
    }

private:
    const AnimationMetadata& metadata_;
};

// pushing_settings.rs `attributes`: the four trees' length and last matching
// HStr_Vel_B/LStr_Vel_B (begin) and Vel_E (end) first payloads, compared as
// five-word FastStrings. Missing outputs throw "<tree>: missing
// begin-velocity attribute" / "<tree>: missing Vel_E attribute".
PushAttributes push_attributes(PushTreeSource& trees, const std::array<std::string_view, 4>& names);

namespace detail {
// pushing_settings.rs `curve`: words::<20>, x = words[4..12], y = words[12..20].
template <class Collections>
PointGraph<8> pushing_curve(const Collections& data, std::string_view name) {
    const auto words = data.template words<20>("anim_motion", "pushing", name);
    PointGraph<8> graph;
    for (std::size_t i = 0; i < 8; ++i) {
        graph.x[i] = std::bit_cast<float>(words[4 + i]);
        graph.y[i] = std::bit_cast<float>(words[12 + i]);
    }
    return graph;
}
// PushingSettings::load over any skate_data Collections-shaped source
// (real(class,key,name) / words<N>(class,key,name)), in the reference's
// field order so the first failing lookup is the one reported.
template <class Collections>
PushingSettings load_pushing_settings(const Collections& data, PushTreeSource& trees) {
    const auto real = [&](std::string_view name) { return data.real("anim_motion", "pushing", name); };
    PushingSettings settings;
    settings.curves.button_time_max = pushing_curve(data, "button_time_max");
    settings.curves.button_time_to_dv = pushing_curve(data, "button_time_to_dv");
    settings.curves.blend_speed_over_frames = pushing_curve(data, "blend_speed_over_frames");
    settings.curves.blend_acc_over_frames = pushing_curve(data, "blend_acc_over_frames");
    // Relative to the anim_motion/pushing layout pointer: 1704, 1788, 1840, 1808.
    settings.teleport_window = real("pushing_usemaxpushfromteleporttime");
    settings.maximum_holding_acceleration = real("max_holding_acc");
    settings.out_speed_weight = real("dynamic_out_factor_speed_vs_acc");
    settings.maximum_out_factor = real("last_push_out_time");
    settings.regular = push_attributes(trees, {"R_PUSHLSP_HSTR_N_0_CYC1", "R_PUSHHSP_HSTR_N_0_CYC1",
                                               "R_PUSHLSP_LSTR_N_0_CYC1", "R_PUSHHSP_LSTR_N_0_CYC1"});
    settings.mongo = push_attributes(trees, {"R_PUSHLSP_HSTR_MONGO_0_CYC1", "R_PUSHHSP_HSTR_MONGO_0_CYC1",
                                             "R_PUSHLSP_LSTR_MONGO_0_CYC1", "R_PUSHHSP_LSTR_MONGO_0_CYC1"});
    return settings;
}
} // namespace detail

// PushingSettings::load(data, trees): anim_motion/pushing from the stock vault
// plus the eight authored R_PUSH* trees.
PushingSettings load_pushing_settings(const StockCollections& data, PushTreeSource& trees);
// The same with the stock bank metadata as the tree source.
PushingSettings load_pushing_settings(const StockCollections& data, const AnimationMetadata& metadata);
// PushingSettings::load_stock: standalone check that loads the stock banks
// (AnimationBanks::load(asset_root).metadata()); game startup shares its banks.
PushingSettings load_stock_pushing_settings(const StockCollections& data, const std::filesystem::path& asset_root);

// ---------------------------------------------------------------- pushing.rs
// The scalar SettableAtt values used here are untimed (begin/end = -1),
// kind 0/status 6, as published by 82D19100. `normalized` is the control flag
// consumed by the animation tree, not a request to clamp the stored scalar.
struct PushSettableAttribute {
    std::string_view name;
    float value{};
    bool normalized{};
    std::int32_t sequence_id{-1};
    bool operator==(const PushSettableAttribute&) const = default;
};
class PushAnimationSink {
public:
    virtual ~PushAnimationSink() = default;
    // Apply in call order to the active animation controller. Upsert the first
    // matching (name, sequence_id), or append, following TU3 82D19100.
    virtual void set_attribute(const PushSettableAttribute& attribute) = 0;
};
// impl PushAnimationSink for Vec<SettableAttribute>.
class PushAttributeList final : public PushAnimationSink {
public:
    std::vector<PushSettableAttribute> entries;
    void set_attribute(const PushSettableAttribute& attribute) override;
};
// impl PushAnimationSink for MotionAnimation: encode(name) into the canonical
// settable queue.
class MotionAnimationPushSink final : public PushAnimationSink {
public:
    explicit MotionAnimationPushSink(MotionAnimation& animation) : animation_(animation) {}
    void set_attribute(const PushSettableAttribute& attribute) override;

private:
    MotionAnimation& animation_;
};

struct PushContext {
    const PushingSettings& settings;
    PushState& shared;
    // The current MG list: Pushing carries accumulated AG-held seconds.
    const IntentMap& motion_intents;
    float forward_speed{};
    float delta_seconds{};
    float time_since_teleport{};
    // ISkaterAnim::GetIsSwitch (TU3 82B97128), distinct from mirror/natural stance.
    bool is_switch{};
    // Empty only for an actor without a physical interface, as in 82595B28.
    // A physical actor must supply its actual skeleton/reckoning outputs.
    std::optional<PushFootFrame> foot_frame;
    PushIntents intents(std::string_view configured_name) const;
};

// One per graph activation (pushing.rs PushInstance::new). Its first-push/cycle
// data must not be shared between separate active nodes, nor retained across a
// fresh activation.
struct PushInstance {
    PushOperation operation;
    std::optional<FirstPushStrength> first_strength;
    std::optional<PushCycle> cycle;
    bool first_update{};
    explicit PushInstance(PushOperation op) : operation(std::move(op)) {}
    void begin(PushContext& context, PushAnimationSink& sink);
    // Throws "ComputeFirstPushStrength updated before Begin" /
    // "PushCycle updated before Begin".
    void update(PushContext& context, PushAnimationSink& sink);
    void end(PushContext& context);
};

// Push lifecycle with the PushContext of motion_execute_leaf.rs.
void execute(MotionHost& host, PushInstance& instance, const Frame& frame, Phase phase);

} // namespace skate3::anim::motion::push
