// Console: list a presentation bank's clip names (optionally only those containing FILTER). Never starts the game.
// Usage: skate3_clip_bank_list BANK.abin [FILTER ...] | BANK.abin --bones
#include "living_world.hpp"
#include <cstdio>

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: %s BANK.abin [FILTER ...]\n", argv[0]); return 2; }
    try {
        const auto bank = std::make_shared<skate3::anim::abin::Bank>(skate3::anim::abin::Bank::load(argv[1]));
        const skate3::anim::AnimationBanks banks{{bank}, {std::filesystem::path(argv[1]).filename().string()}};
        const auto frames = skate3::anim::AnimationFrames::from_banks(banks, skate3::anim::PartCoverage::prefix);
        if (argc >= 3 && std::string_view(argv[2]) == "--bones") { for (const auto& b : frames.bone_names) std::printf("%s\n", b.c_str()); return 0; }
        // --pose NAME: the named pose's local rotation (xyzw) and translation per bone.
        if (argc >= 4 && std::string_view(argv[2]) == "--pose") {
            const skate3::viewer::living_world::ClipBank cb(argv[1], argv[3]);
            const auto& rest = cb.rest_locals();
            for (std::size_t b = 0; b < rest.size() && b < cb.bone_names().size(); ++b)
                std::printf("%s q %.4f %.4f %.4f %.4f t %.4f %.4f %.4f\n", cb.bone_names()[b].c_str(), rest[b].rotation[0], rest[b].rotation[1], rest[b].rotation[2],
                            rest[b].rotation[3], rest[b].translation[0], rest[b].translation[1], rest[b].translation[2]);
            return 0;
        }
        std::size_t n = 0;
        for (const auto name : frames.clip_names()) {
            bool show = argc < 3;
            for (int a = 2; a < argc && !show; ++a) show = std::string_view(name).find(argv[a]) != std::string_view::npos;
            if (show) { std::printf("%.*s\n", int(name.size()), name.data()); ++n; }
        }
        std::printf("%zu of %zu clips\n", n, frames.clip_names().size());
    } catch (const std::exception& e) { std::printf("FAIL %s\n", e.what()); return 1; }
    return 0;
}
