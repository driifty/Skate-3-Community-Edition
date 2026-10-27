// PhaseBlend packed-job slot 82D24F38 (DIAGNOSTIC; research/ANIMATION_GRAPH.md):
// fixed 0.3..0.7 window, blend weight t, the end-shaped value only gates
// which children are evaluated, right child + blend need weight > 0. Pose
// evaluation uses the immediate slot 82D24D80 (the default, as the reference).
#include "skate3/anim/playback_tree.hpp"
#include <bit>
#include <cmath>
#include <cstdio>

using namespace skate3::anim;
namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL %s\n", what);
        ++failures;
    }
}
PhaseBlend blend_at(float weight) {
    std::vector<PlaybackTree> children;
    children.push_back(PlaybackTree{ClipNode{"LEFT", PlaybackClip(31.f, 30.f, 1.f, 0, {})}});
    children.push_back(PlaybackTree{ClipNode{"RIGHT", PlaybackClip(31.f, 30.f, 1.f, 0, {})}});
    PhaseBlend p(encode_name("X"), std::move(children));
    p.weight = weight; // order {0,1}: left is the first ordered child, right the last
    return p;
}
std::vector<PoseCommand> run(float weight, bool immediate = false) {
    auto p = blend_at(weight);
    std::vector<PoseCommand> out;
    p.evaluate({std::bit_cast<float>(0x3dcccccdu), true, !immediate}, true, out);
    return out;
}
float t_of(float w) {
    const float lower = 0.3f - w >= 0.f ? 0.3f : w;
    const float clamped = 0.7f - lower >= 0.f ? lower : 0.7f;
    return (clamped - 0.3f) * std::bit_cast<float>(0x40200001u);
}
} // namespace

int main() {
    auto c = run(0.f);
    check(c.size() == 1 && c[0].name == "LEFT", "weight 0: left only, no blend");
    c = run(0.1f);
    check(c.size() == 3 && c[0].name == "LEFT" && c[1].name == "RIGHT" && c[2].kind == PoseCommand::Kind::Blend && c[2].weight == 0.f,
          "weight below window: both children, blend weight t = 0");
    c = run(0.5f);
    check(c.size() == 3 && c[2].weight == t_of(0.5f), "mid window: blend weight is the rescaled t");
    c = run(0.6f);
    check(c.size() == 3 && c[2].weight == t_of(0.6f) && std::fabs(c[2].weight - 0.75f) < 1e-6f, "w 0.6 -> t 0.75");
    c = run(0.9f);
    check(c.size() == 1 && c[0].name == "RIGHT", "above window: end gate reaches 1, right only");
    // The default immediate slot 82D24D80 blends with the end-shaped weight.
    c = run(0.6f, true);
    check(c.size() == 3 && c[2].weight != t_of(0.6f), "immediate slot blends with the end-shaped weight");
    if (failures) std::printf("%d failures\n", failures);
    else std::printf("phase blend packed slot: all passed\n");
    return failures ? 1 : 0;
}
