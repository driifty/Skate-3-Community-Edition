#include "skate3/anim/blend_pose.hpp"
#include "skate3/anim/pose_evaluator.hpp"
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <type_traits>

// Port of the TU3 blend-pose path; see blend_pose.hpp and research/HAND_ANIMATION.md.
namespace skate3::anim {
namespace {

template <class... F>
struct Overload : F... {
    using F::operator()...;
};
template <class... F>
Overload(F...) -> Overload<F...>;

// fctidz: round toward zero to 64 bits (NaN / overflow saturate), low word kept.
std::uint32_t fctidz_low_word(float value) {
    std::int64_t whole;
    if (std::isnan(value) || value <= -9223372036854775808.f) whole = std::numeric_limits<std::int64_t>::min();
    else if (value >= 9223372036854775808.f) whole = std::numeric_limits<std::int64_t>::max();
    else whole = static_cast<std::int64_t>(value);
    return static_cast<std::uint32_t>(static_cast<std::uint64_t>(whole));
}

constexpr float kWeightScale = std::bit_cast<float>(0x497FFFF0u);  // 1048575, 822F861C
constexpr float kWeightStep = std::bit_cast<float>(0x35800008u);   // 1/1048575, 822F8900
constexpr float kKeyTimeStep = std::bit_cast<float>(0x39000400u);  // 1/8191, 822F8620

// Clip::EvalBlendPose 82D26010. GetTime (vtable +0x18, 827B8B90) is the clamped
// clip time and GetLength (+0x14, 8282A310) the clip length, ClipClock's
// sample_time() and length.
void clip_blend_pose(const ClipNode& node, BlendPoseBuffer& buffer, const BlendPoseSource& source) {
    const float time = node.clip.clock.sample_time();
    const float length = node.clip.clock.length;
    std::array<bool, BlendPoseBuffer::kStreams> written{};
    for (const auto& track : source.blend_pose_tracks(node.name)) {
        const int stream = buffer.create_stream(track.name, track.mirror);
        if (stream < 0) continue;
        const auto s = static_cast<std::size_t>(stream);
        for (std::size_t i = 0; i < track.keys.size(); ++i) {
            const float key = static_cast<float>(track.keys[i].time) * kKeyTimeStep; // fmuls 82D2610C
            if (length * key < time) continue;                                        // fmuls / fcmpu 82D26114..1C
            if (i == 0) {
                buffer.push_pose(s, track.keys[0].pose);
            } else {
                buffer.push_pose(s, track.keys[i - 1].pose);
                buffer.push_pose(s, track.keys[i].pose);
                // 82D26204..62E8: w = 1 - (L k_i - t) / (L k_i - L k_{i-1}).
                const float previous = length * (static_cast<float>(track.keys[i - 1].time) * kKeyTimeStep);
                const float next = length * (static_cast<float>(track.keys[i].time) * kKeyTimeStep);
                buffer.push_weight(s, 1.f - (next - time) / (next - previous));
                buffer.push_blend(s, 2);
            }
            if (s < written.size()) written[s] = true;
            break;
        }
    }
    // 82D26390..: a stream slot this clip did not write receives pose 0.
    for (std::size_t s = 0; s < written.size(); ++s)
        if (!written[s]) buffer.push_pose(s, 0);
}

// PhaseBlend 82D24F38 (constants 820D06C0 0.3, 821161AC 0.7, 822F8FF4, 82257308 4,
// 82099250 8, 8209975C 0.5): the end-shaped value only selects the children; the
// emitted blend uses the rescaled t; the right child and the blend need weight > 0.
void phase_blend_pose(const PhaseBlend& node, BlendPoseBuffer& buffer, const BlendPoseSource& source) {
    const float weight = node.weight;
    const float lower = 0.3f - weight >= 0.f ? 0.3f : weight;
    const float clamped = 0.7f - lower >= 0.f ? lower : 0.7f;
    const float t = (clamped - 0.3f) * std::bit_cast<float>(0x40200001u);
    const float square = t * t;
    float gate = weight;
    if (!(t > 0.5f)) {
        if (node.left == node.order.front()) gate = std::fma(-t, 4.f, 4.f) * square;
    } else if (node.right == node.order.back()) {
        const float four = t * 4.f;
        gate = std::fma(8.f - four, square, -four) + 1.f;
    }
    if (gate >= 1.f) {
        eval_blend_pose(node.children[node.right], buffer, source);
        return;
    }
    eval_blend_pose(node.children[node.left], buffer, source);
    if (weight > 0.f) {
        eval_blend_pose(node.children[node.right], buffer, source);
        buffer.blend_streams(t);
    }
}

// BlendSpace 82D23FB8: the current simplex' children, one weight word per child
// on all three streams (82D16B28), then an N-key blend on all three.
void blend_space_pose(const BlendSpace& node, BlendPoseBuffer& buffer, const BlendPoseSource& source) {
    const auto& children = node.simplexes[node.current].children;
    for (const auto child : children) eval_blend_pose(node.children[child], buffer, source);
    for (std::size_t k = 0; k < children.size(); ++k) buffer.push_weight_all(node.weights[k]);
    for (std::size_t s = 0; s < BlendPoseBuffer::kStreams; ++s) buffer.push_blend(s, static_cast<int>(children.size()));
}

// Transitions: kind 4 Sequence 82B95D40 (the child Eval selects); kind 3
// ChannelBlend 82D26928 (base, then the channel and a blend above weight 0);
// otherwise TransitionBlend 82B96300 (GetBlend >= 1: target only).
void transition_pose(const PlaybackTransition& node, BlendPoseBuffer& buffer, const BlendPoseSource& source) {
    if (node.settings.kind == 4) {
        eval_blend_pose(node.sequence_complete ? *node.to : *node.from, buffer, source);
        return;
    }
    const float w = node.weight();
    if (node.settings.kind != 3 && w >= 1.f) {
        eval_blend_pose(*node.to, buffer, source);
        return;
    }
    eval_blend_pose(*node.from, buffer, source);
    if (w > 0.f) {
        eval_blend_pose(*node.to, buffer, source);
        buffer.blend_streams(w);
    }
}

} // namespace

BlendPoseName blend_pose_name(std::string_view text) {
    static constexpr std::string_view alphabet = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ_";
    if (text.size() > 36) throw std::invalid_argument("FastString36 name longer than 36 characters");
    BlendPoseName words{};
    for (std::size_t i = 0; i < text.size(); ++i) {
        char c = text[i];
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        const auto digit = alphabet.find(c);
        if (digit == std::string_view::npos) throw std::invalid_argument("Character outside the FastString alphabet");
        std::uint32_t scale = 1;
        for (std::size_t k = i % 6; k < 5; ++k) scale *= 38;
        words[i / 6] += static_cast<std::uint32_t>(digit + 1) * scale;
    }
    return words;
}

void BlendPoseBuffer::reset() {
    for (auto& c : commands_) c.clear();
    count_ = 0;
    mirrored_ = false;
}

int BlendPoseBuffer::create_stream(const BlendPoseName& name, const BlendPoseName& mirror) {
    for (std::size_t i = 0; i < count_; ++i)
        if (names_[i] == name) return static_cast<int>(i);
    if (count_ >= kStreams) return -1; // "BlendPoseBuffer max parts reached"
    const std::size_t index = count_++;
    names_[index] = name;
    if (name == mirror) {
        remap_[index] = static_cast<int>(index);
        return static_cast<int>(index);
    }
    // TU3 writes the partner past its three-entry arrays here; no stock clip
    // reaches it (the FACE stream, the only unpaired one, is always authored last).
    if (count_ >= kStreams) throw std::runtime_error("BlendPoseBuffer partner beyond the third stream");
    remap_[index] = static_cast<int>(count_);
    remap_[count_] = static_cast<int>(index);
    names_[count_++] = mirror;
    return static_cast<int>(index);
}

int BlendPoseBuffer::stream_index(const BlendPoseName& name) const {
    for (std::size_t i = 0; i < count_; ++i)
        if (names_[i] == name) return mirrored_ ? remap_[i] : static_cast<int>(i);
    return -1;
}

void BlendPoseBuffer::push_pose(std::size_t stream, std::uint32_t pose) {
    // extlwi 25,23 then rlwinm 0,9,1 / or: the id's low nine bits at 23..31 over
    // a zero word (ids above 127 would reach the tag; stock ids stay below 62).
    commands_.at(stream).push_back(pose << 23);
}

void BlendPoseBuffer::push_weight(std::size_t stream, float weight) {
    commands_.at(stream).push_back(0x4000'0000u | fctidz_low_word(weight * kWeightScale));
}

void BlendPoseBuffer::push_blend(std::size_t stream, int keys) {
    auto& c = commands_.at(stream);
    const int last = static_cast<int>(c.size()) - 1;
    // 82D16C7C..CD0: from word last-keys backwards, `keys` words equal to it and
    // tagged pose (TU3's own window: for two keys it ends one word before the
    // second pose). All equal: drop 2 words (two keys) or 2 keys - 1.
    bool same = false;
    if (last - keys >= keys) {
        same = true;
        const std::uint32_t first = c[static_cast<std::size_t>(last - keys)];
        for (int k = 0; k < keys && same; ++k) {
            const std::uint32_t word = c[static_cast<std::size_t>(last - keys - k)];
            same = word == first && (word & 0xC000'0000u) == 0;
        }
    }
    if (same) {
        const int drop = keys == 2 ? 2 : 2 * keys - 1;
        c.resize(static_cast<std::size_t>(last - drop + 1));
        return;
    }
    c.push_back(0x8000'0000u | (static_cast<std::uint32_t>(keys) << 20));
}

void BlendPoseBuffer::blend_streams(float weight) {
    for (std::size_t s = 0; s < count_; ++s) {
        if (commands_[s].empty()) continue; // 82D21E70: last index + 1 > 0
        push_weight(s, weight);
        push_blend(s, 2);
    }
}

void BlendPoseBuffer::push_weight_all(float weight) {
    for (std::size_t s = 0; s < kStreams; ++s) push_weight(s, weight);
}

void eval_blend_pose(const PlaybackTree& tree, BlendPoseBuffer& buffer, const BlendPoseSource& source) {
    std::visit(Overload{[&](const ClipNode& c) { clip_blend_pose(c, buffer, source); },
                        [&](const PhaseBlend& p) { phase_blend_pose(p, buffer, source); },
                        [&](const BlendSpace& b) { blend_space_pose(b, buffer, source); },
                        [&](const SelectionSpace& s) {
                            if (const auto* current = s.current()) eval_blend_pose(*current, buffer, source);
                        },
                        [&](const PlaybackTransition& t) { transition_pose(t, buffer, source); },
                        [&](const BindPose& b) {
                            // AddSQT 82533738 follows the motion operand; Pose adds nothing.
                            eval_blend_pose(*b.motion, buffer, source);
                            if (!b.mirror_modes.empty()) buffer.set_mirrored(); // Mirror 825475E8..EC
                        }},
               tree.node);
}

void eval_blend_pose(const MotionAnimation& animation, BlendPoseBuffer& buffer, const BlendPoseSource& source) {
    const PlaybackTree* current = animation.current();
    if (!current) return;
    eval_blend_pose(*current, buffer, source);
    for (const auto& channel : animation.channels.list()) {
        if (!(channel.playback.weight > 0.f)) continue; // ChannelBlend 82D26938: coefficient above 0
        eval_blend_pose(channel.tree, buffer, source);
        buffer.blend_streams(channel.playback.weight);
    }
}

std::optional<HandStreamResult> set_up_hand_stream(const BlendPoseBuffer& buffer, const BlendPoseName& name,
                                                   std::span<const Pose> fixed, const Pose& rig_tpose,
                                                   std::uint32_t pose_limit) {
    std::vector<Pose> stack;
    HandStreamResult result;
    const int stream = buffer.stream_index(name);
    if (stream >= 0) {
        std::array<float, 10> weights{}; // the 40-byte weight array at sp+0x80
        std::size_t pending = 0, depth = 0;
        std::uint32_t poses = 0;
        bool stop = false;
        for (const std::uint32_t word : buffer.commands(static_cast<std::size_t>(stream))) {
            if (stop) break;
            const std::uint32_t tag = word >> 30;
            if (tag == 0) {
                const std::uint32_t id = (word >> 23) & 0x7Fu; // rlwinm 9,25,31 at 82592E28
                if (id >= fixed.size()) return std::nullopt; // SetSQTById 828C8D10 error latch
                stack.push_back(fixed[id]);
                ++poses;
                ++depth;
                ++result.poses;
            } else if (tag == 1) {
                if (pending >= weights.size()) return std::nullopt;
                weights[pending++] = static_cast<float>(word & 0xFFFFFu) * kWeightStep; // 82592DFC..E20
            } else {
                // 82592D9C..DF8: a single weight over at least two poses is Blend;
                // more weights are NBlend over that many poses.
                if (depth > 1 && pending == 1) {
                    if (stack.size() < 2) return std::nullopt;
                    PoseCommand blend{.kind = PoseCommand::Kind::Blend, .weight = weights[0]};
                    blend = deferred_command_inputs(blend); // 828CB0D8..B110 encode, 828D66B4.. decode
                    Pose second = std::move(stack.back());
                    stack.pop_back();
                    Pose& first = stack.back();
                    for (std::size_t b = 0; b < first.size(); ++b) first[b] = blend_sample(first[b], second[b], blend.weight);
                    --depth;
                } else if (pending > 1) {
                    if (stack.size() < pending) return std::nullopt;
                    const std::size_t start = stack.size() - pending;
                    Pose blended = weighted(std::span<const Pose>(stack).subspan(start), std::span<const float>(weights.data(), pending));
                    stack.resize(start);
                    stack.push_back(std::move(blended));
                    depth = depth - pending + 1;
                }
                pending = 0;
                if (poses > pose_limit && depth < 2) stop = true;
            }
        }
    }
    // 82592EB0..2F0C: rig_TPose, added under the stream's result when it pushed a pose.
    if (result.poses != 0) {
        if (stack.empty()) return std::nullopt;
        Pose& motion = stack.back();
        if (motion.size() != rig_tpose.size()) throw std::runtime_error("Hand pose and rig_TPose bone counts differ");
        for (std::size_t b = 0; b < motion.size(); ++b) motion[b] = add(motion[b], rig_tpose[b], true);
        result.pose = std::move(motion);
    } else {
        result.pose = rig_tpose;
    }
    return result;
}

} // namespace skate3::anim
