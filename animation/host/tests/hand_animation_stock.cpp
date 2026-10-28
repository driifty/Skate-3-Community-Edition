// Retail hand animation on the owned stock banks (never committed; skips when
// absent): the fixed-SQT registration of both hand banks, the blend-pose program
// a stock clip writes, the mirror swap and the hand pose it produces.
// Usage: skate3_anim_hand_animation_stock ASSET_ROOT
#include "skate3/anim/hand_animation.hpp"
#include "skate3/anim/stock_animation.hpp"
#include <cmath>
#include <cstdio>
#include <string>

using namespace skate3::anim;

namespace {
int failures = 0;
void check(bool ok, const std::string& what) {
    if (!ok) {
        ++failures;
        std::printf("FAIL: %s\n", what.c_str());
    }
}
float angle(const Sqt& a, const Sqt& b) {
    double dot = 0.0;
    for (int i = 0; i < 4; ++i) dot += double(a.rotation[i]) * b.rotation[i];
    return static_cast<float>(2.0 * std::acos(std::min(1.0, std::abs(dot))));
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: %s ASSET_ROOT\n", argv[0]);
        return 2;
    }
    const std::filesystem::path root = argv[1];
    if (!std::filesystem::exists(root / "private/stock/data/anim/SkaterLeftHand.abin") ||
        !std::filesystem::exists(root / "private/stock/data/anim/OnBoard.abin")) {
        std::printf("hand animation stock skipped: stock banks absent\n");
        return 0;
    }
    try {
        auto hands = HandAnimation::load(root);
        for (const auto* hand : {&hands.left(), &hands.right()}) {
            bool in_order = hand->fixed.size() == 62;
            for (std::size_t k = 0; k < hand->fixed_frames.size(); ++k) in_order = in_order && hand->fixed_frames[k] == k;
            check(in_order && hand->bone_names.size() == 17 && hand->rig_tpose.size() == 17,
                  "fixed SQT k is POSES frame k for all 62 ids (" + hand->bone_names.front() + ")");
        }

        const StockAnimation stock(root);
        // PUSHOFF_LEGS: LEFTHAND 0:2 2867:5 8191:0, RIGHTHAND 0:4 2867:7 8191:0.
        auto tree = build_stock_tree(stock.metadata(), "PUSHOFF_LEGS", {});
        const float length = tree.length();
        tree.set_time(length * 0.25f);
        BlendPoseBuffer buffer;
        eval_blend_pose(tree, buffer, stock);
        const auto left = buffer.commands(0);
        check(buffer.stream_count() == 3 && left.size() == 4 && left[0] == (2u << 23) && left[1] == (5u << 23) &&
                  (left[2] >> 30) == 1 && left[3] == 0x8020'0000u,
              "PUSHOFF_LEGS left-hand program at a quarter of the clip");
        const auto pose = set_up_hand_stream(buffer, hands.left().stream, hands.left().fixed, hands.left().rig_tpose);
        check(pose && pose->poses == 2, "left-hand program runs");
        float largest = 0.f;
        if (pose)
            for (std::size_t b = 0; b < pose->pose.size(); ++b) largest = std::max(largest, angle(pose->pose[b], hands.left().rig_tpose[b]));
        std::printf("PUSHOFF_LEGS at 25%%: largest finger rotation away from rig_TPose %.3f rad\n", largest);
        check(largest > 0.05f, "the authored poses bend the fingers away from rig_TPose");

        // A mirrored tree: the left hand reads the RIGHTHAND stream.
        BindPose bind;
        bind.motion = TreeBox(std::move(tree));
        bind.mirror_modes.push_back(2);
        BlendPoseBuffer mirrored;
        eval_blend_pose(PlaybackTree{std::move(bind)}, mirrored, stock);
        check(mirrored.mirrored() && mirrored.stream_index(hands.left().stream) == 1, "mirror routes the left hand to RIGHTHAND");
    } catch (const std::exception& error) {
        std::printf("FAIL %s\n", error.what());
        return 1;
    }
    if (failures) {
        std::printf("%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("hand animation stock: PASS\n");
    return 0;
}
