// Unit checks for the playback port. Cases mirror the Rust reference's tests
// (pose_blend.rs, pose_sample_vbr.rs, blend_space.rs) plus transition/clock
// semantics read from playback_transition.rs and clip_clock.rs.
#include "skate3/anim/playback.hpp"
#include "skate3/anim/pose_math.hpp"
#include <cmath>
#include <cstdio>
#include <numbers>

using namespace skate3::anim;
namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL %s\n", what);
        ++failures;
    }
}
bool near(float a, float b, float eps = 1e-6f) { return std::fabs(a - b) < eps; }
Sqt pose(std::array<float, 4> rotation) {
    Sqt s;
    s.scale = {1.f, 1.f, 1.f, 1.f};
    s.rotation = rotation;
    s.translation = {0.f, 0.f, 0.f, 0.f};
    return s;
}
PlaybackTree clip(const char* name, float frames, float fps, std::uint32_t flags = 0) {
    return PlaybackTree{ClipNode{name, PlaybackClip(frames, fps, 1.f, flags, {})}};
}

void pose_blend_cases() {
    // bump_multi_blend_accumulates_before_normalizing_without_hemisphere_flip
    const Sqt a = pose({0.f, 0.f, 0.f, 1.f});
    Sqt b = pose({0.6f, 0.f, 0.f, -0.8f});
    b.translation = {4.f, 8.f, 12.f, 0.f};
    const Sqt c = pose({0.f, 0.6f, 0.f, 0.8f});
    const std::vector<Pose> poses{{a}, {b}, {c}};
    const std::vector<float> weights{0.5f, 0.25f, 0.25f};
    const Sqt out = weighted(poses, weights)[0];
    check(out.translation == std::array<float, 4>{1.f, 2.f, 3.f, 0.f}, "weighted translation");
    const float raw[] = {0.15f, 0.15f, 0.f, 0.5f};
    const float norm = std::sqrt(raw[0] * raw[0] + raw[1] * raw[1] + raw[2] * raw[2] + raw[3] * raw[3]);
    for (int i = 0; i < 4; ++i) check(near(out.rotation[static_cast<std::size_t>(i)], raw[i] / norm), "weighted rotation");
    // weighted_rejects_invalid_weights_and_rotations
    bool threw = false;
    try {
        const std::vector<Pose> one{{a}};
        const std::vector<float> nan{std::nanf("")};
        weighted(one, nan);
    } catch (const std::exception&) { threw = true; }
    check(threw, "weighted rejects NaN weight");
    // blend_retains_native_antipodal_and_zero_dot_decisions
    const Sqt same = blend_sample(a, pose({0.f, 0.f, 0.f, -1.f}), 0.5f);
    check(near(same.rotation[3], 1.f), "antipodal blend");
    const Sqt quarter = blend_sample(a, pose({1.f, 0.f, 0.f, 0.f}), 0.5f);
    check(quarter.rotation[0] < 0.f, "zero-dot sign gate is > 0");
    check(near(std::fabs(quarter.rotation[0]), std::numbers::sqrt2_v<float> / 2.f), "quarter x");
    check(near(quarter.rotation[3], std::numbers::sqrt2_v<float> / 2.f), "quarter w");
    // nested_blends_preserve_tree_order_and_per_blend_normalization
    Sqt c2 = pose({0.f, 0.6f, 0.f, 0.8f});
    c2.translation = {4.f, 8.f, 12.f, 0.f};
    const Sqt b2 = pose({0.6f, 0.f, 0.f, 0.8f});
    const Sqt left = blend_sample(blend_sample(a, b2, 0.5f), c2, 0.25f);
    const Sqt right = blend_sample(a, blend_sample(b2, c2, 0.25f), 0.5f);
    check(left.translation == std::array<float, 4>{1.f, 2.f, 3.f, 0.f}, "nested translation");
    bool differs = false;
    for (std::size_t i = 0; i < 4; ++i) differs |= std::fabs(left.rotation[i] - right.rotation[i]) > 0.01f;
    check(differs, "nested order matters");
}

void sample_cases() {
    // boundary_uses_second_key_but_retains_two_frame_normalization
    Sqt first;
    first.rotation = {0.f, 0.f, 2.f, 0.f};
    first.translation = {7.f, 0.f, 0.f, 1.f};
    Sqt second = first;
    second.rotation = {0.f, 0.f, 0.f, 2.f};
    second.translation = {8.f, 0.f, 0.f, 1.f};
    const auto sampled = sample_key_vbr(first, second, {7, 8, 0.25f});
    check(sampled.translation == second.translation, "vbr boundary translation");
    check(sampled.rotation == std::array<float, 4>{0.f, 0.f, 0.f, 1.f}, "vbr boundary normalised");
    check(sample_key_vbr(second, second, {8, 8, 0.f}).rotation == second.rotation, "vbr exact frame not normalised");
    const auto a = sample_key_vbr(first, second, {6, 7, 0.25f}), b = sample_key(first, second, {6, 7, 0.25f});
    check(a.rotation == b.rotation && a.translation == b.translation, "vbr within block");
    // Frame selection: 16-bit fraction, last frame clamp.
    const auto s = select_frames(0.5f, 30.f, 31, true, 0.f);
    check(s.first == 15 && s.second == 16 && s.coefficient == 0.f, "select mid frame");
    const auto end = select_frames(5.f, 30.f, 31, true, 0.f);
    check(end.first == 30 && end.second == 30, "select clamps to last");
}

