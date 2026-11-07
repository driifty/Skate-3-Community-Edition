// Wall ride port tests (tools/deck_viewer/wallride.hpp):
//   (no arguments)              unit checks ported from the reference tests
//                               (board_probes.rs / ground_contact_response.rs / launch.rs)
//   --stock DB                  the stock physics_feet / physics_reckoning bindings from db.big
//   --vs-rust TRACE [DB]        the private Rust differential trace
//                               (research/private/wallride-ref-stage): wall_probe 82C01F10,
//                               BoardProbeState, wall_ride_response 82D93DF0, the toolkit's
//                               filtered normal 82C013F0, the wall-jump launch packet, the
//                               Ground Exit restore and the wall probe composition against the
//                               cropped University world (thin-line hit point / normal / tag);
//                               every output word bit-identical. Skips (exit 0) when the trace
//                               is absent; the settings line is compared only with db.big.
#include "wallride.hpp"
#include "skate3/collision.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace {
namespace rf = skate3::viewer::reference;
namespace wr = rf::wallride;
namespace gr = rf::ground;
namespace tr = rf::trajectory;
using Words = std::vector<std::uint32_t>;
using V = rf::V4;

int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) {
        ++failures;
        std::fprintf(stderr, "FAILED: %s\n", what);
    }
}

struct Reader {
    const Words& w;
    std::size_t i = 0;
    std::uint32_t u() {
        if (i >= w.size()) throw std::runtime_error("trace line too short");
        return w[i++];
    }
    std::int32_t s() { return static_cast<std::int32_t>(u()); }
    float f() { return std::bit_cast<float>(u()); }
    bool b() { return u() != 0u; }
    V v() { return {f(), f(), f(), f()}; }
    V v3() { return {f(), f(), f(), 0.f}; }
    rf::Frame t() { return {v(), v(), v(), v()}; }
    rf::PointGraph<8> g() {
        rf::PointGraph<8> out;
        for (auto& x : out.x) x = f();
        for (auto& y : out.y) y = f();
        return out;
    }
};
struct Writer {
    Words w;
    Writer& u(std::uint32_t x) { w.push_back(x); return *this; }
    Writer& s(std::int32_t x) { w.push_back(static_cast<std::uint32_t>(x)); return *this; }
    Writer& f(float x) { w.push_back(std::bit_cast<std::uint32_t>(x)); return *this; }
    Writer& b(bool x) { w.push_back(x ? 1u : 0u); return *this; }
    Writer& v(const V& x) { for (const float y : x) f(y); return *this; }
    Writer& v3(const V& x) { return f(x[0]).f(x[1]).f(x[2]); }
    Writer& v3(const gr::Vec3f& x) { return f(x.x).f(x.y).f(x.z); }
    Writer& t(const rf::Frame& x) { for (const auto& c : x) v(c); return *this; }
    Writer& g(const rf::PointGraph<8>& x) { for (float y : x.x) f(y); for (float y : x.y) f(y); return *this; }
};

struct Totals {
    std::size_t lines = 0, words = 0, mismatched_words = 0, mismatched_lines = 0;
    std::string first;
};
void compare(Totals& totals, const std::string& tag, std::size_t line, const Words& expected, const Words& actual) {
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
            char text[220];
            std::snprintf(text, sizeof text, "%s line %zu word %zu: expected %08X, got %08X (sizes %zu / %zu)", tag.c_str(), line, first,
                          first < expected.size() ? expected[first] : 0u, first < actual.size() ? actual[first] : 0u, expected.size(),
                          actual.size());
            totals.first = text;
        }
    }
}
Words rest(const Reader& r) { return Words(r.w.begin() + static_cast<std::ptrdiff_t>(r.i), r.w.end()); }

void write_settings(Writer& w, const gr::WallRideSettings& s) {
    w.g(s.anti_gravity_vs_time).f(s.max_dot_floor_wall).f(s.foot_force_time).f(s.auto_jump_height).f(s.max_time)
        .f(s.velocity_time_to_consider).f(s.auto_jump_y_down_scalar).f(s.auto_jump_force);
}
gr::WallRideSettings read_settings(Reader& r) {
    gr::WallRideSettings s;
    s.anti_gravity_vs_time = r.g();
    s.max_dot_floor_wall = r.f();
    s.foot_force_time = r.f();
    s.auto_jump_height = r.f();
    s.max_time = r.f();
    s.velocity_time_to_consider = r.f();
    s.auto_jump_y_down_scalar = r.f();
    s.auto_jump_force = r.f();
    return s;
}
void write_frame(Writer& w, const gr::GroundContactFrame& f) {
    w.v(f.vector_8032).v(f.vector_8048).v(f.vector_8064).u(f.word_8080).b(f.flag_8084).f(f.scalar_2752).f(f.scalar_2756);
}
gr::GroundContactFrame read_frame(Reader& r) {
    gr::GroundContactFrame f;
    f.vector_8032 = r.v();
    f.vector_8048 = r.v();
    f.vector_8064 = r.v();
    f.word_8080 = r.u();
    f.flag_8084 = r.b();
    f.scalar_2752 = r.f();
    f.scalar_2756 = r.f();
    return f;
}
void write_probe_state(Writer& w, const wr::BoardProbeState& s) { w.v3(s.start).v3(s.point).v3(s.normal).u(s.surface_tag).b(s.hit); }

