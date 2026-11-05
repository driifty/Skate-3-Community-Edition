#include "../../viewer/src/grain_audio_assets.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: skate3_grain_audio_assets_tests <db.big> <decoded-grains-dir>\n");
        return 2;
    }
    auto check = [](bool ok, const char* message) {
        if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
    };
    std::fprintf(stderr, "loading retail audio attributes\n");
    skate3::viewer::audio::GrainAudioAssets assets;
    try {
        assets = skate3::viewer::audio::load_grain_audio_assets(argv[1], argv[2]);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "loader error: %s\n", e.what());
        return 1;
    }
    std::fprintf(stderr, "loaded %zu material rows and %zu playable grain collections\n", assets.surface_map.size(), assets.surfaces.size() - 1);
    check(assets.surface_map.size() == 95, "retail AudioSurfaceMap has 95 rows");
    check(assets.surfaces.size() == 14, "retail grain tuning has 13 shipped rolling members and default");
    check(assets.unresolved_members.size() == 1 && assets.unresolved_members.front() == "wood_ply_soft",
          "the stale wood_ply_soft collection is reported without inventing a source");
    for (const auto& [name, surface] : assets.surfaces) {
        if (name == "default") continue;
        check(surface.pcm && surface.pcm->rate >= 44100, "each grain tuning resolves to decoded retail PCM");
        check(surface.max_kmh > 0.f, "each grain tuning has a positive speed range");
    }
    using namespace skate3::viewer::audio;
    const auto asphalt = assets.rolling_surface(2, false); // tag 2 -> material 1 -> rolling surface 1
    check(asphalt.asset && asphalt.asset->grain_file.find("asphalt_rough_hard") != std::string::npos,
          "surface tag resolves through the retail map to hard asphalt grain");
    check(asphalt.slots == std::array<unsigned,2>{0,1} && !asphalt.use_default_tuning,
          "hard asphalt binds the recovered A/B owner slots");
    const auto soft = assets.rolling_surface(2, true);
    check(soft.asset && soft.asset->grain_file.find("asphalt_rough_soft") != std::string::npos &&
          soft.slots == std::array<unsigned,2>{14,15}, "soft asphalt binds its recovered A/B owner slots");
    const auto wood = assets.rolling_surface(6, false); // tag 6 -> material 5 -> rolling surface 5
    check(wood.asset && wood.asset->grain_file.find("wood_ramp_hard") != std::string::npos,
          "wood tag resolves through the retail map to wood-ramp grain");
    const auto no_grain = assets.rolling_surface(10, false); // rolling surface 7
    check(!no_grain.asset, "Class_rolling surface does not bind the grain player");
    std::puts("PASS: retail Grain tuning, AudioSurfaceMap, and decoded source binding");
}
