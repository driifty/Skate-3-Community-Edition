// foot_ik_vs_rust: replays the private Rust reference trace
// (research/private/foot-ik-ref-stage, built from the read-only skate-core
// animation/foot_ik: FootIkState::update over several updates per case, the
// two-bone solve, matrix interpolation and the general inverse) through
// tools/deck_viewer/foot_ik.hpp and requires every output word to be
// bit-identical. Skips (exit 0) when the trace is absent.
#include "foot_ik.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace {
namespace ik = skate3::viewer::reference::foot_ik;
using Words = std::vector<std::uint32_t>;

struct Reader {
    const Words& w;
    std::size_t i = 0;
    std::uint32_t u() {
        if (i >= w.size()) throw std::runtime_error("trace line too short");
        return w[i++];
    }
    float f() { return std::bit_cast<float>(u()); }
    bool b() { return u() != 0u; }
    ik::V4 v() { return {f(), f(), f(), f()}; }
    ik::Frame t() { return {v(), v(), v(), v()}; }
};
struct Writer {
    Words w;
    void u(std::uint32_t x) { w.push_back(x); }
    void f(float x) { w.push_back(std::bit_cast<std::uint32_t>(x)); }
    void b(bool x) { w.push_back(x ? 1u : 0u); }
    void v(const ik::V4& x) { for (const float y : x) f(y); }
    void t(const ik::Frame& x) { for (const auto& c : x) v(c); }
};
std::uint32_t mode_word(ik::Mode m) {
    return m == ik::Mode::disabled ? 0u : m == ik::Mode::on_deck ? 1u : m == ik::Mode::external ? 2u : 3u;
}

struct Totals {
    std::size_t lines = 0, words = 0, mismatched_words = 0, mismatched_lines = 0;
    std::string first;
};
void compare(Totals& totals, const char* tag, std::size_t line, const Words& expected, const Words& actual) {
    ++totals.lines;
    totals.words += expected.size();
    std::size_t bad = expected.size() == actual.size() ? 0 : 1;
    std::size_t first = expected.size();
    for (std::size_t i = 0; i < std::min(expected.size(), actual.size()); ++i)
        if (expected[i] != actual[i]) {
            ++bad;
            if (first == expected.size()) first = i;
        }
    if (bad) {
        totals.mismatched_words += bad;
        ++totals.mismatched_lines;
        if (totals.first.empty()) {
            char text[200];
            std::snprintf(text, sizeof text, "%s line %zu word %zu: expected %08X, got %08X (sizes %zu / %zu)", tag, line, first,
                          first < expected.size() ? expected[first] : 0u, first < actual.size() ? actual[first] : 0u, expected.size(),
                          actual.size());
            totals.first = text;
        }
    }
}
} // namespace

