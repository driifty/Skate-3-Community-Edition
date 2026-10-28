// Blend-pose path units (blend_pose.hpp): BlendPoseBuffer stream bookkeeping and
// command words, Clip / transition writers and the SetUpBlendPoseStream interpreter.
#include "skate3/anim/blend_pose.hpp"
#include "skate3/anim/pose_evaluator.hpp"
#include <bit>
#include <cmath>
#include <iostream>
#include <map>
#include <string>

using namespace skate3::anim;

namespace {
int failures = 0;
void check(bool ok, const std::string& what) {
    if (!ok) {
        ++failures;
        std::cerr << "FAIL: " << what << '\n';
    }
}

std::string decode(const BlendPoseName& words) { // abin::Reader::name
    static constexpr char alphabet[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ_";
    std::string out;
    for (auto value : words) {
        std::uint32_t divisor = 79235168u;
        for (int i = 0; i < 6 && value != 0; ++i) {
            const auto digit = value / divisor;
            value %= divisor;
            divisor /= 38;
            if (digit != 0) out.push_back(alphabet[digit - 1]);
        }
    }
    return out;
}

struct Source : BlendPoseSource {
    std::map<std::string, std::vector<BlendPoseTrack>> tracks;
    const std::vector<BlendPoseTrack>& blend_pose_tracks(const std::string& clip) const override {
        static const std::vector<BlendPoseTrack> none;
        const auto it = tracks.find(clip);
        return it == tracks.end() ? none : it->second;
    }
};

const BlendPoseName kLeft = blend_pose_name("LeftHand"), kRight = blend_pose_name("RightHand"), kFace = blend_pose_name("Face");

PlaybackTree clip(const char* name, float time) {
    ClipNode node{name, PlaybackClip(61.f, 60.f, 1.f, 0, {})}; // length 1 s
    node.clip.clock.time = node.clip.clock.previous_time = time;
    return PlaybackTree{std::move(node)};
}

std::uint32_t weight_word(float w) { return 0x4000'0000u | static_cast<std::uint32_t>(static_cast<std::int64_t>(w * 1048575.f)); }

Sqt rotation_z(float radians) {
    Sqt s;
    s.rotation = {0.f, 0.f, std::sin(radians / 2), std::cos(radians / 2)};
    return s;
}
} // namespace

int main() {
    check(decode(kLeft) == "LEFTHAND" && decode(kRight) == "RIGHTHAND" && decode(kFace) == "FACE", "FastString36 names");

    // CreateStream / GetStreamIndex with the mirror partner remap.
    BlendPoseBuffer buffer;
    check(buffer.create_stream(kLeft, kRight) == 0 && buffer.stream_count() == 2, "LEFTHAND creates RIGHTHAND as partner");
    check(buffer.create_stream(kRight, kLeft) == 1 && buffer.create_stream(kFace, kFace) == 2 && buffer.stream_count() == 3, "existing / unpaired");
    check(buffer.create_stream(blend_pose_name("Other"), blend_pose_name("Other")) == -1, "a fourth stream is refused");
    check(buffer.stream_index(kLeft) == 0 && buffer.stream_index(kRight) == 1 && buffer.stream_index(kFace) == 2, "stream indices");
    buffer.set_mirrored();
    check(buffer.stream_index(kLeft) == 1 && buffer.stream_index(kRight) == 0 && buffer.stream_index(kFace) == 2, "mirror swaps the hands");

    // Clip::EvalBlendPose: two keys around the time -> pose, pose, weight, blend;
    // the slots it does not write receive pose 0.
    Source source;
    source.tracks["A"] = {{kLeft, kRight, {{0, 3}, {8191, 7}}}, {kRight, kLeft, {{0, 9}}}};
    buffer.reset();
    eval_blend_pose(clip("A", 0.25f), buffer, source);
    const float step = std::bit_cast<float>(0x39000400u);
    const float next = 1.f * (8191.f * step);
    const float w = 1.f - (next - 0.25f) / (next - 1.f * (0.f * step));
    const auto left = buffer.commands(0), right = buffer.commands(1), face = buffer.commands(2);
    check(left.size() == 4 && left[0] == (3u << 23) && left[1] == (7u << 23) && left[2] == weight_word(w) && left[3] == 0x8020'0000u,
          "two-key stream words");
    // A single key at time 0 lies before the clip time: no key qualifies, so the
    // slot gets the default pose 0 like an unwritten one.
    check(right.size() == 1 && right[0] == 0u, "single key before the time writes nothing");
    check(face.size() == 1 && face[0] == 0u, "unwritten slot receives pose 0");

    // TransitionBlend: both children, then weight + blend on every created stream.
    source.tracks["B"] = {{kLeft, kRight, {{0, 5}}}, {kRight, kLeft, {{0, 5}}}};
    buffer.reset();
    TransitionSettings settings;
    settings.kind = 2;
    settings.seconds = 1.f;
    PlaybackTransition transition(clip("A", 0.f), clip("B", 0.f), settings);
    transition.elapsed = 0.5f;
    eval_blend_pose(PlaybackTree{std::move(transition)}, buffer, source);
    const auto blended = buffer.commands(0);
    check(blended.size() == 4 && blended[0] == (3u << 23) && blended[1] == (5u << 23) && blended[3] == 0x8020'0000u, "transition blend words");

    // PushBlendCommand's repeated-pose shortcut uses TU3's window (word last-2 and
    // the word before it for two keys).
    BlendPoseBuffer shortcut;
    shortcut.create_stream(kFace, kFace);
    for (std::uint32_t p : {5u, 5u, 5u, 6u}) shortcut.push_pose(0, p);
    shortcut.push_weight(0, 0.5f);
    shortcut.push_blend(0, 2);
    check(shortcut.commands(0).size() == 3, "shortcut drops the weight and the second pose");

    // SetUpBlendPoseStream: Blend (deferred weight) then rig_TPose added under it.
    std::vector<Pose> fixed{{rotation_z(0.f)}, {rotation_z(1.f)}};
    Pose rig{rotation_z(0.5f)};
    rig[0].translation = {0.1f, 0.f, 0.f, 1.f};
    BlendPoseBuffer program;
    program.create_stream(kLeft, kRight);
    program.push_pose(0, 0);
    program.push_pose(0, 1);
    program.push_weight(0, 0.25f);
    program.push_blend(0, 2);
    const auto result = set_up_hand_stream(program, kLeft, fixed, rig);
    PoseCommand quantised{.kind = PoseCommand::Kind::Blend, .weight = static_cast<float>(weight_word(0.25f) & 0xFFFFFu) * std::bit_cast<float>(0x35800008u)};
    quantised = deferred_command_inputs(quantised);
    const Sqt expected = add(blend_sample(fixed[0][0], fixed[1][0], quantised.weight), rig[0], true);
    check(result && result->poses == 2 && result->pose.size() == 1 && result->pose[0].rotation == expected.rotation &&
              result->pose[0].translation == expected.translation,
          "blend then AddSQT with rig_TPose");
    const auto missing = set_up_hand_stream(program, kFace, fixed, rig);
    check(missing && missing->poses == 0 && missing->pose[0].rotation == rig[0].rotation, "no stream: rig_TPose");
    BlendPoseBuffer bad;
    bad.create_stream(kLeft, kRight);
    bad.push_pose(0, 9);
    check(!set_up_hand_stream(bad, kLeft, fixed, rig), "unregistered pose id fails the command set");

    if (failures) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "PASS\n";
    return 0;
}