void blend_space_cases() {
    Simplex triangle{{0, 1, 2}, {{0.f, 0.f}, {1.f, 0.f}, {0.f, 1.f}}, {{-1.f, -1.f}, {1.f, 0.f}, {0.f, 1.f}}, {1.f, 1.f, 1.f}};
    const float p[] = {0.25f, 0.5f};
    check(triangle.coordinates(p) == std::vector<float>{0.25f, 0.25f, 0.5f}, "simplex coordinates");
    const float q1[] = {2.f, 0.5f}, q2[] = {0.5f, 2.f}, q3[] = {-1.f, -1.f};
    check(triangle.project(q1) == std::vector<float>{1.f, 0.f}, "project right");
    check(triangle.project(q2) == std::vector<float>{0.5f, 0.5f}, "project top");
    check(triangle.project(q3) == std::vector<float>{0.f, 0.f}, "project corner");
    std::vector<PlaybackTree> children;
    for (int i = 1; i <= 3; ++i) children.push_back(clip(("CLIP" + std::to_string(i)).c_str(), static_cast<float>(i * 30 + 1), 30.f));
    const auto x = encode_name("X"), y = encode_name("Y");
    BlendSpace tree({x, y}, std::move(children), {triangle});
    const SettableAttribute attrs[] = {{x, 0.25f, false, -1}, {y, 0.5f, false, -1}};
    tree.set_attributes(attrs);
    const float length = tree.length();
    tree.set_time(length * 0.2f);
    AdvanceResult property;
    tree.advance(length * 0.1f, 0.f, property);
    for (const auto& child : tree.children) check(std::fabs(child.time() / child.length() - 0.3f) < 1e-6f, "blend space shared phase");
    std::vector<PoseCommand> commands;
    tree.evaluate({0.01f, true}, true, commands);
    check(commands.size() == 4 && commands.back().kind == PoseCommand::Kind::WeightedBlend &&
              commands.back().weights == std::vector<float>{0.25f, 0.25f, 0.5f},
          "blend space weighted command");
}

void transition_cases() {
    // Blend 82B96058: clamped ramp, smoothstep 3w^2 - 2w^3 for >= 0.05 s.
    PlaybackTransition t(clip("A", 61, 30), clip("B", 61, 30), {2, 0.2f, 0, 0, false});
    AdvanceResult property;
    t.advance(0.05f, 0.f, property);
    const float w = 0.05f / 0.2f;
    check(near(t.weight(), std::fma(w * w, 3.f, -(w * w * w * 2.f))), "smoothstep weight");
    t.advance(0.2f, 0.f, property);
    check(t.complete() && t.weight() == 1.f, "transition completes past its time");
    PlaybackTransition fast(clip("A", 61, 30), clip("B", 61, 30), {2, 0.04f, 0, 0, false});
    fast.advance(0.02f, 0.f, property);
    check(near(fast.weight(), 0.5f), "short transition stays linear");
    // Sequence: plays `from` to its end, then carries overshoot into `to`.
    PlaybackTransition seq(clip("A", 31, 30), clip("B", 61, 30), {4, 0.f, 0, 0, false});
    seq.advance(0.5f, 0.f, property);
    check(!seq.complete() && near(seq.from->time(), 0.5f), "sequence still in from");
    seq.advance(0.75f, 0.f, property);
    check(seq.complete() && near(seq.to->time(), 0.25f, 1e-5f), "sequence overshoot into to");
    // Match phase (2): target time follows the source's phase.
    PlaybackTransition phase(clip("A", 31, 30), clip("B", 61, 30), {2, 0.5f, 0, 2, false});
    phase.advance(0.5f, 0.f, property);
    check(near(phase.to->time(), 1.f), "match phase");
}

void clock_cases() {
    ClipClock c;
    c.frames = 31.f;
    c.fps = 30.f;
    c.base_speed = 1.f;
    c.length = 1.f;
    c.looping = true;
    AdvanceResult r;
    c.advance(2.25f, 0.f, r);
    check(r.crossed_end && near(c.time, 0.25f) && c.loops_since_evaluation == 2, "looping clock wraps");
    check(c.attribute_status(-1.f, 0.f) == 6, "untimed status");
}

