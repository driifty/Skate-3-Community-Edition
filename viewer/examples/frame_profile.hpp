// HOST diagnostic: per-section wall-clock time of the deck viewer's frame (SKATE3_FRAME_PROFILE=1 prints one line per second).
// Not a TU3 feature; it only measures. Sections are accumulated with Scope and reported by report().
#pragma once
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace skate3::viewer::frame_profile {
enum Section : unsigned { frame, ticks, control_tick, graph_tick, grind_query, graph_core, game_owner, go_pre, go_offboard_in, go_post_input, go_select, go_update, go_biped_update, go_biped_drives, go_biped_finish, fg_grab, fg_toolkit, fg_geometry, line_candidates, mesh_query, geo_edges, geo_lines, go_post, lab_tick, post_lab, pool_contacts, prop_tick, prop_fade, prop_rebuild, particles, audio, camera_tick, render, count };
inline constexpr std::array<const char*, count> kNames{"frame", "ticks", "control_tick", "graph_tick", "grind_query", "graph_core", "game_owner", "go_pre", "go_offboard_in", "go_post_input", "go_select", "go_update", "go_biped_update", "go_biped_drives", "go_biped_finish", "fg_grab", "fg_toolkit", "fg_geometry", "line_candidates", "mesh_query", "geo_edges", "geo_lines", "go_post", "lab_tick", "post_lab", "pool_contacts",
                                                       "prop_tick", "prop_fade", "prop_rebuild", "particles", "audio", "camera_tick", "render"};
inline bool enabled() {
    static const bool on = [] {
        char* e = nullptr;
        std::size_t len = 0;
        bool v = false;
        if (_dupenv_s(&e, &len, "SKATE3_FRAME_PROFILE") == 0 && e != nullptr && std::string_view(e) != "0") v = true;
        std::free(e);
        return v;
    }();
    return on;
}
inline std::array<double, count> total_ms{};
inline std::array<double, count> max_ms{};
inline std::array<unsigned, count> calls{};
struct Scope {
    Section s;
    std::chrono::steady_clock::time_point t0;
    explicit Scope(Section section) : s(section), t0(enabled() ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{}) {}
    ~Scope() {
        if (!enabled()) return;
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        total_ms[s] += ms;
        if (ms > max_ms[s]) max_ms[s] = ms;
        ++calls[s];
    }
};
// Once a second: the mean and worst milliseconds per frame of every section, then reset.
inline void report() {
    if (!enabled()) return;
    static auto last = std::chrono::steady_clock::now();
    const auto now = std::chrono::steady_clock::now();
    if (now - last < std::chrono::seconds(1)) return;
    last = now;
    const unsigned frames = calls[frame] ? calls[frame] : 1u;
    std::printf("FRAME_PROFILE %u frames:", calls[frame]);
    for (unsigned i = 0; i < count; ++i)
        std::printf(" %s %.2f/%.1f (x%u)", kNames[i], total_ms[i] / frames, max_ms[i], calls[i]);
    std::printf("  [ms per frame / worst call]\n");
    total_ms.fill(0.0);
    max_ms.fill(0.0);
    calls.fill(0u);
}
// The accumulated totals (no reset), for the headless --script-input runs: ms per call / calls / total ms.
inline void dump(const char* label) {
    if (!enabled()) return;
    std::printf("FRAME_PROFILE_TOTALS %s:", label);
    for (unsigned i = 0; i < count; ++i) if (calls[i]) std::printf(" %s %.3f x%u (%.0f ms)", kNames[i], total_ms[i] / calls[i], calls[i], total_ms[i]);
    std::printf("\n");
}
} // namespace skate3::viewer::frame_profile
