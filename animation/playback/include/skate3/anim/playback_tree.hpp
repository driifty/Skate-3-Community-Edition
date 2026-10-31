#pragma once
// Andale/ACS playback tree of the TU3 skater animation, ported from the Rust
// reference (skate-core animation/{clip_clock,playback_clip,playback_attributes,
// playback_parameters,phase_blend,playback_transition,playback_tree*}.rs and
// output/attributes.rs). Provenance: RECOVERED per reference, addresses are the
// reference's; errors are exceptions where the reference returns Err.
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace skate3::anim {

// ---- Names and attributes (output/attributes.rs, skeleton_input/name.rs) ----
// Native five-word text encoding 823C3C78 with six-character chunks 82382B50.
struct AttributeName {
    std::array<std::uint32_t, 5> words{};
    friend bool operator==(const AttributeName&, const AttributeName&) = default;
    friend auto operator<=>(const AttributeName& a, const AttributeName& b) { return a.words <=> b.words; }
};
AttributeName encode_name(std::string_view text);

// Six union lanes keep initialisation separate from value (std::nullopt = never written).
using AttributePayload = std::array<std::optional<std::uint32_t>, 6>;
struct AnimationAttribute {
    AttributePayload payload{};
    float begin_time{-1.f}, end_time{-1.f};
    AttributeName name{};
    std::uint8_t status{};
    std::uint8_t kind{}; // 0/2 scalar, 1 vector, 3 six-word payload
    std::int32_t sequence_id{-1};
    // Observable field assignment 8258EED0.
    void copy_from(const AnimationAttribute& source);
};
// Native 24-byte MG record; 8258F210 makes an untimed scalar (status 6).
struct MotionGraphAttribute {
    AttributeName name{};
    float value{};
    AnimationAttribute to_animation() const;
};
struct SettableAttribute {
    AttributeName name{};
    float value{};
    bool normalized{};
    std::int32_t sequence_id{-1};
};
// Queue 82D19100: replace by (name, sequence) else append.
class SettableAttributes {
public:
    void set(const SettableAttribute&);
    const std::vector<SettableAttribute>& entries() const { return entries_; }
    void clear() { entries_.clear(); }
private:
    std::vector<SettableAttribute> entries_;
};
// Attribute::Mirror 82530F48 bone-name pairs from the stock hierarchy.
struct AttributeMirror {
    std::vector<std::pair<AttributeName, AttributeName>> pairs;
    void apply(AnimationAttribute&) const;
};
void blend_attribute(AnimationAttribute& left, const AnimationAttribute& right, float weight); // 82D161B0
void scale_attribute(AnimationAttribute&, float weight);                                       // 82D16370
void add_weighted_attribute(AnimationAttribute& left, const AnimationAttribute& right, float weight); // 82D16428
std::vector<AnimationAttribute> intersect_attributes(std::vector<AnimationAttribute> left,
                                                     std::span<const AnimationAttribute> right, float weight);

// ---- Clip clock (clip_clock.rs: 82D25A00, 825902C0, 827B8BD8/8C38/8B90, 82D264C0) ----
struct AdvanceResult {
    bool crossed_end{};
    float overshoot{-1.f};
    float remaining_before_wrap{-1.f};
};
struct ClipClock {
    float frames{}, fps{}, base_speed{}, speed{1.f}, length{}, time{}, previous_time{};
    std::uint32_t loops_since_evaluation{};
    bool looping{}, phase_controlled{};
    void set_time(float time);
    void set_speed(float speed);
    float sample_time() const;
    void advance(float delta_seconds, float phase, AdvanceResult&);
    void commit_evaluation(); // 82D25C20/24
    std::uint8_t attribute_status(float begin, float end) const;
};

// ---- Direct clip (playback_clip.rs: 827B8AB0, 82D25A00, 82D25E30, 82D164F8, 82D193E0) ----
struct PlaybackClipAttribute {
    AttributeName name{};
    std::uint8_t kind{};
    float begin{}, end{};
    std::vector<std::uint32_t> payload;
};
struct PlaybackClip {
    ClipClock clock;
    std::vector<PlaybackClipAttribute> attributes;
    PlaybackClip() = default;
    PlaybackClip(float frames, float fps, float base_speed, std::uint32_t flags, std::vector<PlaybackClipAttribute>);
    std::vector<AnimationAttribute> attribute_list(std::uint32_t mask) const;
    std::optional<AnimationAttribute> attribute(const AttributeName&, std::uint32_t mask) const;
private:
    AnimationAttribute materialize(const PlaybackClipAttribute&, std::uint8_t status) const;
};
float sample_curve(std::span<const std::uint32_t> words, float time);

// ---- Pose commands and evaluation parameters ----
struct PoseCommand {
    enum class Kind { Clip, Blend, WeightedBlend, ChannelBlend, Pose, Add, Mirror } kind{};
    std::string name;                // Clip / Pose
    float previous_time{}, time{};   // Clip (82D25B00 bounded source times)
    std::uint32_t loops{};           // Clip
    float weight{};                  // Blend / ChannelBlend
    std::vector<float> weights;      // WeightedBlend
    bool flag{};                     // ChannelBlend use_channels_from_weights / Add motion_is_a
    std::uint32_t trajectory_mode{}; // Mirror
};
struct Evaluation {
    float cull_threshold{};
    bool update_history{};
    // DIAGNOSTIC ONLY: evaluate PhaseBlend with its packed-job slot 82D24F38
    // (fixed 0.3..0.7 window, blend weight t) instead of the immediate slot
    // 82D24D80 that pose evaluation uses (research/ANIMATION_GRAPH.md).
    bool packed_phase_blend{};
};

// ---- Transition settings (playback.rs) ----
struct TransitionSettings {
    std::uint32_t kind{};     // 1 play, 2 blend, 3 channelblend, 4 sequence; 0 = no override
    float seconds{};
    std::uint32_t under{};
    std::uint32_t matching{}; // 0 default, 1 current frame, 2 match phase, 3 match frame
    bool use_channels_from_weights{};
};

struct PlaybackTree;
// Deep-copying owning pointer for the recursive tree (Rust Box semantics).
class TreeBox {
public:
    TreeBox() = default;
    explicit TreeBox(PlaybackTree tree);
    TreeBox(const TreeBox&);
    TreeBox(TreeBox&&) noexcept = default;
    TreeBox& operator=(const TreeBox&);
    TreeBox& operator=(TreeBox&&) noexcept = default;
    ~TreeBox();
    PlaybackTree& operator*() const { return *ptr_; }
    PlaybackTree* operator->() const { return ptr_.get(); }
private:
    std::unique_ptr<PlaybackTree> ptr_;
};

// Andale PhaseBlend 82D24C40..82D25808, construction 82D1B67C.
struct PhaseBlend {
    AttributeName parameter{};
    std::vector<PlaybackTree> children;
    std::vector<std::size_t> order;
    std::vector<float> values;
    std::size_t left{0}, right{1};
    float weight{}, parameter_value{}, cull_threshold{};
    bool normalized{true};
    float length{}, time{};
    PhaseBlend(AttributeName parameter, std::vector<PlaybackTree> children);
    void set_time(float time);
    void set_speed(float speed);
    void advance(float dt, float phase, AdvanceResult&);
    bool set_attributes(std::span<const SettableAttribute>);
    std::vector<AnimationAttribute> attributes(std::uint32_t mask) const;
    bool query_attribute(const AttributeName&, std::uint32_t mask, AnimationAttribute& output) const;
    bool evaluate(const Evaluation&, bool enabled, std::vector<PoseCommand>&);
private:
    float phase() const;
    void update_length(float phase);
};

// Andale BlendSpace 82D22DA0..82D24B90.
struct Simplex {
    std::vector<std::size_t> children;
    std::vector<std::vector<float>> vertices, normals;
    std::vector<float> scales;
    std::vector<float> coordinates(std::span<const float> point) const; // 82D23898
    std::vector<float> project(std::span<const float> point) const;     // 82D23530/82D23080
};
struct BlendSpace {
    std::vector<AttributeName> parameters;
    std::vector<PlaybackTree> children;
    std::vector<Simplex> simplexes;
    std::vector<float> values;
    std::size_t current{};
    std::vector<float> weights;
    float time{};
    BlendSpace(std::vector<AttributeName> parameters, std::vector<PlaybackTree> children, std::vector<Simplex> simplexes);
    float length() const;
    void set_time(float time);
    void set_speed(float speed);
    void advance(float dt, float phase, AdvanceResult&);
    bool set_attributes(std::span<const SettableAttribute>);
    std::vector<AnimationAttribute> attributes(std::uint32_t mask) const;
    bool query_attribute(const AttributeName&, std::uint32_t mask, AnimationAttribute& output) const;
    bool evaluate(const Evaluation&, bool enabled, std::vector<PoseCommand>&);
};

// Type 11 selection space 82D26CC0/82D26FF8: latches one child on first update.
struct SelectionParameter {
    AttributeName name{};
    std::uint32_t mode{};
    float weight{}, minimum{}, maximum{};
};
struct SelectionCandidate;
struct SelectionSpace {
    std::vector<SelectionParameter> parameters;
    std::vector<SelectionCandidate> candidates;
    std::optional<std::size_t> selected;
    std::vector<std::optional<float>> values;
    float speed{1.f}, requested_time{};
    SelectionSpace(std::vector<SelectionParameter>, std::vector<SelectionCandidate>);
    PlaybackTree* current();
    const PlaybackTree* current() const;
    void set_time(float time);
    void set_speed(float speed);
    void select(std::span<const SettableAttribute>);
    bool set_attributes(std::span<const SettableAttribute>);
};
float selection_distance(std::span<const SelectionParameter>, std::span<const float> values, std::span<const float> candidate);

// TU3 Sequence 82B95C18 and Blend 82B96058/82B961F8/82B963D8.
struct PlaybackTransition {
    TreeBox from, to;
    TransitionSettings settings;
    float elapsed{};
    bool sequence_complete{};
    std::uint32_t serial{}; // MotionAnimation node-pool allocation order (82D186F8); 0 for channel transitions
    PlaybackTransition(PlaybackTree from, PlaybackTree to, TransitionSettings);
    bool complete() const;
    void advance(float dt, float phase, AdvanceResult&);
    bool set_attributes(std::span<const SettableAttribute>);
    std::vector<AnimationAttribute> attributes(std::uint32_t mask) const;
    bool query_attribute(const AttributeName&, std::uint32_t mask, AnimationAttribute& output) const;
    float weight() const; // smoothstep over the authored time (>= 0.05 s)
    bool evaluate(const Evaluation&, bool enabled, std::vector<PoseCommand>&);
};

// SkaterAnim::AddBindPose 82B98118, latched when a named tree is created.
struct BindPose {
    TreeBox motion;
    std::optional<std::string> posture; // posture reference pose name, when posture applies
    bool board_backwards{};
    std::vector<std::uint32_t> mirror_modes;
    std::shared_ptr<const AttributeMirror> attribute_mirror;
};

struct ClipNode {
    std::string name;
    PlaybackClip clip;
};

struct PlaybackTree {
    std::variant<ClipNode, PhaseBlend, BlendSpace, SelectionSpace, PlaybackTransition, BindPose> node;
    float length() const;
    float time() const;
    void set_time(float time);
    void set_speed(float speed);
    void advance(float dt, float phase, AdvanceResult&);
    bool set_attributes(std::span<const SettableAttribute>);
    std::vector<AnimationAttribute> attributes(std::uint32_t mask) const;
    std::optional<AnimationAttribute> attribute(const AttributeName&, std::uint32_t mask) const;
    bool query_attribute(const AttributeName&, std::uint32_t mask, AnimationAttribute& output) const;
    bool evaluate(const Evaluation&, bool enabled, std::vector<PoseCommand>&);
};

struct SelectionCandidate {
    std::string name;
    std::vector<float> values;
    PlaybackTree tree;
};

} // namespace skate3::anim
