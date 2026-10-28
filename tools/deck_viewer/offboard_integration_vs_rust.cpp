// offboard_integration_vs_rust: replays the private Rust reference trace
// (research/private/offboard-ref-stage/integration: read-only skate-core board_pose,
// SkeletonRootFrames / SkeletonBoardFrames, compose_affine / orthonormalize_rotation,
// SkeletonCollisionMode, the camera TrajectoryQuery and BoardWorld, plus verbatim copies of
// skate-game offboard/skeleton_ground/frames.rs and foot_ik_queries.rs) through the deck
// viewer's off-board glue (tools/deck_viewer/offboard_owner.hpp) and requires every output word
// to be bit-identical:
//   BP board_pose set_board_transform, SG prepare_pose, TG the Biped hook targets,
//   CM the driven collision policy, LT the skeleton line tests over the University world.
// Arguments: <trace> <University.skate>. Skips (exit 0) when the trace is absent; the LT
// records are skipped (counted) without the University package.
#include "offboard_owner.hpp"
#include "skate3/assets/skate_map.hpp"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {
namespace obo = skate3::viewer::offboard_owner;
namespace ob = skate3::viewer::reference::offboard;
namespace rf = skate3::viewer::reference;
using Words = std::vector<std::uint32_t>;
using Frame = rf::Frame;