int vs_rust(const std::filesystem::path& trace, const std::filesystem::path& db) {
    if (!std::filesystem::exists(trace)) {
        std::printf("SKIP: %s is absent (private Rust wall ride trace)\n", trace.string().c_str());
        return 0;
    }
    std::ifstream file(trace);
    std::string line;
    std::getline(file, line);
    if (line != "WALLRIDEREF 1") throw std::runtime_error("Unexpected trace header: " + line);
    std::optional<skate3::anim::StockCollections> collections;
    if (!db.empty() && std::filesystem::exists(db)) collections = skate3::anim::StockCollections::load(db);
    std::map<std::string, Totals> totals;
    std::unique_ptr<skate3::CollisionWorld> world;
    std::unique_ptr<tr::TrajectoryWorld> trajectory_world;
    std::size_t record = 0, probe_hits = 0, animated = 0, active = 0;
    while (std::getline(file, line)) {
        if (line == "END") break;
        std::istringstream in(line);
        std::string tag;
        in >> tag;
        if (tag == "WORLD") {
            std::size_t n{};
            in >> n;
            skate3::CollisionAsset asset;
            for (std::size_t i = 0; i < n; ++i) {
                std::getline(file, line);
                std::istringstream t(line);
                std::string skip;
                t >> skip;
                std::array<std::uint32_t, 10> w{};
                for (auto& x : w) { std::string s; t >> s; x = static_cast<std::uint32_t>(std::stoul(s, nullptr, 16)); }
                skate3::Triangle tri;
                for (int k = 0; k < 3; ++k)
                    tri.points[k] = skate3::Vec3{std::bit_cast<float>(w[3 * k]), std::bit_cast<float>(w[3 * k + 1]), std::bit_cast<float>(w[3 * k + 2])};
                tri.surface = static_cast<std::uint16_t>(w[9]);
                tri.has_surface = true;
                asset.triangles.push_back(tri);
            }
            world = std::make_unique<skate3::CollisionWorld>(std::move(asset));
            trajectory_world = std::make_unique<tr::TrajectoryWorld>(*world);
            std::printf("cropped University world: %zu triangles\n", n);
            continue;
        }
        Words words;
        for (std::string s; in >> s;) words.push_back(static_cast<std::uint32_t>(std::stoul(s, nullptr, 16)));
        ++record;
        Reader r{words};
        Writer out;
        if (tag == "S") {
            if (!collections) continue; // db.big absent: settings not compared
            const auto s = wr::RidingOutputs::load(*collections);
            const auto c = tr::SelectorSettings::load(*collections);
            write_settings(out, s.wall_ride);
            out.f(c.cone_x).f(c.cone_z).f(s.maximum_ground_angle_degrees);
            compare(totals[tag], tag, record, words, out.w);
            continue;
        }
        if (tag == "WP") {
            wr::WallLineInput i;
            i.state = r.u();
            i.contact_normal = r.v3();
            i.skater_up = r.v3();
            i.deck_position = r.v3();
            i.time = r.f();
            const auto expected = rest(r);
            const auto line_out = wr::wall_probe(i);
            out.b(line_out.has_value());
            const wr::WallLine l = line_out.value_or(wr::WallLine{});
            out.v3(l.start).v3(l.end);
            compare(totals[tag], tag, record, expected, out.w);
        } else if (tag == "PS") {
            wr::BoardProbeState s;
            Words expected;
            const std::uint32_t ops = r.u();
            for (std::uint32_t k = 0; k < ops; ++k) {
                const std::uint32_t op = r.u();
                if (op == 0) s.begin(r.v3());
                else if (op == 1) s.publish(std::nullopt);
                else if (op == 2) {
                    wr::BoardProbeHit h;
                    h.point = r.v3();
                    h.normal = r.v3();
                    h.surface_tag = r.u();
                    s.publish(h);
                } else s.disable();
                for (int x = 0; x < 11; ++x) expected.push_back(r.u());
                write_probe_state(out, s);
            }
            compare(totals[tag], tag, record, expected, out.w);
        } else if (tag == "WR") {
            const auto s = read_settings(r);
            wr::WallRidePhysical p;
            p.board_normal = r.v();
            p.up = r.v();
            p.velocity = r.v();
            p.board_mass = r.f();
            p.gravity = r.f();
            p.speed = r.f();
            p.contact_count = r.s();
            const auto frame = read_frame(r);
            const V previous = r.v();
            const auto expected = rest(r);
            const auto c = wr::wall_ride_response(s, p, frame, previous);
            active += c.active_2731 ? 1 : 0;
            animated += c.animated_board_2708 ? 1 : 0;
            out.b(c.active_2731).u(c.tag_16_force.tag).v3(c.tag_16_force.force_world).v3(c.tag_16_force.point_body).v(c.vector_2688)
                .f(c.scalar_2704).b(c.animated_board_2708);
            compare(totals[tag], tag, record, expected, out.w);
        } else if (tag == "TK") {
            const V retained = r.v(), normal = r.v();
            const auto expected = rest(r);
            out.v(wr::filtered_normal(retained, normal));
            compare(totals[tag], tag, record, expected, out.w);
        } else if (tag == "LI") {
            const rf::Frame system = r.t(), inverse = r.t();
            const V v16208 = r.v(), v16240 = r.v(), board = r.v(), com = r.v(), velocity = r.v(), prepared = r.v();
            const std::uint32_t flags = r.u();
            const float dt = r.f();
            tr::SelectorSettings settings;
            settings.cone_x = r.f();
            settings.cone_z = r.f();
            const V jump = r.v();
            const auto expected = rest(r);
            const auto info = wr::wall_jump_launch(
                tr::physics_air_launch_info(system, inverse, velocity, prepared, v16208, v16240, board, com, dt, flags, settings), jump);
            out.t(info.reckoning_transform).t(info.reckoning_inverse).v(info.start_velocity).v(info.com_velocity).v(info.skeleton_vector_160)
                .v(info.skeleton_vector_176).v(info.board_position).v(info.animation_com_position).v(info.start_position_override)
                .v(info.board_position_override).f(info.cone_angle_x).f(info.cone_angle_z).f(info.timestep).b(info.player_jumped)
                .b(info.use_position_override).u(info.trajectory_count);
            compare(totals[tag], tag, record, expected, out.w);
        } else if (tag == "EX") {
            const V v = r.v();
            const float gravity = r.f(), dt = r.f();
            const V current = r.v();
            const auto expected = rest(r);
            out.v(wr::wall_jump_exit_velocity(v, gravity, dt, current));
            compare(totals[tag], tag, record, expected, out.w);
        } else if (tag == "PR") {
            if (!trajectory_world) throw std::runtime_error("PR before the WORLD record");
            wr::WallProbe probe;
            Words expected;
            for (int tick = 0; tick < 3; ++tick) {
                const bool reset = r.b();
                wr::WallLineInput i;
                i.state = r.u();
                i.contact_normal = r.v3();
                i.skater_up = r.v3();
                i.deck_position = r.v3();
                i.time = r.f();
                const float t2752 = r.f(), t2756 = r.f();
                for (int x = 0; x < 16; ++x) expected.push_back(r.u());
                if (reset) probe.reset_results();
                probe.prepare(i);
                probe.start_and_publish([&](const V& s, const V& e) { return wr::world_probe_hit(*trajectory_world, s, e); });
                const auto frame = probe.contact_frame(t2752, t2756);
                probe_hits += frame.flag_8084 ? 1 : 0;
                write_frame(out, frame);
            }
            compare(totals[tag], tag, record, expected, out.w);
        } else {
            throw std::runtime_error("Unknown trace tag " + tag);
        }
    }
    std::size_t lines = 0, words_total = 0, bad = 0;
    for (const auto& [tag, t] : totals) {
        std::printf("%-3s %8zu lines %10zu words, %zu mismatched words%s%s\n", tag.c_str(), t.lines, t.words, t.mismatched_words,
                    t.first.empty() ? "" : " | first: ", t.first.c_str());
        lines += t.lines;
        words_total += t.words;
        bad += t.mismatched_words;
    }
    std::printf("wallride_vs_rust: %zu records, %zu words, %zu mismatches (responses active %zu / auto-jump %zu, probe hits %zu)%s\n",
                lines, words_total, bad, active, animated, probe_hits, collections ? "" : "; settings not compared (db.big absent)");
    return bad == 0 ? 0 : 1;
}

