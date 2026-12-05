#include "skate3/anim/playback.hpp"
#include <bit>
#include <stdexcept>

namespace skate3::anim {
namespace {
template <class... F> struct Overload : F... { using F::operator()...; };
template <class... F> Overload(F...) -> Overload<F...>;

bool has_transition(const PlaybackTree& tree) {
    return std::visit(Overload{[](const PlaybackTransition&) { return true; },
                               [](const PhaseBlend& t) {
                                   for (const auto& c : t.children)
                                       if (has_transition(c)) return true;
                                   return false;
                               },
                               [](const BlendSpace& t) {
                                   for (const auto& c : t.children)
                                       if (has_transition(c)) return true;
                                   return false;
                               },
                               [](const SelectionSpace& t) { return t.current() && has_transition(*t.current()); },
                               [](const BindPose& t) { return has_transition(*t.motion); }, [](const ClipNode&) { return false; }},
                      tree.node);
}

// The service's transition-node pool (82D181D0; SkaterAnim 82B97F50 passes 4 nodes, 3 of them blends): the
// transitions alive in the tree. play() only creates them on the from/to chain, never inside a BindPose.
void collect_transitions(PlaybackTree& tree, std::vector<PlaybackTransition*>& out) {
    if (auto* t = std::get_if<PlaybackTransition>(&tree.node)) {
        out.push_back(t);
        collect_transitions(*t->from, out);
        collect_transitions(*t->to, out);
    }
}
// 82D18658: the parent's from / to (or the current tree) takes the node's target (+12); the source (+16) is freed.
bool collapse_transition(PlaybackTree& tree, std::uint32_t serial) {
    auto* t = std::get_if<PlaybackTransition>(&tree.node);
    if (!t) return false;
    if (t->serial == serial) {
        PlaybackTree target = std::move(*t->to);
        tree = std::move(target);
        return true;
    }
    return collapse_transition(*t->from, serial) || collapse_transition(*t->to, serial);
}
// The oldest (lowest serial) node, of the blend kinds only when `blends` is set; nullptr when none qualifies.
PlaybackTransition* oldest_transition(const std::vector<PlaybackTransition*>& nodes, bool blends) {
    PlaybackTransition* oldest = nullptr;
    for (auto* t : nodes)
        if ((!blends || t->settings.kind != 4) && (!oldest || t->serial < oldest->serial)) oldest = t;
    return oldest;
}

PlaybackTree prune(PlaybackTree tree) {
    if (auto* transition = std::get_if<PlaybackTransition>(&tree.node)) {
        if (transition->complete()) return prune(std::move(*transition->to));
        *transition->from = prune(std::move(*transition->from));
        *transition->to = prune(std::move(*transition->to));
        return tree;
    }
    std::visit(Overload{[](BlendSpace& t) {
                            for (auto& c : t.children) c = prune(std::move(c));
                        },
                        [](PhaseBlend& t) {
                            for (auto& c : t.children) c = prune(std::move(c));
                        },
                        [](SelectionSpace& t) {
                            for (auto& c : t.candidates) c.tree = prune(std::move(c.tree));
                        },
                        [](BindPose& t) { *t.motion = prune(std::move(*t.motion)); }, [](auto&) {}},
               tree.node);
    return tree;
}

// Deferred raw-tree callback in SelectionSpace::SetAttributes (selection_space_host.rs).
void prepare_selection_spaces(PlaybackTree& tree, std::span<const SettableAttribute> attributes) {
    std::visit(Overload{[&](SelectionSpace& s) {
                            s.select(attributes);
                            prepare_selection_spaces(*s.current(), attributes);
                        },
                        [](BlendSpace&) {}, // type 6 SetAttributes 82D24078 consumes its own parameters only
                        [&](PhaseBlend& p) {
                            for (auto& c : p.children) prepare_selection_spaces(c, attributes);
                        },
                        [&](PlaybackTransition& t) {
                            prepare_selection_spaces(*t.to, attributes);
                            if (t.settings.kind == 4 && !t.complete()) prepare_selection_spaces(*t.from, attributes);
                        },
                        [&](BindPose& b) { prepare_selection_spaces(*b.motion, attributes); }, [](ClipNode&) {}},
               tree.node);
}

void refresh_parameters(std::span<const PlaybackParameter> parameters, bool beginning, MotionAnimation& service) {
    for (const auto& p : parameters) {
        AttributeName name{};
        std::optional<float> value;
        bool normalized = false;
        switch (p.source) {
        case ParameterSourceKind::MotionIntent: {
            name = p.rename.value_or(encode_name(p.intent));
            const auto found = service.motion_intents.get(p.intent);
            value = found ? found : p.default_value;
            normalized = p.normalized;
            break;
        }
        case ParameterSourceKind::FilteredIntent: {
            name = p.rename.value_or(encode_name(p.intent));
            const auto entry = service.filtered_intents.get(p.intent);
            const bool found = entry.has_value();
            value = found ? entry : p.default_value;
            normalized = found && p.normalized; // 82BB4908..491C passes 0 through 4AF8
            break;
        }
        case ParameterSourceKind::LastAnimation: {
            if (!beginning) continue;
            const auto attribute = service.last_attribute(p.last_attribute);
            if (attribute) {
                if (attribute->kind != 0 && attribute->kind != 2) continue; // non-scalar suppresses the default too
                if (!attribute->payload[0]) throw std::runtime_error("Last animation scalar payload is uninitialized");
                value = std::bit_cast<float>(*attribute->payload[0]);
            } else {
                value = p.default_value;
            }
            name = p.rename.value_or(p.last_attribute);
            break;
        }
        }
        if (value) service.set_attribute({name, *value, normalized, -1});
    }
}
} // namespace

MotionAnimation::MotionAnimation(TreeFactory factory) : factory_(std::move(factory)) {}

void MotionAnimation::set_hierarchy(std::span<const std::string> names, std::span<const std::int32_t> mirror_indices) {
    if (names.size() != mirror_indices.size()) throw std::runtime_error("Animation hierarchy mirror count differs from bone count");
    auto mirror = std::make_shared<AttributeMirror>();
    for (std::size_t i = 0; i < names.size(); ++i) {
        const auto index = mirror_indices[i];
        if (index < -1) throw std::runtime_error("Invalid negative mirrored bone index");
        if (index >= static_cast<std::int32_t>(names.size())) throw std::runtime_error("Invalid mirrored bone index");
        const auto& target = index == -1 ? names[i] : names[static_cast<std::size_t>(index)];
        mirror->pairs.emplace_back(encode_name(names[i]), encode_name(target));
    }
    mirror_ = std::move(mirror);
}

void MotionAnimation::set_construction_value(const AttributeName& name, const AttributeName& value) {
    for (auto& entry : construction_values)
        if (entry.first == name) {
            entry.second = value;
            return;
        }
    construction_values.emplace_back(name, value);
}

std::optional<AnimationAttribute> MotionAnimation::last_attribute(const AttributeName& name) const {
    for (const auto& a : tree_attributes_)
        if (a.name == name) return a;
    return std::nullopt;
}

PlaybackTree MotionAnimation::add_bind_pose(PlaybackTree motion, std::optional<std::string> posture_pose) {
    if (!skater_animation_flags) throw std::runtime_error("Animation construction requires actual SkaterAnim flags");
    const std::uint32_t flags = *skater_animation_flags;
    BindPose bind;
    if (flags & 0x40000000u) bind.mirror_modes.push_back(2);
    if (flags & 0x00400000u) bind.mirror_modes.push_back((flags & 0x00200000u) == 0 ? 2u : 1u);
    skater_animation_flags = flags & ~0x00600000u;
    if (!bind.mirror_modes.empty() && mirror_->pairs.empty())
        throw std::runtime_error("Mirrored animation requires the stock bone hierarchy");
    bind.motion = TreeBox(std::move(motion));
    bind.posture = std::move(posture_pose);
    bind.board_backwards = (flags & 0x80000000u) != 0;
    bind.attribute_mirror = mirror_;
    return PlaybackTree{std::move(bind)};
}

std::optional<std::string> PendingPosture::selected_pose() const {
    if (!pending) return std::nullopt;
    switch (profile) {
    case 1: return "POSTURE_STIFF_POSE";
    case 2: return "POSTURE_SLOUCH_POSE";
    case 3: return "POSTURE_BUFF_POSE";
    default: return std::nullopt;
    }
}

bool MotionAnimation::play(const PlaybackRequest& request) {
    if (play_observer) play_observer(request);
    if (request.transition.kind < 1 || request.transition.kind > 4) return false;
    // VERIFIED (TU3 listing): service Play 82D18488 calls GetAnimTree (vtable+72);
    // 82B980A0 -> 82D19648 returns null when tree lookup 82D1B5B8 finds the name
    // in no bank. On null, Play only re-runs the list resets 82D17498 (+14160) /
    // 82D16E90 (+13960) and returns 0: the current tree is replaced only on the
    // non-null path, and AddBindPose / the posture latch are not reached. Those
    // two list resets are not represented by this owner (identity not
    // established here). Deliberate TU3-over-reference choice: the Rust
    // reference's play() propagates an error instead.
    std::optional<PlaybackTree> found;
    try {
        found = factory_(request.animation, construction_values);
    } catch (const MissingAnimation&) {
        return false;
    }
    PlaybackTree motion = std::move(*found);
    if (request.transition.kind == 1) current_.reset();
    // SkaterAnim::GetAnimTree 82B980A0 calls AddBindPose 82B98118 before Play/Blend
    // set time/speed and before transition initialisation. The posture latch wraps
    // the motion first (82B984C8) and is cleared only after it applies.
    std::optional<std::string> posture_pose;
    if (posture_bank_valid) {
        posture_pose = posture.selected_pose();
        if (posture_pose) posture.pending = false;
    }
    auto tree = add_bind_pose(std::move(motion), std::move(posture_pose));
    tree.set_speed(request.speed);
    auto prior = std::move(current_);
    current_.reset();
    // 82D186F8's no-current branch calls Play with start 0.
    if (request.start_time > 0.f && (request.transition.kind == 1 || prior)) tree.set_time(request.start_time);
    const bool pool = transition_nodes == TransitionNodes::Tu3Pool;
    std::vector<PlaybackTransition*> nodes;
    if (prior) collect_transitions(*prior, nodes);
    if (prior && pool) {
        // 82D18780..87CC, before the new node is allocated: a blend (82D18AB8 / 82D18AF8, kinds 2 / 3) with all
        // 3 blend nodes alive collapses the oldest blend; then 3 alive nodes of any kind (capacity 4 - 1)
        // collapse the oldest node. The collapsed transition jumps to its target. (Unbounded: no pool.)
        std::size_t blends = 0;
        for (const auto* t : nodes) blends += t->settings.kind != 4 ? 1u : 0u;
        if (request.transition.kind != 4 && blends == 3) {
            collapse_transition(*prior, oldest_transition(nodes, true)->serial);
            nodes.clear();
            collect_transitions(*prior, nodes);
        }
        if (nodes.size() == 3) {
            collapse_transition(*prior, oldest_transition(nodes, false)->serial);
            nodes.clear();
            collect_transitions(*prior, nodes);
        }
    }
    const auto make_node = [&](PlaybackTree from, PlaybackTree to) {
        PlaybackTransition node(std::move(from), std::move(to), request.transition);
        node.serial = ++next_serial_;
        return PlaybackTree{std::move(node)};
    };
    // transitionUnder: a running transition's target becomes the source of the new node. TU3 (82D188AC /
    // 82D18954) takes the NEWEST node; the Rust reference (Unbounded) the root transition. `nodes` is non-empty
    // exactly when the root is a transition.
    PlaybackTransition* under = nullptr;
    if (request.transition.under != 0 && !nodes.empty()) {
        if (pool) {
            under = nodes.front();
            for (auto* t : nodes)
                if (t->serial > under->serial) under = t;
        } else {
            under = std::get_if<PlaybackTransition>(&prior->node);
        }
    }
    if (!prior) {
        current_ = std::move(tree);
    } else if (under) {
        PlaybackTree old_to = std::move(*under->to);
        *under->to = make_node(std::move(old_to), std::move(tree));
        current_ = std::move(prior);
    } else {
        current_ = make_node(std::move(*prior), std::move(tree));
    }
    current_name_ = request.animation;
    return true;
}

PlaybackTree MotionAnimation::channel_tree(const std::string& animation, const ChannelSettings& settings) {
    // Channel construction bypasses the posture service (82D1CC20/82D1D0F0).
    auto motion = factory_(animation, construction_values);
    motion.set_speed(settings.speed);
    auto tree = add_bind_pose(std::move(motion), std::nullopt);
    if (settings.mirrored) std::get<BindPose>(tree.node).mirror_modes.push_back(2);
    return tree;
}

bool MotionAnimation::new_channel(const std::string& name, const std::string& animation, const ChannelSettings& settings) {
    if (channels.has(name)) return false;
    channels.insert(name, channel_tree(animation, settings), settings);
    return true;
}

bool MotionAnimation::transition_channel(const std::string& name, const std::string& animation, const ChannelSettings& settings,
                                         const TransitionSettings& transition, bool resurrect, bool create_missing) {
    if (!channels.has(name)) return create_missing && new_channel(name, animation, settings);
    if (!channels.can_transition(name, resurrect)) return false;
    channels.transition(name, channel_tree(animation, settings), settings, transition, resurrect);
    return true;
}

void MotionAnimation::advance(float dt, float phase) {
    channels.retire();
    if (current_) current_ = prune(std::move(*current_));
    property_ = AdvanceResult{};
    if (current_) current_->advance(dt, phase, property_);
    channels.advance(dt, phase);
}

void MotionAnimation::apply_parameters() {
    const auto attributes = settable_.entries();
    if (current_) prepare_selection_spaces(*current_, attributes);
    // Channel::SetAttributes 82B96B20 reaches the child even before fade-in is visible.
    for (auto& c : channels.list()) prepare_selection_spaces(c.tree, attributes);
    if (current_) current_->set_attributes(attributes);
    channels.set_attributes(attributes);
    settable_.clear();
}

std::vector<PoseCommand> MotionAnimation::evaluate_pose(const Evaluation& parameters) {
    if (!current_) throw std::runtime_error("MotionGraph has not selected an animation");
    std::vector<PoseCommand> output;
    current_->evaluate(parameters, true, output);
    channels.evaluate(parameters, output);
    return output;
}

void MotionAnimation::refresh_tree_attributes() {
    tree_attributes_ = channels.attributes(current_ ? current_->attributes(15) : std::vector<AnimationAttribute>{}, 15);
}

// ---- channels ----
namespace {
float unit(float value) {
    const float low = -value >= 0.f ? 0.f : value;
    return 1.f - low >= 0.f ? low : 1.f;
}
} // namespace

ChannelPlayback::ChannelPlayback(const ChannelSettings& s) : settings(s) {
    flags_ = (std::uint32_t(s.keep_alive) << 28) | (std::uint32_t(s.hold_during_blend_in) << 31) |
             (std::uint32_t(s.hold_during_blend_out) << 30) | (std::uint32_t(s.blend_out > 0.f) << 27) |
             (std::uint32_t(s.use_attributes) << 25);
}
bool ChannelPlayback::expired() const {
    if (flags_ & 0x08000000u) return blend_out_elapsed_ >= settings.blend_out;
    return (flags_ & 0x10000000u) == 0 && (flags_ & 0x04000000u) != 0;
}
void ChannelPlayback::end() {
    if (blend_out_elapsed_ == 0.f) flags_ |= 0x28000000u;
}
void ChannelPlayback::end_with(float seconds, bool from_last_frame) {
    if (blend_out_elapsed_ != 0.f) return;
    settings.blend_out = seconds;
    settings.hold_during_blend_out = from_last_frame;
    flags_ = (flags_ & ~0x40000000u) | (std::uint32_t(from_last_frame) << 30) | 0x28000000u;
}
void ChannelPlayback::transition(const ChannelSettings& s, bool resurrect) {
    if (blend_out_elapsed_ > 0.f && resurrect) {
        resurrection_duration_ = s.blend_in;
        resurrection_elapsed_ = unit(1.f - blend_out_elapsed_ / settings.blend_out) * s.blend_in;
    }
    blend_out_elapsed_ = 0.f;
    settings.keep_alive = s.keep_alive;
    settings.blend_out = s.blend_out;
    settings.hold_during_blend_out = s.hold_during_blend_out;
    settings.use_attributes = s.use_attributes;
    flags_ = (flags_ & ~0x7a000000u) | (std::uint32_t(s.keep_alive) << 28) | (std::uint32_t(s.hold_during_blend_out) << 30) |
             (std::uint32_t(s.blend_out > 0.f) << 27) | (std::uint32_t(s.use_attributes) << 25);
}
bool ChannelPlayback::advance(float dt, float length, float time) {
    float fade_in = 1.f;
    if (settings.blend_in > 0.f && blend_in_elapsed_ < settings.blend_in) {
        fade_in = unit(blend_in_elapsed_ / settings.blend_in);
        blend_in_elapsed_ += dt;
    }
    float remaining = length - time;
    remaining = remaining >= 0.f ? remaining : 0.f;
    const bool hold_end = (flags_ & 0x40000000u) != 0;
    const bool ended = (flags_ & 0x04000000u) != 0;
    const bool fade_automatically = hold_end ? ended : remaining < settings.blend_out;
    float fade_out = 1.f;
    if (settings.blend_out > 0.f && ((flags_ & 0x20000000u) != 0 || ((flags_ & 0x10000000u) == 0 && fade_automatically))) {
        fade_out = unit(1.f - blend_out_elapsed_ / settings.blend_out);
        blend_out_elapsed_ += dt;
    }
    float resurrection = 1.f;
    if (resurrection_duration_ > 0.f && resurrection_elapsed_ < resurrection_duration_) {
        resurrection = unit(resurrection_elapsed_ / resurrection_duration_);
        resurrection_elapsed_ += dt;
    }
    float fade = fade_in - fade_out >= 0.f ? fade_out : fade_in;
    fade = fade - resurrection >= 0.f ? resurrection : fade;
    weight = unit(fade * influence);
    return !((flags_ & 0x80000000u) != 0 && blend_in_elapsed_ < settings.blend_in) && !(hold_end && blend_out_elapsed_ > 0.f);
}
void ChannelPlayback::did_advance(const AdvanceResult& property) {
    flags_ = (flags_ & ~0x04000000u) | (std::uint32_t(property.crossed_end) << 26);
}
std::vector<AnimationAttribute> ChannelPlayback::merge_attributes(std::vector<AnimationAttribute> base,
                                                                 std::span<const AnimationAttribute> channel) const {
    if (!settings.use_attributes) return base;
    // 82B966D0: ordered union, channel wins equal names without scaling.
    std::vector<AnimationAttribute> output;
    std::size_t b = 0, c = 0;
    while (b < base.size() && c < channel.size()) {
        if (base[b].name < channel[c].name) output.push_back(base[b++]);
        else if (channel[c].name < base[b].name) output.push_back(channel[c++]);
        else {
            output.push_back(channel[c++]);
            ++b;
        }
    }
    output.insert(output.end(), base.begin() + static_cast<std::ptrdiff_t>(b), base.end());
    output.insert(output.end(), channel.begin() + static_cast<std::ptrdiff_t>(c), channel.end());
    return output;
}

MotionChannels::Channel* MotionChannels::find(std::string_view name) {
    const auto key = intent_key(name);
    for (auto& c : channels_)
        if (intent_key(c.name) == key) return &c;
    return nullptr;
}
const MotionChannels::Channel* MotionChannels::find(std::string_view name) const {
    return const_cast<MotionChannels*>(this)->find(name);
}
bool MotionChannels::has(std::string_view name) const { return find(name) != nullptr; }
float MotionChannels::remaining(std::string_view name) const {
    const auto* c = find(name);
    if (!c) return 0.f;
    const float value = c->tree.length() - c->tree.time();
    return value >= 0.f ? value : 0.f;
}
float MotionChannels::elapsed(std::string_view name) const {
    const auto* c = find(name);
    if (!c) return 0.f;
    const float time = c->tree.time();
    const float lower = -time >= 0.f ? 0.f : time;
    const float length = c->tree.length();
    return length - lower >= 0.f ? lower : length;
}
bool MotionChannels::in_transition(std::string_view name) const {
    const auto* c = find(name);
    return c && std::holds_alternative<PlaybackTransition>(c->tree.node);
}
void MotionChannels::insert(std::string name, PlaybackTree tree, const ChannelSettings& settings) {
    // 82D1CF70..D018: greater priority lies above lesser; a new equal priority above older ones.
    std::size_t position = 0;
    while (position < channels_.size() && channels_[position].playback.settings.priority <= settings.priority) ++position;
    channels_.insert(channels_.begin() + static_cast<std::ptrdiff_t>(position), Channel{std::move(name), std::move(tree), ChannelPlayback(settings)});
}
void MotionChannels::end(std::string_view name) {
    if (auto* c = find(name)) c->playback.end();
}
void MotionChannels::end_with(std::string_view name, float seconds, bool from_last_frame) {
    if (auto* c = find(name)) c->playback.end_with(seconds, from_last_frame);
}
bool MotionChannels::influence(std::string_view name, float value) {
    auto* c = find(name);
    if (!c) return false;
    c->playback.influence = value;
    return true;
}
bool MotionChannels::can_transition(std::string_view name, bool resurrect) {
    const auto* c = find(name);
    return c && c->playback.can_transition(resurrect);
}
void MotionChannels::transition(std::string_view name, PlaybackTree tree, const ChannelSettings& settings,
                                const TransitionSettings& transition, bool resurrect) {
    auto* c = find(name);
    if (!c) return;
    // CompleteTransition 82D1DBC0 keeps the prior target when a transition is requested mid-transition.
    PlaybackTree old = std::holds_alternative<PlaybackTransition>(c->tree.node) ? std::move(*std::get<PlaybackTransition>(c->tree.node).to)
                                                                                 : std::move(c->tree);
    c->tree = PlaybackTree{PlaybackTransition(std::move(old), std::move(tree), transition)};
    c->playback.transition(settings, resurrect);
}
void MotionChannels::retire() {
    // 82B96F88: complete channel transitions, remove expired channels, then advance.
    for (auto& c : channels_)
        if (auto* t = std::get_if<PlaybackTransition>(&c.tree.node); t && t->complete()) {
            PlaybackTree target = *t->to;
            c.tree = std::move(target);
        }
    std::erase_if(channels_, [](const Channel& c) { return c.playback.expired(); });
}
void MotionChannels::advance(float dt, float phase) {
    for (auto& c : channels_)
        if (c.playback.advance(dt, c.tree.length(), c.tree.time())) {
            AdvanceResult property;
            c.tree.advance(dt, phase, property);
            c.playback.did_advance(property);
        }
}
void MotionChannels::set_attributes(std::span<const SettableAttribute> attributes) {
    // 82B96B50..64 forwards parameters unconditionally; weight gates pose evaluation only.
    for (auto& c : channels_) c.tree.set_attributes(attributes);
}
std::vector<AnimationAttribute> MotionChannels::attributes(std::vector<AnimationAttribute> base, std::uint32_t mask) const {
    for (const auto& c : channels_)
        if (c.playback.settings.use_attributes) base = c.playback.merge_attributes(std::move(base), c.tree.attributes(mask));
    return base;
}
bool MotionChannels::query_attribute(const AttributeName& name, std::uint32_t mask, AnimationAttribute& output) const {
    for (auto it = channels_.rbegin(); it != channels_.rend(); ++it)
        if (it->tree.query_attribute(name, mask, output)) return true;
    return false;
}
void MotionChannels::evaluate(const Evaluation& parameters, std::vector<PoseCommand>& output) {
    for (auto& c : channels_) {
        const bool enabled = c.playback.weight > 0.f;
        if (c.tree.evaluate(parameters, enabled, output) && enabled)
            output.push_back({.kind = PoseCommand::Kind::ChannelBlend, .weight = c.playback.weight, .flag = false});
    }
}

void MotionAnimation::jump_into(const AttributeName& name) {
    apply_parameters();
    if (!current_) throw std::runtime_error("JumpInto requires a current animation tree");
    auto attribute = MotionGraphAttribute{name, 0.f}.to_animation();
    if (current_->query_attribute(name, 31, attribute)) current_->set_time(attribute.begin_time);
}

void MotionAnimation::synchronize_air_time(float fraction) {
    if (current_) current_->set_time(current_->length() * fraction);
}

bool MotionAnimation::in_transition() const { return current_ && has_transition(*current_); }

void PlayAnimationInstance::begin(const PlayAnimation& op, PlaybackContext& context, MotionAnimation& service) {
    first_update_ = true;
    refresh_parameters(op.parameters, true, service);
    service.set_construction_value(encode_name("ProSkater"), context.pro_skater);
    // The graph override is consumed/reset before variant choice or play.
    auto override_settings = context.transition_override;
    context.transition_override.reset();
    const TransitionSettings transition = override_settings && override_settings->kind != 0 ? *override_settings : op.transition;
    const std::string* animation = &op.animation;
    if (op.switch_animation) {
        if (!context.is_switch) throw std::runtime_error("PlayAnimation needs skater switch state");
        if (*context.is_switch) animation = &*op.switch_animation;
    }
    if (op.mirror_animation) {
        if (!context.is_mirrored) throw std::runtime_error("PlayAnimation needs skater mirror state");
        if (*context.is_mirrored) animation = &*op.mirror_animation;
    }
    if (op.no_board_animation) {
        if (!context.board_available) throw std::runtime_error("PlayAnimation needs PhysOut board availability");
        if (!*context.board_available) animation = &*op.no_board_animation;
    }
    service.set_posture_enabled(op.apply_posture);
    float speed = op.playback_speed;
    if (context.host_play_rate) speed *= context.host_play_rate(*animation, context); // ==== Realistic Mod ==== (1: TU3)
    const bool played = transition.kind >= 1 && transition.kind <= 4 &&
                        service.play({*animation, speed, 0.f, transition});
    if (!played) {
        // Native Begin 82BB5630..5660 fallback; not a cover for missing tree implementations.
        TransitionSettings keep = op.transition;
        keep.kind = 1;
        service.play({"KeepDefaultAnim", 1.f, 0.f, keep});
    }
}

void PlayAnimationInstance::update(const PlayAnimation& op, MotionAnimation& service) {
    if (!first_update_) refresh_parameters(op.parameters, false, service);
    first_update_ = false;
}

// ---- MotionHost owner state (skate-game graph_host/motion_animation.rs) ----
std::optional<float> IntentMap::insert(std::string_view name, float value) {
    auto [it, inserted] = values_.try_emplace(intent_key(name), value);
    if (inserted) return std::nullopt;
    const float previous = it->second;
    it->second = value;
    return previous;
}
std::optional<float> IntentMap::get(std::string_view name) const {
    const auto it = values_.find(intent_key(name));
    return it == values_.end() ? std::nullopt : std::optional<float>(it->second);
}
std::optional<float> IntentMap::remove(std::string_view name) {
    const auto it = values_.find(intent_key(name));
    if (it == values_.end()) return std::nullopt;
    const float previous = it->second;
    values_.erase(it);
    return previous;
}
IntentMap IntentMap::from_keys(std::map<Key, float> values) {
    IntentMap map;
    map.values_ = std::move(values);
    return map;
}

float grab_type_value(GrabType type) {
    switch (type) {
    case GrabType::Fs: return 1.f;
    case GrabType::Bs: return 2.f;
    case GrabType::Nose: return 3.f;
    case GrabType::Tail: return 4.f;
    }
    throw std::logic_error("invalid GrabType");
}

void MotionAnimation::reset_from_stock() {
    current_.reset();
    current_name_.reset();
    channels.reset();
    grab_type.reset();
    motion_intents.clear();
    filtered_intents.clear();
    motion_attributes.clear();
    tree_attributes_.clear();
    settable_.clear();
    // 82B98050 preserves local-player and board-present flags, and saved 15200.
    if (skater_animation_flags) *skater_animation_flags &= 0x0ff7ffffu;
    relative_stance = 0;
    reset_action_intents = true;
    property_ = AdvanceResult{false, -1.f, -1.f};
}

void MotionAnimation::reset_to_given_stance() {
    if (!skater_animation_flags) throw std::runtime_error("Stance reset requires SkaterAnim flags");
    // skate-core player/offboard/reset_animation.rs given_stance (82B97308 -> 82B972A8):
    // the original stance enum comparison, not an XOR of two booleans.
    std::uint32_t& flags = *skater_animation_flags;
    bool mirrored = relative_stance != 0;
    if ((natural_stance != 1 || requested_stance != 0) && (natural_stance != 0 || requested_stance != 1)) {
        flags |= 0xc0000000u;
        mirrored = natural_stance != 0;
    } else {
        flags &= 0x3fffffffu;
        mirrored = natural_stance != 1;
    }
    requested_stance = 0;
    relative_stance = mirrored ? 1u : 0u;
}

float MotionAnimation::current_time() const {
    if (!current_) throw std::runtime_error("No current animation tree");
    return current_->time();
}

float MotionAnimation::current_length() const {
    if (!current_) throw std::runtime_error("No current animation tree");
    return current_->length();
}

void MotionAnimation::attach(std::string_view intent, const AttributeName& attribute, bool set) {
    if (const auto value = motion_intent(intent)) {
        motion_attributes.push_back({attribute, *value});
        if (set) set_attribute({attribute, *value, false, -1});
    }
}

void MotionAnimation::set_grab_type(GrabType type) {
    grab_type = type;
    emit_packet(encode_name("GrabType"), grab_type_value(type));
}

bool MotionAnimation::query_current_attribute(const AttributeName& name, std::uint32_t mask, AnimationAttribute& output) const {
    if (!current_) throw std::runtime_error("GrindControlFade requires a current animation tree");
    return current_->query_attribute(name, mask, output);
}

std::array<std::uint32_t, 6> intent_key(std::string_view text) {
    const auto first = encode_name(text).words;
    std::uint32_t tail = 0;
    if (text.size() > 30 && text.substr(0, 30).find('\0') == std::string_view::npos) tail = encode_name(text.substr(30)).words[0];
    return {first[0], first[1], first[2], first[3], first[4], tail};
}

} // namespace skate3::anim
