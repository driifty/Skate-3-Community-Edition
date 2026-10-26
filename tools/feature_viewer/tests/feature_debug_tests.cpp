// Headless checks for the feature-viewer line generator (no GPU or window).
#include "feature_debug.hpp"
#include <bit>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace {
using namespace skate3;
using namespace skate3::featureviz;
unsigned checks = 0;
void require(bool ok, const char* why) { ++checks; if (!ok) throw std::runtime_error(why); }
std::size_t count(const std::vector<render::LineVertex>& v, std::uint32_t c) {
    std::size_t n = 0; for (const auto& x : v) n += x.rgba == c; return n / 2;
}
}

int main(int argc, char** argv) {
    try {
        const auto ops = research::reference_feature_candidate();
        // Up-facing triangle (authored normal +Y): corners (0,0,0), (0,0,2), (2,0,0).
        Triangle t; t.points = {Vec3{0, 0, 0}, Vec3{0, 0, 2}, Vec3{2, 0, 0}}; t.has_edges = true; t.one_sided = true;
        t.edges = {0x22, 0x02, 0x41}; // edge0 convex; edge1 concave; vertex2 disabled... byte2 bit6 -> vertex2
        const std::vector<Triangle> tris{t};
        const auto gp = research::build_world_gp_triangles(tris, research::tu3_words::crt_normal_threshold, ops);
        DebugOptions o; o.focus = {0.5f, 0, 0.5f}; o.radius = 5;
        std::vector<render::LineVertex> lines;
        auto s = append_feature_lines(lines, tris, gp, o, ops);
        require(s.triangles == 1 && s.convex_edges == 1 && s.concave_edges == 2 && s.disabled_vertices == 1, "Decoded flags counted");
        require(count(lines, colour::convex) == 1 && count(lines, colour::concave) == 2, "Edges coloured by convex flag");
        require(count(lines, colour::disabled_vertex) == 3, "Disabled vertex drawn as a 3-line marker");
        require(count(lines, colour::gp_normal) == 1 && lines.size() % 2 == 0, "One GP normal line; complete line pairs");
        // Probe straight up: one-sided face accepted, unchanged.
        o.probe.enabled = true;
        o.probe.fixup = {std::bit_cast<std::uint32_t>(-1.f), 0, false,
                         research::tu3_words::initial_face_tolerance, research::tu3_words::initial_face_tolerance};
        lines.clear();
        s = append_feature_lines(lines, tris, gp, o, ops);
        require(s.probed == 1 && s.accepted == 1 && s.paths[static_cast<unsigned>(research::FixupPath::face_one_sided)] == 1,
                "Probe up accepts the one-sided face");
        o.probe.toward = {0, -1, 0}; lines.clear();
        s = append_feature_lines(lines, tris, gp, o, ops);
        require(s.rejected == 1 && count(lines, colour::rejected) == 1, "Probe down rejects the backside");
        o.radius = 0.1f; o.focus = {50, 0, 50}; lines.clear();
        s = append_feature_lines(lines, tris, gp, o, ops);
        require(s.triangles == 0, "Radius selection by centroid distance");
        require(std::fabs(probe_direction(0, 0).y - 1) < 1e-6f && std::fabs(probe_direction(1.5707963f, 0).x - 1) < 1e-6f,
                "Probe direction convention");
        const auto text = describe_triangle(t, gp[0], o.probe, ops);
        require(text.find("edge0 corner0->1 byte=22") != std::string::npos && text.find("vertex2=disabled") != std::string::npos,
                "Description names edge bytes by authored corner order");
        if (argc == 2 && std::filesystem::exists(argv[1])) {
            const auto asset = load_collision_asset(argv[1]);
            const auto all = research::build_world_gp_triangles(asset.triangles, research::tu3_words::crt_normal_threshold, ops);
            DebugOptions u; u.focus = asset.spawn; u.radius = 6; u.probe = o.probe; u.probe.toward = {0, 1, 0};
            std::vector<render::LineVertex> l;
            const auto st = append_feature_lines(l, asset.triangles, all, u, ops);
            require(st.triangles > 0 && l.size() % 2 == 0, "University spawn neighbourhood produces lines");
            std::cout << "SPAWN_FEATURES triangles=" << st.triangles << " convex=" << st.convex_edges << " concave=" << st.concave_edges
                      << " disabled_vertices=" << st.disabled_vertices << " probe_up accepted=" << st.accepted << " bent=" << st.bent
                      << " rejected=" << st.rejected << " lines=" << l.size() / 2 << '\n';
        }
        std::cout << "PASS " << checks << " feature-viewer line checks\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
