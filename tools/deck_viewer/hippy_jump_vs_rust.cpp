// hippy_jump_vs_rust (==== hippy ====): replays the private Rust reference trace
// (research/private/hippy-ref-stage: read-only skate-core) and requires every output word to be
// bit-identical.
//   F: one ProcessAnimAttributes 82BDA0D0 jump pass (skate-core process_attributes::process over
//      kind-0 jump / PrepareJump / MinJump / TrickHeight / JumpHeightOverride / HippyJumping
//      attributes) through research::process_jump_attributes, including the suffix's HippyJumping
//      strength (the LandingOnDeck 503 hippy strength) and the JumpHeightOverride cache. The
//      HippyJumping flag is this pass's kind-0 HippyJumping attribute, as graph_skater's
//      off-board attribute subset publishes Processed2480 bit 12.
//   E: LandingOnDeck 503 State::enter (82D4D418, the hippy jump velocity 82D79F00) on the viewer's
//      dumped Entry (`--hippy-trace` HIPPY_REF E).
//   U: each dumped 503 update: the manager's elapsed / position (82D794A0), Skeleton 82BE0858
//      update_root on the dumped old root and the world targets of parts 15 / 19 / 23; the viewer's
//      own dumped position / new root must equal them too.
// Arguments: <trace>. Skips (exit 0) when the trace is absent.
#include "offboard_air.hpp"
#include "skate3/ollie_graph.hpp"
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace {
namespace ob = skate3::viewer::reference::offboard;
namespace ref = skate3::viewer::reference;
using ob::Frame;
using ob::Vector;
using Words = std::vector<std::uint32_t>;

struct Reader {
    const Words& w;
    std::size_t at = 0;
    std::uint32_t u() {
        if (at >= w.size()) throw std::runtime_error("trace line too short");
        return w[at++];
    }
    float f() { return std::bit_cast<float>(u()); }
    Vector v() { return {f(), f(), f(), f()}; }
    Frame m() { return {v(), v(), v(), v()}; }
};
struct Writer {
    Words w;
    void u(std::uint32_t x) { w.push_back(x); }
    void f(float x) { w.push_back(std::bit_cast<std::uint32_t>(x)); }
    void v(const Vector& x) { for (const float c : x) f(c); }
    void m(const Frame& x) { for (const auto& c : x) v(c); }
};
// The measurement the harness prints: plain ((dx*ux)+(dy*uy))+(dz*uz) against the deck's up column.
float height(const Frame& deck, const Vector& p) {
    const float d0 = p[0] - deck[3][0], d1 = p[1] - deck[3][1], d2 = p[2] - deck[3][2];
    return ((d0 * deck[1][0]) + (d1 * deck[1][1])) + (d2 * deck[1][2]);
}
constexpr const char* kNames[6] = {"jump", "PrepareJump", "MinJump", "TrickHeight", "JumpHeightOverride", "HippyJumping"};
struct Totals { std::size_t records = 0, words = 0, mismatches = 0; };
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) { std::puts("SKIP: no trace argument"); return 0; }
    std::ifstream in(argv[1], std::ios::binary);
    if (!in) { std::printf("SKIP: %s absent\n", argv[1]); return 0; }
    std::map<std::string, Totals> totals;
    ob::landing_deck::Manager manager{};
    ob::landing_state::State state{};
    std::size_t number = 0, viewer_mismatches = 0;
    std::string line;
    try {
        while (std::getline(in, line)) {
            ++number;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty() || line[0] == '#') continue;
            std::istringstream s(line);
            std::string tag, hex;
            s >> tag;
            Words words;
            while (s >> hex) words.push_back(static_cast<std::uint32_t>(std::stoul(hex, nullptr, 16)));
            Reader r{words};
            Writer w;
            Words expected;
            if (tag == "F") {
                const std::uint32_t n = r.u();
                std::vector<skate3::research::AnimationAttribute> attributes;
                bool hippy = false;
                for (std::uint32_t i = 0; i < n; ++i) {
                    const std::uint32_t id = r.u();
                    if (id >= 6) throw std::runtime_error("bad attribute id");
                    skate3::research::AnimationAttribute a;
                    a.name = skate3::research::encode_attribute_name(kNames[id]);
                    a.kind = 0;
                    a.status = 6;
                    a.payload[0] = r.u();
                    attributes.push_back(a);
                    hippy = hippy || id == 5;
                }
                skate3::research::TrickHeightSettings settings{};
                settings.select_jump_extremes = r.u() != 0;
                settings.low_jump_threshold = r.f();
                settings.high_jump_threshold = r.f();
                settings.allow_height_override = r.u() != 0;
                const bool active = r.u() != 0;
                const float value = r.f();
                std::optional<float> cache;
                if (active) cache = value;
                const auto j = skate3::research::process_jump_attributes(attributes, cache, settings, hippy);
                w.f(j.jump_strength);
                w.u((j.jump ? 0x400000u : 0u) | (j.prepare_jump ? 0x200000u : 0u));
                w.u(cache ? 1u : 0u);
                w.f(cache.value_or(0.f));
            } else if (tag == "E") {
                const std::uint32_t category = r.u(), flags_2468 = r.u(), flags_2476 = r.u(), flags_2480 = r.u();
                (void)flags_2468;
                const float strength = r.f();
                const Frame deck = r.m();
                const Vector position = r.v(), velocity = r.v(), board_velocity = r.v(), up = r.v();
                const Frame hips = r.m();
                const Vector right = r.v();
                (void)r.m(); // the roots at Enter (context only)
                state.enter(manager, ob::landing_state::Entry{category, (flags_2480 & 0x1000u) != 0, strength, deck[3], position, velocity,
                                                              board_velocity, up, hips[1], right, (flags_2476 & 4u) != 0});
                const auto& t = manager.trajectory_32;
                w.v(t.position); w.v(t.velocity); w.v(t.acceleration); w.f(t.duration);
                w.f(state.transition_angle);
                w.u(static_cast<std::uint32_t>(state.takeoff_frames));
                w.u(manager.force_257 ? 1u : 0u);
                w.u(state.hippy ? 1u : 0u);
            } else if (tag == "U") {
                const Frame old = r.m();
                const Vector viewer_position = r.v();
                const float spin = r.f();
                const bool reversed = (r.u() & 4u) != 0;
                const Vector local_com = r.v();
                const std::array<Vector, 3> parts{r.v(), r.v(), r.v()};
                const Frame deck = r.m();
                const Frame viewer_root = r.m();
                manager.elapsed_160 += ob::landing_deck::STEP;
                const Vector position = manager.trajectory_32.position_at(manager.elapsed_160);
                ref::SkeletonRootFrames roots;
                roots.animation_to_world = old;
                ob::skeleton_landing_on_board::update_root(roots, position, local_com, spin, std::nullopt, reversed);
                const Frame& root = roots.animation_to_world;
                w.v(position); w.f(manager.elapsed_160); w.m(root);
                std::array<Vector, 3> targets{};
                for (std::size_t i = 0; i < 3; ++i) { targets[i] = ref::transform_point(root, parts[i]); w.v(targets[i]); }
                for (const auto& t : targets) w.f(height(deck, t));
                Writer viewer;
                viewer.v(viewer_position); viewer.m(viewer_root);
                Words mine(w.w.begin(), w.w.begin() + 4);
                mine.insert(mine.end(), w.w.begin() + 5, w.w.begin() + 21);
                if (mine != viewer.w) ++viewer_mismatches;
            } else {
                throw std::runtime_error("unknown trace tag " + tag + " on line " + std::to_string(number));
            }
            expected.assign(words.begin() + static_cast<std::ptrdiff_t>(r.at), words.end());
            auto& total = totals[tag];
            ++total.records;
            total.words += expected.size();
            if (w.w.size() != expected.size()) {
                ++total.mismatches;
                std::printf("line %zu (%s): %zu output words, expected %zu\n", number, tag.c_str(), w.w.size(), expected.size());
                continue;
            }
            for (std::size_t i = 0; i < expected.size(); ++i)
                if (w.w[i] != expected[i]) {
                    if (total.mismatches < 20)
                        std::printf("line %zu (%s) word %zu: %08X, expected %08X\n", number, tag.c_str(), i, w.w[i], expected[i]);
                    ++total.mismatches;
                }
        }
    } catch (const std::exception& e) {
        std::printf("FAIL: %s\n", e.what());
        return 1;
    }
    std::size_t mismatches = viewer_mismatches;
    for (const auto& [tag, t] : totals) {
        std::printf("%s: %zu records, %zu words, %zu mismatches\n", tag.c_str(), t.records, t.words, t.mismatches);
        mismatches += t.mismatches;
    }
    std::printf("viewer-dumped 503 position / root vs the replay: %zu mismatching updates\n", viewer_mismatches);
    if (totals["F"].records == 0 || totals["U"].records == 0) {
        std::puts("FAIL: the trace has no F or U records");
        return 1;
    }
    if (mismatches) { std::printf("FAIL: %zu mismatches\n", mismatches); return 1; }
    std::puts("PASS");
    return 0;
}
