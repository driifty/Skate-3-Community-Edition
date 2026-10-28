#pragma once
// TU3 hand / face blend poses (research/HAND_ANIMATION.md).
//
// RECOVERED from the TU3 listing / symbol database (addresses are TU3 VAs):
// every frame Sk8::Actor::DispatchHandsFaceAnim 82593318 resets the actor's
// Andale::BlendPoseBuffer (Actor+0x758), lets the current animation tree write
// it (Animatable::EvalBlendPose 82D18EB0 -> each node's vtable +0x10 slot) and
// then turns each stream into a pose with Sk8::Actor::SetUpBlendPoseStream
// 82592C90 on the hand's own command system. A stream is a postfix program of
// 32-bit words: tag 0 (bits 30..31) pushes pose (bits 23..29), tag 1 carries a
// blend weight (bits 0..19, x 1/1048575), tag 2 closes a blend.
//
// The node writers ported here (eval_blend_pose):
//   Clip           82D26010  the clip's authored keys around its current time
//   PhaseBlend     82D24F38  0.3..0.7 window on the blend weight
//   BlendSpace     82D23FB8  the current simplex' clips, its weights, N-way blend
//   TransitionBlend 82B96300 / ChannelBlend 82D26928 / Sequence 82B95D40
//   selection space 82D1AEA0 (current child), AddSQT 82533738 (motion operand),
//   Mirror 825475C0 (child, then the buffer's mirror flag), Pose: none (blr).
#include "skate3/anim/playback.hpp"
#include "skate3/anim/pose_math.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace skate3::anim {

// One FastString36 stream name as stored in the clip (six base-38 words).
using BlendPoseName = std::array<std::uint32_t, 6>;
BlendPoseName blend_pose_name(std::string_view upper_ascii); // e.g. "LEFTHAND" (Skeleton::szLeftHand 82F83FA8)

// A clip's authored stream (abin::BlendPoseStream without the data module).
struct BlendPoseTrack {
    BlendPoseName name{}, mirror{};
    struct Key { std::int16_t time{}; std::uint16_t pose{}; };
    std::vector<Key> keys;
};

// Supplies a clip's authored streams by clip name (the stock banks).
class BlendPoseSource {
public:
    virtual ~BlendPoseSource() = default;
    virtual const std::vector<BlendPoseTrack>& blend_pose_tracks(const std::string& clip) const = 0;
};

// Andale::BlendPoseBuffer, three streams (CreateStream 82D167F8 refuses a fourth).
// Field map: +0 names (24 bytes each), +72 mirror flag, +76 count, +80 command
// arrays, +92 last index, +108 mirror remap, +120 written counts.
class BlendPoseBuffer {
public:
    static constexpr std::size_t kStreams = 3;
    // DispatchHandsFaceAnim 825933A0..33D8 / 82593560..: every stream emptied,
    // no streams, mirror flag clear.
    void reset();
    // CreateStream 82D167F8: existing index, else a new stream plus its mirror
    // partner (when the names differ); -1 when the buffer is full.
    int create_stream(const BlendPoseName& name, const BlendPoseName& mirror);
    // GetStreamIndex 82D21F08: -1 when absent; the mirror partner's index while
    // the mirror flag is set.
    int stream_index(const BlendPoseName& name) const;
    // Clip 82D26148..61A0 / 82D263A0..: tag 0, pose << 23.
    void push_pose(std::size_t stream, std::uint32_t pose);
    // Tag 1 with the weight's fctidz(w x 1048575) word (82D262CC..E8, 82D16B4C..).
    void push_weight(std::size_t stream, float weight);
    // PushBlendCommand 82D16C58 (including its repeated-pose shortcut).
    void push_blend(std::size_t stream, int keys);
    // 82D21E28: weight + two-key blend on every created stream that holds a word.
    void blend_streams(float weight);
    // 82D16B28: one weight word on all three streams.
    void push_weight_all(float weight);
    void set_mirrored() { mirrored_ = true; }

    bool mirrored() const { return mirrored_; }
    std::size_t stream_count() const { return count_; }
    std::span<const std::uint32_t> commands(std::size_t stream) const { return commands_.at(stream); }
    const BlendPoseName& name(std::size_t stream) const { return names_.at(stream); }

private:
    std::array<BlendPoseName, kStreams> names_{};
    std::array<int, kStreams> remap_{};
    std::array<std::vector<std::uint32_t>, kStreams> commands_;
    std::size_t count_{};
    bool mirrored_{};
};

// The node writers (vtable +0x10 of every Andale animation node).
void eval_blend_pose(const PlaybackTree&, BlendPoseBuffer&, const BlendPoseSource&);
// Animatable::EvalBlendPose 82D18EB0 on the skater: the current tree, then each
// channel as a ChannelBlend over it. No current tree writes nothing.
void eval_blend_pose(const MotionAnimation&, BlendPoseBuffer&, const BlendPoseSource&);

// SetUpBlendPoseStream 82592C90 for one hand (bool argument true): the stream's
// program on the hand ACS, then rig_TPose added under it (AddSQT, motion first)
// when at least one pose was pushed, else rig_TPose alone. `fixed` are the
// registered fixed SQTs (SetSQTById 828C8D10 ids; Simulation::InitAnimation
// 82859388..9434 registers the hand bank's POSES frames in order).
// The hand ACS is deferred (NewACS 82858DBC / 8285931C, ACSParams word 13 = 1):
// two-key Blend weights are quantised like the skater's, NBlend weights are not.
// nullopt: the command set failed (unregistered pose id, or a blend without its
// operands, INFERRED from the ACS error latch), and TU3 skips ExtractData, so the
// caller keeps the previous output.
struct HandStreamResult {
    Pose pose;
    std::uint32_t poses{}; // pose words consumed
};
std::optional<HandStreamResult> set_up_hand_stream(const BlendPoseBuffer&, const BlendPoseName& stream,
                                                   std::span<const Pose> fixed, const Pose& rig_tpose,
                                                   std::uint32_t pose_limit = 10000);

} // namespace skate3::anim
