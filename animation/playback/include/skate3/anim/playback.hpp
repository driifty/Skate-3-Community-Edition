#pragma once
// MotionGraph PlayAnimation (ctor 82BB4B38, Begin 82BB5188, Update 82BB5670;
// End is the verified no-op 82B61BB8), its parameter refresh 82BB4760, and the
// stock tree owner the graph plays into (skate-game graph_host/motion_animation.rs).
// Provenance: RECOVERED per reference. Tree construction from bank metadata is a
// host-supplied factory (the data module's TreeMetadata).
#include "skate3/anim/playback_tree.hpp"
#include <functional>
#include <map>
#include <stdexcept>

namespace skate3::anim {

// Native six-character-chunk identifiers retaining up to 36 bytes.
std::array<std::uint32_t, 6> intent_key(std::string_view text);

// Canonical MotionGraph/ActionGraph intent storage (skate-core graph/intents.rs
// IntentMap; FastString 823C3BF8 keys). Kept local to playback so this module
// stays independent of the graph module (as input/intent_map.hpp); identical
// semantics to graph::IntentMap: names that encode identically are aliases
// sharing one value, most recent write wins. RECOVERED per reference.
class IntentMap {
public:
    using Key = std::array<std::uint32_t, 6>;
    std::optional<float> insert(std::string_view name, float value);
    std::optional<float> get(std::string_view name) const;
    std::optional<float> remove(std::string_view name);
    bool contains(std::string_view name) const { return values_.contains(intent_key(name)); }
    void clear() { values_.clear(); }
    std::size_t size() const { return values_.size(); }
    bool empty() const { return values_.empty(); }
    const std::map<Key, float>& values() const { return values_; }
    // Transport of already-keyed values across module boundaries (graph::IntentMap
    // and input::IntentMap expose the same key encoding through values()).
    static IntentMap from_keys(std::map<Key, float> values);
    bool operator==(const IntentMap&) const = default;

private:
    std::map<Key, float> values_;
};

// SetGrabType/CurrentGrabType authored types (skate-game motion_stock_gameplay.rs
// GrabType). TU3 82BB9BD0: zero is no grab; authored types are one through four.
enum class GrabType : std::uint8_t { Fs, Bs, Nose, Tail };
float grab_type_value(GrabType type);

enum class ParameterSourceKind { MotionIntent, FilteredIntent, LastAnimation };
struct PlaybackParameter {
    ParameterSourceKind source{};
    std::string intent;               // MotionIntent / FilteredIntent
    AttributeName last_attribute{};   // LastAnimation
    std::optional<AttributeName> rename;
    std::optional<float> default_value;
    bool normalized{};
};

struct PlayAnimation {
    std::string animation;
    std::optional<std::string> switch_animation, mirror_animation, no_board_animation;
    float playback_speed{1.f};
    bool apply_posture{};
    TransitionSettings transition;
    std::vector<PlaybackParameter> parameters;
};

struct PlaybackRequest {
    std::string animation;
    float speed{1.f};
    float start_time{};
    TransitionSettings transition;
};

// Values published by the skater animation / physical interfaces.
struct PlaybackContext {
    std::optional<bool> is_switch, is_mirrored, board_available;
    AttributeName pro_skater{};
    std::optional<TransitionSettings> transition_override;
    // ==== Realistic Mod ==== HOST (the player's context only): x a PlayAnimation's playBackSpeed by the animation's name (Krinsher's
    // clip speeds). Empty = TU3.
    std::function<float(const std::string& animation, const PlaybackContext&)> host_play_rate;
};

// Persistent channel timing: NewChannel 82D1CC20, AddTime 82D266A8,
// RemoveExpiredChannels 82D1DA00, EndChannelPrematurely 82D1D6A8 (channel_playback.rs).
struct ChannelSettings {
    std::int32_t priority{};
    bool keep_alive{}, mirrored{};
    float speed{1.f};
    float blend_in{};
    bool hold_during_blend_in{};
    float blend_out{};
    bool hold_during_blend_out{}, use_attributes{};
};
class ChannelPlayback {
public:
    explicit ChannelPlayback(const ChannelSettings&);
    ChannelSettings settings;
    float weight{}, influence{1.f};
    bool expired() const;
    void end();
    void end_with(float seconds, bool from_last_frame);
    bool can_transition(bool resurrect) const { return !(blend_out_elapsed_ > 0.f) || resurrect; }
    void transition(const ChannelSettings&, bool resurrect); // StartTransition 82D1D398..D47C
    bool advance(float dt, float length, float time);       // fades use pre-update elapsed times
    void did_advance(const AdvanceResult&);
    std::vector<AnimationAttribute> merge_attributes(std::vector<AnimationAttribute> base, std::span<const AnimationAttribute> channel) const;
private:
    float blend_in_elapsed_{}, blend_out_elapsed_{}, resurrection_elapsed_{}, resurrection_duration_{};
    std::uint32_t flags_{};
};
// ChannelAnimatable's ordered persistent overlays (motion_channels.rs).
class MotionChannels {
public:
    struct Channel { std::string name; PlaybackTree tree; ChannelPlayback playback; };
    void reset() { channels_.clear(); }
    bool has(std::string_view name) const;
    float remaining(std::string_view name) const; // 82D1D5F8
    float elapsed(std::string_view name) const;   // 82D1D4B8
    bool in_transition(std::string_view name) const; // 82B96FF0
    void insert(std::string name, PlaybackTree tree, const ChannelSettings&);
    void end(std::string_view name);
    void end_with(std::string_view name, float seconds, bool from_last_frame);
    bool influence(std::string_view name, float value);
    bool can_transition(std::string_view name, bool resurrect);
    void transition(std::string_view name, PlaybackTree tree, const ChannelSettings&, const TransitionSettings&, bool resurrect);
    void retire();                       // 82B96F88
    void advance(float dt, float phase);
    void set_attributes(std::span<const SettableAttribute>);
    std::vector<AnimationAttribute> attributes(std::vector<AnimationAttribute> base, std::uint32_t mask) const;
    bool query_attribute(const AttributeName&, std::uint32_t mask, AnimationAttribute& output) const; // 82B96AB0
    void evaluate(const Evaluation&, std::vector<PoseCommand>&);
    std::vector<Channel>& list() { return channels_; }
    const std::vector<Channel>& list() const { return channels_; }
private:
    Channel* find(std::string_view name);
    const Channel* find(std::string_view name) const;
    std::vector<Channel> channels_;
};

// Posture profile selection and the pending GetAnimTree latch (posture.rs):
// 82590B50 maps profile values, 82678990 sets the latch, 82B984C8 consumes it.
struct PendingPosture {
    std::uint32_t profile{};
    bool pending{};
    // Registration order at 82858810.
    std::optional<std::string> selected_pose() const;
};

// Thrown by a TreeFactory when no stock bank holds the requested top-level name:
// GetAnimTree 82B980A0 -> 82D19648 walks the databases with tree lookup 82D1B5B8
// and returns null (VERIFIED in the TU3 listing). MotionAnimation::play turns it
// into the native null-tree result; every other factory error keeps propagating.
class MissingAnimation : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Builds the authored tree for a name (82D1B9B4.. selector resolution uses the
// construction values). Supplied by the host from the stock bank metadata.
// Must throw MissingAnimation (only) for a name absent from every bank.
using TreeFactory = std::function<PlaybackTree(const std::string& name,
                                               std::span<const std::pair<AttributeName, AttributeName>> construction)>;

// How Play manages the main tree's transition nodes. Tu3Pool is the game (RECOVERED, a2afa82): the animation
// service's node pool (init 82D181D0, sized by SkaterAnim 82B97F50 to 4 nodes, 3 of them blends); Play 82D186F8
// collapses the oldest blend when a blend finds all 3 blend nodes alive, then the oldest node when 3 nodes are
// alive, and transitionUnder (82D188AC / 82D18954) nests under the NEWEST node's target. Unbounded is the Rust
// reference's play() (skate-game graph_host/motion_animation.rs): no pool, transitionUnder nests under the root
// transition's target. The graph-level parity recordings were made with the reference, so its replay
// (anim_graph_parity_replay) selects Unbounded; everything else keeps the game's pool.
enum class TransitionNodes { Tu3Pool, Unbounded };

// The persistent main-tree owner (MotionAnimation). Channels are a later port.
class MotionAnimation {
public:
    explicit MotionAnimation(TreeFactory factory);
    void set_hierarchy(std::span<const std::string> names, std::span<const std::int32_t> mirror_indices);

    // PlaybackService.
    void set_construction_value(const AttributeName& name, const AttributeName& value);
    void set_posture_enabled(bool enabled) { posture.pending = enabled; } // every Play Begin overwrites the latch
    bool play(const PlaybackRequest&);
    // Test observer: sees every Play request first, before validation (the
    // graph-level parity replay compares them with the reference's recording).
    std::function<void(const PlaybackRequest&)> play_observer;
    // Transition-node management of play() (TransitionNodes); not touched by reset_from_stock.
    TransitionNodes transition_nodes = TransitionNodes::Tu3Pool;
    bool new_channel(const std::string& name, const std::string& animation, const ChannelSettings&);
    bool transition_channel(const std::string& name, const std::string& animation, const ChannelSettings&,
                            const TransitionSettings&, bool resurrect, bool create_missing);
    MotionChannels channels;
    PendingPosture posture;
    bool posture_bank_valid{}; // a registered static posture-pose bank exists
    void set_attribute(const SettableAttribute& a) { settable_.set(a); }
    // motion_animation.rs pending_parameter: first queued settable value named `name`.
    std::optional<float> pending_parameter(const AttributeName& name) const {
        for (const auto& a : settable_.entries())
            if (a.name == name) return a.value;
        return std::nullopt;
    }

    // ParameterInputs.
    IntentMap motion_intents, filtered_intents;
    std::optional<float> motion_intent(std::string_view name) const { return motion_intents.get(name); }
    std::optional<float> filtered_intent(std::string_view name) const { return filtered_intents.get(name); }
    std::optional<AnimationAttribute> last_attribute(const AttributeName&) const;

    // SkaterAnim flags word at +15180 (bits 30/22/21 mirror, 31 board backwards).
    std::optional<std::uint32_t> skater_animation_flags;

    // ---- MotionHost owner state (skate-game graph_host/motion_animation.rs) ----
    // MG attribute records published this graph update (8258F6E0 AddMgAttribute).
    std::vector<MotionGraphAttribute> motion_attributes;
    // ISkaterAnim grab owner written by SetGrabType Begin/End (82BA7760/82BA7848).
    std::optional<GrabType> grab_type;
    // Construction map (IAnimatable construction values), authored order.
    std::vector<std::pair<AttributeName, AttributeName>> construction_values;
    // Pending SkaterAnim 15184 write from AirDismounting; consumed by the actor.
    std::optional<std::int32_t> air_dismount_revert_frames;
    // SkaterAnim 15188/15196/15200 at the graph publication boundary.
    std::uint32_t natural_stance{1}, relative_stance{0}, requested_stance{0};
    // ResetSkaterAnimation asks the actor to clear the ActionGraph intent map.
    bool reset_action_intents{};

    // 82B98050 + 82D1CAE8 + 82D180E8 (reset_from_stock): masks keep local-player
    // and board-present flags and saved 15200; channels, tree, intents, MG
    // attributes, settable queue and property are reset.
    void reset_from_stock();
    // 82B97308 -> 82B972A8 consumes the requested stance (no playback reset).
    void reset_to_given_stance();
    float current_time() const;   // throws "No current animation tree"
    float current_length() const; // throws "No current animation tree"
    void begin_graph_update() { motion_attributes.clear(); }
    // AttachIntent 82BB5AE0: packet record, then the optional tree parameter.
    void attach(std::string_view intent, const AttributeName& attribute, bool set);
    void emit_packet(const AttributeName& name, float value) { motion_attributes.push_back({name, value}); }
    void set_grab_type(GrabType type);
    void clear_grab_type() { grab_type.reset(); }
    // S3 virtual 48 -> 825310E0 current root query (GrindControlFade); partial
    // results are retained. Throws when there is no current tree.
    bool query_current_attribute(const AttributeName& name, std::uint32_t mask, AnimationAttribute& output) const;

    // 825310F0: retire completed transitions, reset property once, advance.
    void advance(float dt, float phase);
    void apply_parameters();
    std::vector<PoseCommand> evaluate_pose(const Evaluation&);
    void refresh_tree_attributes();
    void jump_into(const AttributeName&); // JumpInto Update 82BACDC0
    void synchronize_air_time(float fraction); // MatchAirTime 82BBA198..1CC

    bool in_transition() const;
    const std::vector<AnimationAttribute>& tree_attributes() const { return tree_attributes_; }
    AdvanceResult property() const { return property_; }
    const PlaybackTree* current() const { return current_ ? &*current_ : nullptr; }
    const std::optional<std::string>& current_name() const { return current_name_; }

private:
    PlaybackTree add_bind_pose(PlaybackTree motion, std::optional<std::string> posture_pose);
    PlaybackTree channel_tree(const std::string& animation, const ChannelSettings&);
    TreeFactory factory_;
    std::optional<PlaybackTree> current_;
    std::optional<std::string> current_name_;
    std::uint32_t next_serial_{}; // allocation order of the transition nodes (the pool lists are oldest first)
    std::shared_ptr<const AttributeMirror> mirror_ = std::make_shared<AttributeMirror>();
    SettableAttributes settable_;
    std::vector<AnimationAttribute> tree_attributes_;
    AdvanceResult property_;
};

// PlayAnimation instance (Begin/Update).
class PlayAnimationInstance {
public:
    void begin(const PlayAnimation&, PlaybackContext&, MotionAnimation&);
    void update(const PlayAnimation&, MotionAnimation&);
    void end() {}
private:
    bool first_update_{};
};

} // namespace skate3::anim