bool parse_line(const std::string& line, std::string& tag, Words& words) {
    words.clear();
    std::size_t at = line.find(' ');
    tag = line.substr(0, at);
    while (at != std::string::npos && at < line.size()) {
        ++at;
        std::uint32_t value = 0;
        std::size_t digits = 0;
        while (at < line.size() && line[at] != ' ') {
            const char c = line[at];
            const std::uint32_t d = c >= '0' && c <= '9' ? static_cast<std::uint32_t>(c - '0')
                                    : c >= 'A' && c <= 'F' ? static_cast<std::uint32_t>(c - 'A' + 10)
                                                           : 99u;
            if (d == 99u) return false;
            value = (value << 4) | d;
            ++digits;
            ++at;
        }
        if (digits) words.push_back(value);
    }
    return true;
}
struct Reader {
    const Words& w;
    std::size_t i = 0;
    std::uint32_t u() {
        if (i >= w.size()) throw std::runtime_error("trace line too short");
        return w[i++];
    }
    float f() { return std::bit_cast<float>(u()); }
    bool b() { return u() != 0u; }
    rf::V4 v() { return {f(), f(), f(), f()}; }
    Frame m() { return {v(), v(), v(), v()}; }
};
struct Writer {
    Words w;
    void u(std::uint32_t x) { w.push_back(x); }
    void f(float x) { w.push_back(std::bit_cast<std::uint32_t>(x)); }
    void b(bool x) { w.push_back(x ? 1u : 0u); }
    void v(const rf::V4& x) { for (const float y : x) f(y); }
    void m(const Frame& x) { for (const auto& c : x) v(c); }
};
struct Totals {
    std::size_t records{}, words{}, mismatched{};
};
// Compare the expected tail of the line (from `start`) with `got`.
void compare(const std::string& tag, std::size_t line, const Words& expected, std::size_t start, const Words& got, Totals& t) {
    ++t.records;
    const std::size_t n = expected.size() - start;
    if (n != got.size()) throw std::runtime_error(tag + " line " + std::to_string(line) + ": " + std::to_string(got.size()) + " words, expected " + std::to_string(n));
    for (std::size_t k = 0; k < n; ++k) {
        ++t.words;
        if (expected[start + k] != got[k]) {
            if (t.mismatched < 8)
                std::printf("MISMATCH %s line %zu word %zu: expected %08X got %08X\n", tag.c_str(), line, k, expected[start + k], got[k]);
            ++t.mismatched;
        }
    }
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::puts("SKIP: no trace argument");
        return 0;
    }
    std::ifstream in(argv[1], std::ios::binary);
    if (!in) {
        std::printf("SKIP: %s absent\n", argv[1]);
        return 0;
    }
    std::optional<ob::board_world::BoardWorld> university;
    if (argc >= 3 && std::filesystem::exists(argv[2])) {
        const auto map = skate3::assets::load_skate_map(argv[2]);
        const auto rwcm = std::find_if(map.extensions.begin(), map.extensions.end(),
                                       [](const auto& e) { return std::string_view(e.tag.data(), 4) == "RWCM" && e.schema == 1; });
        if (rwcm == map.extensions.end()) throw std::runtime_error("University package has no RWCM archive");
        university.emplace(ob::board_world::retail_collision_world(skate3::decode_rwcmset(rwcm->payload)));
    } else {
        std::puts("University package absent: LT records skipped");
    }
    std::map<std::string, Totals> totals;
    std::size_t skipped = 0;
    std::string line, tag;
    Words words;
    std::size_t number = 0;
    try {
        while (std::getline(in, line)) {
            ++number;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) continue;
            if (!parse_line(line, tag, words)) throw std::runtime_error("malformed trace line " + std::to_string(number));
            Reader r{words};
            Writer w;
            if (tag == "BP") {
                std::array<skate3::research::BodyWords, 7> bodies{};
                std::array<skate3::research::InertiaWords, 7> inertias{};
                skate3::research::BodyWords hook{};
                for (auto& b : bodies) for (auto& x : b) x = r.u();
                for (auto& i : inertias) for (auto& x : i) x = r.u();
                for (auto& x : hook) x = r.u();
                const Frame requested = r.m();
                std::array<skate3::research::BodyWords*, 7> bp{};
                std::array<const skate3::research::InertiaWords*, 7> ip{};
                for (std::size_t i = 0; i < 7; ++i) { bp[i] = &bodies[i]; ip[i] = &inertias[i]; }
                obo::board_pose::set_board_transform(bp, ip, &hook, {requested[0], requested[1], requested[2], requested[3]});
                for (const auto& b : bodies) for (const auto x : b) w.u(x);
                for (const auto x : hook) w.u(x);
                compare(tag, number, words, r.i, w.w, totals[tag]);
            } else if (tag == "SG") {
                rf::SkeletonRootFrames roots;
                roots.animation_to_world = r.m();
                roots.world_to_animation = r.m();
                roots.initialize_heading = r.b();
                skate3::viewer::wipeout_owner::ComLift lift;
                lift.lift_height = r.f();
                const Frame animation_board = r.m(), mapped = r.m();
                Frame retained = r.m();
                const Frame world = r.m();
                const rf::V4 com = r.v();
                const std::uint32_t flags_2476 = r.u(), flags_2484 = r.u();
                std::uint32_t flags_2468 = r.u();
                const Frame skate_root = rf::compose_affine(roots.animation_to_world, animation_board); // 82BDEE08 (biped_targets)
                const Frame target = obo::prepare_pose(roots, lift, mapped, retained, world, com, flags_2476, flags_2484, flags_2468);
                w.m(skate_root);
                w.m(lift.com_frame);
                w.m(lift.lifted_com_frame);
                w.f(lift.lift_height);
                w.m(target);
                w.m(roots.animation_to_world);
                w.m(roots.world_to_animation);
                w.b(roots.initialize_heading);
                w.m(retained);
                w.u(flags_2468);
                compare(tag, number, words, r.i, w.w, totals[tag]);
            } else if (tag == "TG") {
                const Frame root = r.m(), hips = r.m(), skate_root = r.m();
                obo::Owner* none = nullptr;
                (void)none;
                const Frame hips_world = rf::compose_affine(root, hips);
                const auto a = obo::board_pose::orthonormalize_rotation({hips_world[0], hips_world[1], hips_world[2], hips_world[3]});
                const auto b = obo::board_pose::orthonormalize_rotation({skate_root[0], skate_root[1], skate_root[2], skate_root[3]});
                for (const auto& c : a) w.v(c);
                for (const auto& c : b) w.v(c);
                compare(tag, number, words, r.i, w.w, totals[tag]);
            } else if (tag == "CM") {
                const std::uint32_t count = r.u();
                for (std::uint32_t k = 0; k < count; ++k) {
                    const std::uint32_t mode = r.u();
                    w.u(mode);
                    const auto p = obo::driven_policy(mode);
                    w.u(p.assembly_group);
                    w.b(p.partial_ragdoll);
                    for (std::size_t part = 0; part < 26; ++part) {
                        const bool enabled = p.enabled ? (*p.enabled)[part] : (part > 0 && part < 24);
                        w.b(enabled);
                        w.u(p.groups[part] != 0 ? p.groups[part] : p.assembly_group);
                    }
                    // the trace interleaves (mode, outputs) per step; re-read the expected words below
                    r.i += 2 + 26 * 2;
                }
                compare(tag, number, words, 1, w.w, totals[tag]);
            } else if (tag == "LT") {
                if (!university) { ++skipped; continue; }
                const rf::V4 start = r.v(), velocity = r.v();
                const auto hit = obo::skeleton_line_test(*university, start, velocity);
                w.v(hit.position);
                w.v(hit.normal);
                w.u(hit.surface);
                w.b(hit.valid);
                compare(tag, number, words, r.i, w.w, totals[tag]);
            } else {
                throw std::runtime_error("unknown trace tag " + tag);
            }
        }
    } catch (const std::exception& e) {
        std::printf("FAIL: %s\n", e.what());
        return 1;
    }
    std::size_t mismatched = 0, records = 0, all = 0;
    for (const auto& [name, t] : totals) {
        std::printf("%s records %zu words %zu mismatched %zu\n", name.c_str(), t.records, t.words, t.mismatched);
        mismatched += t.mismatched;
        records += t.records;
        all += t.words;
    }
    std::printf("offboard integration: %zu records, %zu words, %zu mismatched, %zu skipped\n", records, all, mismatched, skipped);
    return mismatched == 0 ? 0 : 1;
}
