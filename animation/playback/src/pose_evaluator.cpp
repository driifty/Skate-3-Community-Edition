#include "skate3/anim/pose_evaluator.hpp"
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <stdexcept>
#include <string>

namespace skate3::anim {

namespace {
// fctidz: round toward zero to a 64-bit integer, NaN and negative overflow to
// INT64_MIN, positive overflow to INT64_MAX (PowerPC fctidz definition).
std::int64_t fctidz(double v) {
    if (std::isnan(v) || v <= -9223372036854775808.0) return std::numeric_limits<std::int64_t>::min();
    if (v >= 9223372036854775808.0) return std::numeric_limits<std::int64_t>::max();
    return static_cast<std::int64_t>(v);
}
// The encoders' fmuls product -> floor 82F4DE80 (std::floor for every finite or
// NaN input) -> frsp -> fctidz; the command field keeps the low `bits` bits and
// the engines read it back unsigned.
std::uint32_t command_field(float product, unsigned bits) {
    const float whole = static_cast<float>(std::floor(static_cast<double>(product)));
    return static_cast<std::uint32_t>(fctidz(whole)) & ((1u << bits) - 1u);
}
// Diagnostic (no effect on the pose): SKATE3_TRACE_CLIP=<name part> prints every sampled
// clip whose name contains it, with the sampled (after any deferred encoding) time and
// previous time, the frame position and the frame pair each selects. "vbr" marks a pair
// across an 8-frame block, where VbrBlockBoundary holds the second key (82D1E0C0..E0).
// Written to stdout (synchronised with std::cout) so the lines stay whole in viewer logs.
// The counterpart of the Skate 2 Rust port's SKATE2_TRACE_SKATE3_CLIP.
void trace_clip(const ClipSamples& clip, const PoseCommand& command) {
    static const std::string filter = [] {
        std::string out;
#ifdef _MSC_VER
        char* value = nullptr;
        std::size_t size = 0;
        if (_dupenv_s(&value, &size, "SKATE3_TRACE_CLIP") == 0 && value) out = value;
        std::free(value);
#else
        if (const char* value = std::getenv("SKATE3_TRACE_CLIP")) out = value;
#endif
        return out;
    }();
    if (filter.empty() || command.name.find(filter) == std::string::npos) return;
    const float fps = std::bit_cast<float>(clip.fps_bits);
    const auto pair = [&](float t) {
        const auto s = select_frames(t, fps, clip.frames.size(), true, 0.f);
        const bool vbr = s.first / 8 != s.second / 8 && (s.first % 8 == 7 || s.second % 8 == 0);
        return std::to_string(s.first) + "," + std::to_string(s.second) + "," + std::to_string(s.coefficient) + (vbr ? " vbr" : "");
    };
    std::fprintf(stdout, "CLIP %s time %.9f (%08x) previous %.9f position %.7f pair %s previous_pair %s loops %u\n",
                 command.name.c_str(), command.time, std::bit_cast<std::uint32_t>(command.time), command.previous_time,
                 command.time * fps, pair(command.time).c_str(), pair(command.previous_time).c_str(),
                 static_cast<unsigned>(command.loops));
}
} // namespace

PoseCommand deferred_command_inputs(PoseCommand command) {
    switch (command.kind) {
    case PoseCommand::Kind::Clip: {
        const float previous_scale = std::bit_cast<float>(0x44B60B33u); // 1456.35, 82174ED8
        const float time_scale = std::bit_cast<float>(0x447FE000u);     // 1023.5, 82174EDC
        const float previous_step = std::bit_cast<float>(0x3A34002Du);  // 83035308
        const float time_step = std::bit_cast<float>(0x3A801002u);      // 8303530C
        // Word 4: previous time in 18 bits, bit 0 set when the clip loops (loops >= 1).
        const float previous = static_cast<float>(command_field(command.previous_time * previous_scale, 18)) * previous_step;
        const bool looping = command.loops >= 1;
        float delta = command.time - previous;
        if (!(std::fabs(delta) > previous_step)) delta = 0.f; // 82165A10
        // Word 0: 11 bits, the looping time itself or the change from the previous time.
        const float steps = static_cast<float>(command_field((looping ? command.time : delta) * time_scale, 11));
        command.previous_time = previous;
        command.time = looping ? steps * time_step : std::fma(steps, time_step, previous);
        break;
    }
    case PoseCommand::Kind::Blend:
    case PoseCommand::Kind::ChannelBlend: {
        const float weight_scale = std::bit_cast<float>(0x45FFF800u); // 8191, 82174ED0
        const float weight_step = std::bit_cast<float>(0x39000400u);  // 822F8620
        command.weight = static_cast<float>(command_field(command.weight * weight_scale, 13)) * weight_step;
        break;
    }
    default:
        break;
    }
    return command;
}

Sqt PoseEvaluator::sample_bone(const ClipSamples& clip, float time, std::size_t bone) const {
    const auto selection = select_frames(time, std::bit_cast<float>(clip.fps_bits), clip.frames.size(), true, 0.f);
    const Sqt first = sqt_from_words(clip.frames[selection.first][bone]);
    const Sqt second = sqt_from_words(clip.frames[selection.second][bone]);
    Sqt sample = sampling_ == KeySampling::VbrBlockBoundary ? sample_key_vbr(first, second, selection) : sample_key(first, second, selection);
    sample.translation[3] = std::bit_cast<float>(clip.channel_weights.at(bone));
    return sample;
}

Pose PoseEvaluator::sample_clip(const ClipSamples& clip, float time) const {
    if (clip.frames.empty()) throw std::runtime_error("Clip has no decoded frames");
    const std::size_t bones = clip.frames[0].size();
    if (clip.channel_weights.size() != bones) throw std::runtime_error("Clip channel weights differ from bone count");
    Pose pose(bones);
    for (std::size_t b = 0; b < bones; ++b) pose[b] = sample_bone(clip, time, b);
    return pose;
}

Pose PoseEvaluator::evaluate(std::span<const PoseCommand> commands) const {
    std::vector<Pose> stack;
    PoseCommand encoded;
    for (const auto& original : commands) {
        const bool deferred = encoding_ == CommandEncoding::Deferred &&
                              (original.kind == PoseCommand::Kind::Clip || original.kind == PoseCommand::Kind::Blend ||
                               original.kind == PoseCommand::Kind::ChannelBlend);
        if (deferred) encoded = deferred_command_inputs(original);
        const PoseCommand& command = deferred ? encoded : original;
        switch (command.kind) {
        case PoseCommand::Kind::Pose: {
            // Init 82B97E38 retains these references from the actor's initial database;
            // AddBindPose 82B98118 reuses them even for clips from another bank.
            const auto& words = source_.named_pose(command.name);
            Pose pose;
            pose.reserve(words.size());
            for (const auto& w : words) pose.push_back(sqt_from_words(w));
            stack.push_back(std::move(pose));
            break;
        }
        case PoseCommand::Kind::Add: {
            if (stack.size() < 2) throw std::runtime_error("Animation add has no reference/motion subtree");
            Pose other = std::move(stack.back());
            stack.pop_back();
            Pose& motion = stack.back();
            if (motion.size() != other.size()) throw std::runtime_error("Animation add bone counts differ");
            for (std::size_t b = 0; b < motion.size(); ++b)
                motion[b] = command.flag ? add(motion[b], other[b], true) : add(other[b], motion[b], false);
            break;
        }
        case PoseCommand::Kind::Mirror:
            if (stack.empty()) throw std::runtime_error("Animation mirror has no subtree");
            mirror(stack.back(), source_.parents(), source_.mirror_indices(), command.trajectory_mode);
            break;
        case PoseCommand::Kind::Clip: {
            const auto& clip = source_.clip(command.name);
            trace_clip(clip, command);
            Pose pose = sample_clip(clip, command.time);
            if (source_.has_trajectory()) {
                const Sqt previous = sample_bone(clip, command.previous_time, 0);
                LoopTransform loop;
                for (std::size_t i = 0; i < 4; ++i) loop.rotation[i] = std::bit_cast<float>(clip.loop_rotation_bits[i]);
                for (std::size_t i = 0; i < 3; ++i) loop.translation[i] = std::bit_cast<float>(clip.loop_translation_bits[i]);
                pose[0] = trajectory_delta(pose[0], previous, command.loops != 0 ? &loop : nullptr);
            }
            stack.push_back(std::move(pose));
            break;
        }
        case PoseCommand::Kind::WeightedBlend: {
            if (stack.size() < command.weights.size()) throw std::runtime_error("Weighted blend pose stack underflow");
            const std::size_t start = stack.size() - command.weights.size();
            Pose pose = weighted(std::span<const Pose>(stack).subspan(start), command.weights);
            stack.resize(start);
            stack.push_back(std::move(pose));
            break;
        }
        case PoseCommand::Kind::Blend:
        case PoseCommand::Kind::ChannelBlend: {
            if (stack.size() < 2) throw std::runtime_error("Animation blend has no first/second subtree");
            Pose second = std::move(stack.back());
            stack.pop_back();
            Pose& first = stack.back();
            if (first.size() != second.size()) throw std::runtime_error("Animation subtree bone counts differ");
            for (std::size_t b = 0; b < first.size(); ++b)
                first[b] = command.kind == PoseCommand::Kind::ChannelBlend
                               ? channel_blend_sample(first[b], second[b], command.weight, command.flag)
                               : blend_sample(first[b], second[b], command.weight);
            break;
        }
        }
    }
    if (stack.size() != 1) throw std::runtime_error("Animation evaluation left " + std::to_string(stack.size()) + " poses");
    return std::move(stack.back());
}

std::vector<Matrix> PoseEvaluator::hierarchy(const Pose& pose) const {
    if (pose.size() != source_.parents().size()) throw std::runtime_error("Animation pose and hierarchy bone counts differ");
    std::vector<Matrix> globals;
    globals.reserve(pose.size());
    for (const auto& s : pose) globals.push_back(sqt_to_matrix(s));
    compose_hierarchy_in_place(source_.parents(), 0, globals);
    return globals;
}

} // namespace skate3::anim