int vs_rust(const std::filesystem::path& trace) {
    std::ifstream in(trace);
    if (!in) {
        std::printf("SKIP: %s absent\n", trace.string().c_str());
        return 0;
    }
    std::map<std::string, Totals> totals;
    std::optional<ik::Geometry> geometry;
    ik::Settings settings;
    ik::FootIkState state;
    Words pending_update;
    bool have_update = false;
    std::string line;
    std::size_t number = 0;
    while (std::getline(in, line)) {
        ++number;
        std::istringstream stream(line);
        std::string tag, word;
        stream >> tag;
        Words w;
        while (stream >> word) w.push_back(static_cast<std::uint32_t>(std::stoul(word, nullptr, 16)));
        Reader r{w};
        if (tag == "G") {
            std::array<int, 24> parents{};
            for (auto& p : parents) p = static_cast<std::int32_t>(r.u());
            std::array<ik::Frame, 24> frames{};
            for (auto& f : frames) f = r.t();
            geometry = ik::Geometry::make(parents, frames);
            state = ik::FootIkState{};
        } else if (tag == "S") {
            settings = ik::Settings{};
            settings.angle_limits = {r.f(), r.f()};
            settings.blend.hand_inner_padding = r.v();
            settings.blend.hand_outer_padding = r.v();
            settings.blend.external_blend_step = r.f();
            settings.blend.board_blend_step = r.f();
            settings.post_ik_padding = r.v();
            settings.contact_bounds = r.v();
            settings.foot_on_deck_padding = r.v();
            settings.wipeout_feet_offset = r.f();
            settings.deck_half_width = r.f();
            settings.deck_half_length = r.f();
            settings.deck_total_half_length = r.f();
            settings.deck_front_angle_degrees = r.f();
        } else if (tag == "U") {
            pending_update = w;
            have_update = true;
        } else if (tag == "R") {
            if (!have_update || !geometry) throw std::runtime_error("R without U / G");
            have_update = false;
            Reader u{pending_update};
            ik::UpdateInput input;
            input.flags_2468 = u.u();
            input.flags_2472 = u.u();
            input.flags_2480 = u.u();
            state.enable_feet(u.b());
            for (std::size_t limb = 0; limb < 4; ++limb) {
                const std::uint32_t mask = u.u();
                const float blend = u.f();
                const ik::V4 world = u.v(), animation = u.v(), normal = u.v();
                const bool normal_set = u.b();
                const float normal_blend = u.f();
                auto& s = state.limbs[limb];
                if (mask & 1u) s.external_target_set = true;
                if (mask & 2u) s.local_target_set = true;
                if (mask & 3u) s.target_blend = blend;
                auto& e = state.external_targets[limb];
                if (mask & 4u) e.world_position = world;
                if (mask & 8u) e.animation_position = animation;
                if (mask & 16u) {
                    e.normal = normal;
                    e.normal_set = normal_set;
                    e.normal_blend = normal_blend;
                }
            }
            input.animation_to_world = u.t();
            input.world_to_animation = u.t();
            input.physical_board = u.t();
            input.contact_board = u.t();
            input.inverse_contact_board = u.t();
            std::array<ik::Frame, 24> animation{}, original{};
            for (auto& f : animation) f = u.t();
            for (auto& f : original) f = u.t();
            for (auto& f : input.targets) f = u.t();
            input.animation = &animation;
            input.original_animation = &original;
            input.hips_world_position = u.v();
            input.toe_contact_normal = input.hips_world_position; // the Rust reference's operand (see foot_ik.hpp 82BEFC80)
            input.contact_bone = static_cast<std::int32_t>(u.u());
            input.foot_bones = {static_cast<std::int64_t>(u.u()), static_cast<std::int64_t>(u.u())};
            for (auto& c : input.current_contacts) {
                const bool present = u.b();
                const ik::V4 p = u.v();
                c = present ? std::optional<ik::V4>(p) : std::nullopt;
            }
            auto drives = animation;
            const auto updated = state.update(input, *geometry, settings, drives);
            Writer o;
            for (const bool x : updated) o.b(x);
            for (const auto& t : drives) o.t(t);
            for (std::size_t limb = 0; limb < 4; ++limb) {
                const auto& s = state.limbs[limb];
                o.u(mode_word(s.mode));
                o.f(s.board_blend);
                o.f(s.external_blend);
                o.f(s.target_blend);
                o.v(s.external_target_local_delta);
                o.v(s.part_position);
                const auto& f = state.frames[limb];
                o.t(f.world);
                o.t(f.external_world);
                o.t(f.board);
                o.t(f.parent_world);
                o.t(f.external_parent_world);
                o.t(f.parent_board);
                o.b(f.within_contact_bounds);
                const auto& e = state.external_targets[limb];
                o.v(e.world_position);
                o.v(e.animation_position);
                o.f(e.normal_blend);
            }
            for (const auto& c : state.contacts.feet) {
                o.u(c.query_state);
                o.v(c.position);
                o.f(c.desired_offset);
                o.f(c.offset);
            }
            o.b(state.contacts.support_failed);
            o.b(state.contacts.support_failed_this_update);
            compare(totals["update"], "R", number, w, o.w);
            // PostWipeoutCheck's tail clears the per-update setters (as the harness does).
            for (std::size_t limb = 0; limb < 4; ++limb) {
                state.external_targets[limb].normal_set = false;
                state.limbs[limb].external_target_set = false;
                state.limbs[limb].local_target_set = false;
            }
        } else if (tag == "T") {
            const ik::V4 root = r.v(), middle = r.v(), end = r.v();
            ik::V4 target = r.v();
            const ik::AngleLimits limits{r.f(), r.f()};
            const bool override_maximum = r.b();
            const std::uint32_t budget = r.u();
            ik::V4 solved{};
            const auto result = ik::two_bone_solve(root, middle, end, solved, target, limits, override_maximum, budget);
            Writer o;
            o.u(result == ik::SolveResult::solved ? 0u : result == ik::SolveResult::extended ? 1u : 2u);
            o.v(solved);
            o.v(target);
            compare(totals["two_bone"], "T", number, Words(w.begin() + static_cast<std::ptrdiff_t>(r.i), w.end()), o.w);
        } else if (tag == "I") {
            const ik::Frame a = r.t(), b = r.t();
            const float weight = r.f();
            const std::size_t outputs = r.i;
            Reader skip{w, outputs + 16 + 1 + 16};
            const ik::Frame affine = skip.t();
            Writer o;
            const auto [frame, remaining] = ik::interpolate(a, b, weight);
            o.t(frame);
            o.f(remaining);
            o.t(ik::interpolate_affine(a, b, weight));
            o.t(affine);
            o.t(ik::inverse_affine(affine));
            compare(totals["interpolate"], "I", number, Words(w.begin() + static_cast<std::ptrdiff_t>(outputs), w.end()), o.w);
        }
    }
    bool ok = true;
    for (const auto& [name, t] : totals) {
        std::printf("%s: %zu lines, %zu words, %zu mismatched words in %zu lines%s%s\n", name.c_str(), t.lines, t.words, t.mismatched_words,
                    t.mismatched_lines, t.first.empty() ? "" : "; first: ", t.first.c_str());
        ok = ok && t.mismatched_words == 0 && t.lines > 0;
    }
    if (totals.empty()) ok = false;
    return ok ? 0 : 1;
}