void controller_cases() {
    // Play replaces, blend nests a transition; completed transitions are pruned.
    MotionAnimation animation([](const std::string& name, auto) { return clip(name.c_str(), 61, 30); });
    animation.skater_animation_flags = 0u;
    animation.play({"RIDE", 1.f, 0.f, {1, 0.f, 0, 0, false}});
    check(!animation.in_transition(), "play has no transition");
    animation.play({"KICKFLIP", 1.f, 0.f, {2, 0.1f, 0, 0, false}});
    check(animation.in_transition(), "blend makes a transition");
    animation.play({"LAND", 1.f, 0.f, {2, 0.1f, 1, 0, false}});
    const auto* root = std::get_if<PlaybackTransition>(&animation.current()->node);
    check(root && std::holds_alternative<PlaybackTransition>(root->to->node), "transitionUnder nests in the running target");
    animation.advance(0.2f, 0.f);
    animation.advance(0.2f, 0.f);
    check(!animation.in_transition(), "completed transitions pruned");
    const auto commands = animation.evaluate_pose({0.01f, true});
    check(!commands.empty() && commands.front().kind == PoseCommand::Kind::Clip && commands.front().name == "LAND", "pruned to target");
    check(commands.back().kind == PoseCommand::Kind::Add, "bind pose add appended");
}

void missing_animation_cases() {
    // TU3 Play 82D18488: a null GetAnimTree (name in no bank) returns 0 and
    // leaves the current tree, posture latch and SkaterAnim flags untouched.
    MotionAnimation animation([](const std::string& name, auto) {
        if (name == "B_NOCOMPLY_L_G") throw MissingAnimation("Missing animation " + name);
        if (name == "BROKEN") throw std::runtime_error("Animation BROKEN is tree type 9");
        return clip(name.c_str(), 61, 30);
    });
    const std::vector<std::string> bones{"Root"};
    const std::vector<std::int32_t> mirrors{-1};
    animation.set_hierarchy(bones, mirrors);
    animation.skater_animation_flags = 0u;
    animation.posture_bank_valid = true;
    animation.play({"RIDE", 1.f, 0.f, {1, 0.f, 0, 0, false}});
    // AddBindPose consumes bits 22/21; a missing play must not reach it.
    animation.skater_animation_flags = 0x00600000u;
    const auto flags = animation.skater_animation_flags;
    animation.posture = {1, true};
    for (const std::uint32_t kind : {1u, 2u, 4u}) {
        check(!animation.play({"B_NOCOMPLY_L_G", 1.f, 0.f, {kind, 0.2f, 0, 0, false}}), "missing animation play returns false");
        check(animation.current_name() == "RIDE" && !animation.in_transition(), "missing animation keeps the current tree");
        check(animation.posture.pending && animation.skater_animation_flags == flags, "missing animation skips bind pose and posture");
    }
    const auto commands = animation.evaluate_pose({0.01f, true});
    check(!commands.empty() && commands.front().name == "RIDE", "current tree still evaluates after a missing play");
    bool threw = false;
    try {
        animation.play({"BROKEN", 1.f, 0.f, {1, 0.f, 0, 0, false}});
    } catch (const std::runtime_error&) {
        threw = true;
    }
    check(threw && animation.current_name() == "RIDE", "other factory errors still propagate");
    // PlayAnimation Begin 82BB560C..5660 then plays KeepDefaultAnim with kind 1.
    PlaybackContext context;
    context.is_switch = false;
    context.is_mirrored = false;
    context.board_available = true;
    PlayAnimation op;
    op.animation = "B_NOCOMPLY_L_G";
    op.transition = {2, 0.2f, 0, 0, false};
    PlayAnimationInstance instance;
    instance.begin(op, context, animation);
    check(animation.current_name() == "KeepDefaultAnim" && !animation.in_transition(), "PlayAnimation falls back to KeepDefaultAnim");
}
} // namespace

void channel_cases() {
    // preincrement_fade_and_expiry_order_preserve_native_first_frame (channel_playback.rs)
    ChannelSettings s{0, false, false, 1.f, 0.5f, true, 0.5f, false, false};
    ChannelPlayback channel(s);
    check(!channel.advance(0.25f, 2.f, 0.f) && channel.weight == 0.f, "channel first frame held at zero");
    check(channel.advance(0.25f, 2.f, 0.f) && channel.weight == 0.5f, "channel half fade-in");
    channel.end();
    check(channel.advance(0.25f, 2.f, 0.25f) && channel.weight == 1.f && !channel.expired(), "channel end starts fade-out next");
    channel.advance(0.25f, 2.f, 0.5f);
    check(channel.weight == 0.5f && channel.expired(), "channel fade-out and expiry");
    // returning_channel_restores_from_existing_fade_without_zero_restart
    s.hold_during_blend_in = false;
    ChannelPlayback back(s);
    back.advance(0.5f, 2.f, 0.f);
    back.end();
    back.advance(0.25f, 2.f, 0.5f);
    check(!back.can_transition(false) && back.can_transition(true), "resurrection gate");
    back.transition(s, true);
    back.advance(0.1f, 2.f, 0.f);
    check(back.weight == 0.5f && !back.expired(), "resurrection restores existing fade");
}

int main() {
    channel_cases();
    pose_blend_cases();
    sample_cases();
    blend_space_cases();
    transition_cases();
    clock_cases();
    controller_cases();
    missing_animation_cases();
    if (failures) std::printf("%d failures\n", failures);
    else std::printf("anim playback units: all passed\n");
    return failures ? 1 : 0;
}