// ---------------------------------------------------------------- unit checks (reference tests)
// board_probes.rs wall_probe_gates_and_miss_retention_follow_source.
void wall_probe_gates_and_miss_retention() {
    wr::WallLineInput in{100u, {1.f, 0.f, 0.f, 0.f}, {1.f, 0.f, 0.f, 0.f}, {2.f, 3.f, 4.f, 0.f}, 0.02f};
    const auto line = wr::wall_probe(in);
    check(line.has_value(), "the wall line opens on a horizontal contact normal");
    check(line && line->start == V{2.05f, 3.f, 4.f, 0.f}, "start is the deck plus 0.05 m along the normal");
    check(line && line->end == V{2.05f, -1.f, 4.f, 0.f}, "end is 4 m down the wall");
    in.state = 200u;
    check(!wr::wall_probe(in), "air states do not probe");
    wr::BoardProbeState s;
    s.begin(line->start);
    s.publish(wr::BoardProbeHit{line->end, {0.f, 1.f, 0.f, 0.f}, 7u});
    s.begin(line->start);
    s.publish(std::nullopt);
    check(!s.hit && s.point == line->end && s.surface_tag == 7u, "a miss keeps the previous point and surface");
    s.disable();
    check(s.point == V{} && s.surface_tag == 0u && !s.hit, "disable clears the record");
}
// ground_contact_response.rs contact_force_and_auto_jump_have_distinct_gates_and_keep_old_velocity.
void contact_force_and_auto_jump() {
    gr::WallRideSettings s;
    for (std::size_t i = 0; i < 8; ++i) { s.anti_gravity_vs_time.x[i] = static_cast<float>(i); s.anti_gravity_vs_time.y[i] = 0.1f; }
    s.max_dot_floor_wall = 0.5f; s.foot_force_time = 0.09f; s.auto_jump_height = 0.6f; s.max_time = 1.f;
    s.velocity_time_to_consider = 0.25f; s.auto_jump_y_down_scalar = 0.66f; s.auto_jump_force = 3.f;
    const wr::WallRidePhysical p{{1.f, 0.f, 0.f, 0.f}, {1.f, 0.f, 0.f, 0.f}, {2.f, -2.f, 4.f, 0.f}, 8.f, 9.81f, 5.f, 0};
    gr::GroundContactFrame f;
    f.vector_8048 = {0.f, 0.2f, 0.f, 0.f};
    f.vector_8064 = {0.f, 1.f, 0.f, 0.f};
    f.flag_8084 = true;
    const V old{9.f, 9.f, 9.f, 9.f};
    const auto force = wr::wall_ride_response(s, p, f, old);
    check(force.active_2731 && !force.animated_board_2708 && force.vector_2688 == old, "contact force without the auto jump keeps 2688");
    check(std::fabs(force.tag_16_force.force_world.y + 7.848f) < 0.00001f, "anti-gravity force");
    f.scalar_2752 = 0.1f;
    const auto launch = wr::wall_ride_response(s, p, f, old);
    check(launch.animated_board_2708 && launch.vector_2688 == V{3.f, -1.32f, 4.f, 0.f}, "auto jump velocity");
    f.vector_8064 = p.board_normal;
    check(!wr::wall_ride_response(s, p, f, old).animated_board_2708, "a floor parallel to the wall does not jump");
    f.flag_8084 = false;
    const auto none = wr::wall_ride_response(s, p, f, old);
    check(!none.active_2731 && none.tag_16_force.force_world.y == 0.f, "no wall contact record, no response");
}
// launch.rs wall_jump_selector_receives_launch_velocity_and_physical_anchors.
void wall_jump_packet() {
    tr::SelectorSettings settings;
    const V board{1.f, 2.f, 3.f, 0.f}, com{1.2f, 3.f, 3.1f, 0.f}, local{0.2f, 0.8f, 0.1f, 0.f}, velocity{2.f, 4.f, -3.f, 0.f};
    const auto info = wr::wall_jump_launch(tr::physics_air_launch_info(rf::kIdentity, rf::kIdentity, {}, {}, local, {}, board, com, 1.f / 60.f,
                                                                       0x2000u, settings),
                                           velocity);
    check(info.player_jumped && !info.use_position_override, "the wall jump is a player jump without position override");
    check(info.start_velocity == velocity && info.com_velocity == velocity, "both velocities are the wall-jump velocity");
    check(info.board_position == board && info.animation_com_position == com && info.skeleton_vector_160 == local, "physical anchors kept");
    check(info.trajectory_count == 7, "seven trajectories under Processed2468 bit 13");
}
// board_toolkit.rs: the retained normal follows a close normal directly and blends a far one.
void toolkit_filtered_normal() {
    const V up{0.f, 1.f, 0.f, 0.f};
    check(wr::filtered_normal(up, up) == up, "an equal normal is taken directly");
    const V wall{1.f, 0.f, 0.f, 0.f};
    const V blended = wr::filtered_normal(up, wall);
    check(blended[1] > 0.99f && blended[0] > 0.f && blended[0] < 0.12f, "a far normal is blended 0.9 / 0.1 and renormalised");
}

