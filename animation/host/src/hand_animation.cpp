#include "skate3/anim/hand_animation.hpp"
#include "skate3/anim/animation_banks.hpp"
#include "skate3/anim/animation_frames.hpp"
#include "skate3/anim/pose_evaluator.hpp"
#include <bit>
#include <memory>
#include <stdexcept>

namespace skate3::anim {
namespace {

HandAnimation::Hand load_hand(const std::filesystem::path& path, std::string_view stream) {
    auto bank = std::make_shared<abin::Bank>(abin::Bank::load(path));
    bank->validate_positional_parts();
    const auto poses_record = bank->clip("POSES");
    if (!poses_record) throw std::runtime_error(path.string() + ": no POSES clip");
    AnimationBanks banks{{bank}, {path.filename().string()}};
    const auto frames = AnimationFrames::from_banks(banks);
    if (frames.has_trajectory) throw std::runtime_error(path.string() + ": hand hierarchy has a trajectory bone");

    HandAnimation::Hand hand;
    hand.stream = blend_pose_name(stream);
    hand.bone_names = frames.bone_names;
    hand.parents = frames.parents;
    for (const auto& w : frames.named_pose("RIG_TPOSE").samples) hand.rig_tpose.push_back(sqt_from_words(w));
    const ClipFrames& poses = frames.clip("POSES");

    // Fixed SQT registration (Simulation::InitAnimation, left 82858E..8E9C, right
    // 82859388..9434). Per id k: 825902C0 moves the clip clock to k / (frames - 1)
    // of its length (previous = time first); Clip::Eval 82D25B00 fetches with the
    // clip's previous/current times on the deferred hand ACS (Fetch 828CAA00
    // quantises them) and fetch mode 0 (the registration's tAnimationEvalParams
    // BlendFrames word is 0, so the command's blend-frames bit is clear); the
    // FetchSys then takes the nearest frame (BatchFetch 82D20788 with the 0.5
    // truncation offset NewACS passes); ExtractData copies it to fixed SQT k.
    const auto& clip = *poses_record.data;
    const float frame_count = std::bit_cast<float>(clip.frame_count_bits);
    const float fps = std::bit_cast<float>(clip.fps_bits);
    const float base_speed = std::bit_cast<float>(clip.base_speed_bits);
    const float rate = base_speed * 1.f;
    const float length = (frame_count - 1.f) / ((1.f * base_speed) * fps); // PlaybackClip / Clip::Init
    const float limit = (frame_count - 1.f) / fps;
    const auto bound = [&](float t) {
        const float lower = -t >= 0.f ? 0.f : t;
        return limit - lower >= 0.f ? lower : limit;
    };
    float time = 0.f;
    const auto count = static_cast<std::size_t>(frame_count);
    for (std::size_t k = 0; k < count; ++k) {
        const float previous = time;
        const float p = static_cast<float>(k) / (frame_count - 1.f);
        const float lower = -p >= 0.f ? 0.f : p;
        time = length * (1.f - lower >= 0.f ? lower : 1.f);
        const std::uint32_t loops = time < previous ? 1u : 0u;
        float previous_time = bound(previous * rate);
        const float current = bound((length - time >= 0.f ? time : length) * rate);
        if (loops == 0 && previous_time > current) previous_time = current;
        PoseCommand fetch{.kind = PoseCommand::Kind::Clip, .name = "POSES", .previous_time = previous_time, .time = current, .loops = loops};
        fetch = deferred_command_inputs(fetch);
        const auto selection = select_frames(fetch.time, fps, poses.frame_count(), false, 0.5f);
        Pose pose;
        for (const auto& w : poses.frames[selection.first]) pose.push_back(sqt_from_words(w));
        hand.fixed.push_back(std::move(pose));
        hand.fixed_frames.push_back(selection.first);
    }
    hand.pose = hand.rig_tpose;
    for (const auto& s : hand.pose) hand.locals.push_back(sqt_to_matrix(s));
    return hand;
}

} // namespace

HandAnimation HandAnimation::load(const std::filesystem::path& asset_root) {
    const auto anim = asset_root / "private" / "stock" / "data" / "anim";
    HandAnimation result;
    result.hands_[0] = load_hand(anim / "SkaterLeftHand.abin", "LeftHand");   // 82F83FA8
    result.hands_[1] = load_hand(anim / "SkaterRightHand.abin", "RightHand"); // 82F83FC0
    return result;
}

void HandAnimation::dispatch(const MotionAnimation& animation, const BlendPoseSource& source) {
    buffer_.reset();                            // 825933A0..33D8
    eval_blend_pose(animation, buffer_, source); // SkaterAnim vtable +0x8C (Animatable::EvalBlendPose)
    for (auto& hand : hands_) {                 // 82593464..3508: left, then right
        const auto result = set_up_hand_stream(buffer_, hand.stream, hand.fixed, hand.rig_tpose, 10000);
        hand.failed = !result;
        if (result) {
            hand.pose = result->pose;
            hand.poses = result->poses;
        }
        hand.locals.clear();
        for (const auto& s : hand.pose) hand.locals.push_back(sqt_to_matrix(s));
    }
}

} // namespace skate3::anim
