// challenge_ai_lines.hpp route builder on the user's retail data (never committed): the follow-the-leader chain of every FTL challenge.
// Expected chain sizes (research/follow_mission_animation/21 L-16): ftl_univ_01 5, ftl_univ_02 7, ftl_univ_03 9 (one path is a twin take),
// ftl_indu_01 7 (the 2 m join radius gave 1), ftl_indu_02 2 (the other four paths belong to another skater profile), ftl_dwtn_01 21 (2 m gave 4).
// Usage: skate3_challenge_route_tests GAME_BIG_DIR   (exit 0 + SKIP when miscload.big is absent)
#include "challenge_ai_lines.hpp"

#include <cstdio>
#include <filesystem>

int main(int argc, char** argv) {
    if (argc < 2 || !std::filesystem::exists(std::filesystem::path(argv[1]) / "miscload.big")) {
        std::printf("challenge route test skipped: miscload.big absent\n");
        return 0;
    }
    struct Case { const char* id; std::size_t paths, route; };
    const Case cases[] = {{"ftl_univ_01", 5, 5}, {"ftl_univ_02", 7, 7}, {"ftl_univ_03", 10, 9}, {"ftl_indu_01", 7, 7}, {"ftl_indu_02", 6, 2}, {"ftl_dwtn_01", 21, 21}};
    int failures = 0;
    for (const auto& c : cases) {
        const auto lines = skate3::viewer::living_world::load_challenge_lines(argv[1], c.id);
        if (!lines) { std::printf("FAIL %s: no lines\n", c.id); ++failures; continue; }
        float seconds = 0.f;
        for (const auto i : lines->route) seconds += lines->lines.paths[i].seconds();
        std::printf("%s: %zu paths, route %zu paths, %.1f s\n", c.id, lines->lines.paths.size(), lines->route.size(), seconds);
        if (lines->lines.paths.size() != c.paths || lines->route.size() != c.route) { std::printf("FAIL %s: expected %zu / %zu\n", c.id, c.paths, c.route); ++failures; }
    }
    return failures ? 1 : 0;
}
