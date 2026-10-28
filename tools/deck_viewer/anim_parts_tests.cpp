// Word-exact check of the runtime animation -> physical-part path against the
// Rust reference export S3POSE03 (tools/ollie_pose_export): VBR two-key
// sampling at k/60 s, RIG_TPOSE add (motion operand A), hierarchy with the
// detached trajectory parent, then the 24-part mapping. The physics frames use
// the Rust host policy here because the export ran the Rust arithmetic.
// Usage: skate3_anim_parts_tests ASSET_ROOT PROFILE.s3skel POSES.s3pose
#include "anim_parts.hpp"
#include "skate3/anim/stock_animation.hpp"
#include "skate3/animation_pose.hpp"
#include <cstdio>

using namespace skate3;
int main(int argc, char** argv) {
    try {
        if (argc != 4) throw std::runtime_error("usage: ASSET_ROOT PROFILE.s3skel POSES.s3pose");
        const anim::StockAnimation stock(argv[1]);
        const auto profile = research::SkaterProfile::read(argv[2]);
        const auto library = research::AnimationPoseLibrary::read(argv[3]);
        const auto parts_map = research::AnimationPartMap::build(profile, stock.frames().bone_names, research::rust_policy_skater_spawn_candidate());
        const anim::PoseEvaluator evaluator(stock, anim::KeySampling::VbrBlockBoundary);
        const auto& reference_words = stock.named_pose("RIG_TPOSE");
        std::size_t words = 0, exact = 0, samples = 0;
        for (const auto& [name, clip] : library.clips) {
            const auto& source = stock.clip(name);
            for (std::size_t k = 0; k < clip.frames.size(); ++k) {
                if (!clip.frames[k].parts) throw std::runtime_error("S3POSE03 PARTS missing for " + name);
                anim::Pose pose = evaluator.sample_clip(source, static_cast<float>(k) / 60.f);
                for (std::size_t b = 0; b < pose.size(); ++b) pose[b] = anim::add(pose[b], anim::sqt_from_words(reference_words[b]), true);
                const auto parts = parts_map.map(evaluator.hierarchy(pose));
                for (std::size_t p = 0; p < 24; ++p)
                    for (std::size_t w = 0; w < 16; ++w, ++words) exact += parts[p][w] == (*clip.frames[k].parts)[p][w];
                ++samples;
            }
        }
        std::printf("ANIM_PARTS clips %zu samples %zu words %zu exact %zu\n", library.clips.size(), samples, words, exact);
        return words == exact ? 0 : 1;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "ANIM_PARTS_ERROR %s\n", e.what());
        return 2;
    }
}
