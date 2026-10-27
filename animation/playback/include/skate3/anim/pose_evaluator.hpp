#pragma once
// Executes the ordered PoseCommand list of a playback tree with the native
// immediate ACS arithmetic (skate-game animation_pose.rs). Decoded keys come
// from a FrameSource the host adapts from the stock banks (data module).
#include "skate3/anim/playback_tree.hpp"
#include "skate3/anim/pose_math.hpp"

namespace skate3::anim {

struct ClipSamples {
    std::uint32_t fps_bits{};
    std::vector<std::vector<SqtWords>> frames;     // [frame][bone], independently decoded keys
    std::vector<std::uint32_t> channel_weights;    // per bone, translation.w of a sample
    std::array<std::uint32_t, 4> loop_rotation_bits{};
    std::array<std::uint32_t, 3> loop_translation_bits{};
};

class FrameSource {
public:
    virtual ~FrameSource() = default;
    virtual const ClipSamples& clip(const std::string& name) const = 0;
    virtual const std::vector<SqtWords>& named_pose(const std::string& name) const = 0;
    virtual std::span<const std::int32_t> parents() const = 0;
    virtual std::span<const std::int32_t> mirror_indices() const = 0;
    virtual bool has_trajectory() const = 0;
};

// VERIFIED in the TU3 listing (research/ANIMATION_GRAPH.md): 82D1E0C0..E0 takes
// the second key's block and 82E89BD0..BF4 its intra-block index whenever the
// two keys straddle an 8-frame block (first % 8 == 7 or second % 8 == 0), so
// native decodes the second frame for both keys. VbrBlockBoundary is therefore
// the native behaviour; Decoded reproduces the Rust reference's evaluator.
enum class KeySampling { Decoded, VbrBlockBoundary };

// How the ACS receives the command inputs (research/ANIMATION_GRAPH.md, "TU3
// interpreter check of the pose path"). Immediate passes the float clip times
// and blend weights to the arithmetic (TU3's immediate ACS paths, used by the
// character creator, viewer and cutscenes, and the Rust reference evaluator).
// Deferred is the in-game ACS (Simulation::InitAnimation 82858A30 passes
// ACSParams word 13 = 1): the command encoders store clip times and Blend /
// ChannelBlend weights in fixed-point fields and the engines decode them before
// the arithmetic runs. NBlend (WeightedBlend) weights stay floats (XMemCpy at
// 828CB930). VERIFIED: TU3's deferred pipeline, run by the listing interpreter,
// equals this evaluator in Deferred mode on all 86,399 recorded ticks.
enum class CommandEncoding { Immediate, Deferred };

// One command after the deferred encode/decode round trip. Clip: Fetch
// 828CABA8..AC88 encodes, FetchEngine::EnQueueCmd 828D7B14..7BF0 decodes.
// Blend / ChannelBlend: 828CB0D8..B110 / 828CC498..C4DC encode,
// SQTProcessEngine 828D66B4..6708 decodes. Other kinds are returned unchanged.
PoseCommand deferred_command_inputs(PoseCommand command);

class PoseEvaluator {
public:
    explicit PoseEvaluator(const FrameSource& source, KeySampling sampling = KeySampling::VbrBlockBoundary,
                           CommandEncoding encoding = CommandEncoding::Immediate)
        : source_(source), sampling_(sampling), encoding_(encoding) {}
    Pose evaluate(std::span<const PoseCommand> commands) const;
    // 828D3800 then 828D3B58; NewACS 824744B8 initialises the detached parent to 0,
    // so trajectory deltas do not move the local rig.
    std::vector<Matrix> hierarchy(const Pose& pose) const;
    Pose sample_clip(const ClipSamples&, float time) const;
private:
    Sqt sample_bone(const ClipSamples&, float time, std::size_t bone) const;
    const FrameSource& source_;
    KeySampling sampling_;
    CommandEncoding encoding_;
};

} // namespace skate3::anim