// 82C07F50..82C080D0 (research/park_editor/entry_exit.md 5.17): another entity's group sets a board collision flag; group 12's
// 0x4000000 needs the alignment (board +0x20C0 bit 0x40), its flag_1044 (+0x414) and 82D9C818's velocity . -normal > 1.0.
void board_ground_other_entity_flags() {
    namespace fb = rf::feedback;
    const fb::WheelLineState lines{};
    const V up{0.f, 1.f, 0.f, 0.f};
    const auto report = [](std::uint32_t group, V velocity) {
        fb::BoardContactReport r;
        r.part = 6;
        r.normal = {1.f, 0.f, 0.f, 0.f};
        r.other_group = group;
        r.other_linear_velocity = velocity;
        return r;
    };
    const auto flags = [&](const fb::BoardContactReport& r, bool aligned, bool flag_1044) {
        fb::BoardGround g;
        g.update({r}, lines, up, 60.f, false, aligned, flag_1044);
        return g.collision_flags & 0x7C00'0000u;
    };
    check(flags(report(11, {}), false, false) == 0x0800'0000u, "group 11 (a pedestrian capsule) sets 0x8000000");
    check(flags(report(12, {-2.f, 0.f, 0.f, 0.f}), true, true) == 0x1400'0000u, "group 12 with the alignment, flag_1044 and v . -n 2 sets 0x4000000");
    check(flags(report(12, {-2.f, 0.f, 0.f, 0.f}), true, false) == 0x1000'0000u, "group 12 without flag_1044: 0x10000000 only");
    check(flags(report(12, {-2.f, 0.f, 0.f, 0.f}), false, true) == 0x1000'0000u, "group 12 without the alignment: 0x10000000 only");
    check(flags(report(12, {-1.f, 0.f, 0.f, 0.f}), true, true) == 0x1000'0000u, "group 12 at v . -n = 1.0 (not above): 0x10000000 only");
    check(flags(report(14, {}), true, true) == 0x2000'0000u, "group 14 sets 0x20000000");
    check(flags(report(4, {}), true, true) == 0u, "group 4 (another board) is not ported");
}

int stock(const std::filesystem::path& db) {
    if (!std::filesystem::exists(db)) {
        std::printf("SKIP: db.big absent\n");
        return 0;
    }
    const auto data = skate3::anim::StockCollections::load(db);
    const auto o = wr::RidingOutputs::load(data);
    const auto& s = o.wall_ride;
    std::printf("physics_feet: WallRideMaxDotFloorWall %g, WallRideFootForceTime %g, WallRideAutoJumpHeight %g, WallRideMaxTime %g, "
                "WallRideVelTimeToConsider %g, WallRideAutoJumpYDownScalar %g, WallRideAutoJumpForce %g, AntiGravityVsTime y0..7 %g..%g; "
                "MaxAllowedGroundNormalFromUp %g deg\n",
                s.max_dot_floor_wall, s.foot_force_time, s.auto_jump_height, s.max_time, s.velocity_time_to_consider, s.auto_jump_y_down_scalar,
                s.auto_jump_force, s.anti_gravity_vs_time.y[0], s.anti_gravity_vs_time.y[7], o.maximum_ground_angle_degrees);
    check(s.auto_jump_force > 0.f && s.max_time > 0.f, "stock wall ride settings are positive");
    check(o.maximum_ground_angle_degrees > 0.f && o.maximum_ground_angle_degrees < 180.f, "stock maximum ground angle");
    if (failures) return 1;
    std::printf("wall ride stock settings loaded\n");
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc >= 3 && std::string(argv[1]) == "--stock") return stock(argv[2]);
        if (argc >= 3 && std::string(argv[1]) == "--vs-rust") return vs_rust(argv[2], argc >= 4 ? argv[3] : "");
        wall_probe_gates_and_miss_retention();
        contact_force_and_auto_jump();
        wall_jump_packet();
        toolkit_filtered_normal();
        board_ground_other_entity_flags();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "ERROR: %s\n", e.what());
        return 1;
    }
    if (failures) {
        std::fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    std::printf("wall ride tests passed\n");
    return 0;
}
