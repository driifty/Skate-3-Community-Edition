// air_trajectory_vs_rust: replays the private Rust reference recording
// (research/private/air-trajectory-ref-stage, see its src/main.rs) through the
// C++ port in air_trajectory.cpp and requires every output word to be equal.
//   skate3_air_trajectory_tests REFERENCE.txt DB.BIG [University.skate]
// Exits 0 (skip) when the private recording or db.big is absent. With the
// University package, the cropped retail triangles in the recording are also
// compared with the viewer's own RWCM decode (decode_rwcmset) of that package.
#include "air_trajectory.hpp"
#include "skate3/assets/skate_map.hpp"
#include "skate3/anim/stock_collections.hpp"
#include "skate3/collision.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace skate3;
using namespace skate3::viewer::reference::trajectory;
using skate3::viewer::reference::Frame;
using skate3::viewer::reference::V4;

std::uint32_t fw(float v) { return std::bit_cast<std::uint32_t>(v); }
float wf(std::uint32_t w) { return std::bit_cast<float>(w); }

struct Words {
    std::vector<std::uint32_t> w;
    void v(const V4& value) { for (float x : value) w.push_back(fw(x)); }
    void f(float value) { w.push_back(fw(value)); }
    void u(std::uint32_t value) { w.push_back(value); }
    void trajectory(const Trajectory& t) { v(t.position); v(t.velocity); v(t.acceleration); f(t.duration); }
    void request(const QueryRequest& r) { trajectory(r.trajectory); f(r.radius); f(r.start_error); f(r.end_error); }
    void result(const QueryResult& r) {
        v(r.contact_position); v(r.contact_normal); v(r.landing_normal); f(r.contact_time);
        for (const V4& c : r.contact_transform) v(c);
        u(static_cast<std::uint32_t>(r.contact_frame)); u(r.surface); u(r.geometry);
    }
    void launch(const LaunchInfo& i) {
        for (const V4& c : i.reckoning_transform) v(c);
        for (const V4& c : i.reckoning_inverse) v(c);
        for (const V4& value : {i.start_velocity, i.com_velocity, i.skeleton_vector_160, i.skeleton_vector_176,
                                i.board_position, i.animation_com_position, i.start_position_override,
                                i.board_position_override})
            v(value);
        f(i.cone_angle_x); f(i.cone_angle_z); f(i.timestep);
        u(i.player_jumped ? 1u : 0u); u(i.use_position_override ? 1u : 0u); u(i.trajectory_count);
    }
    void com(const ComTrajectory& t) { v(t.position); v(t.velocity); v(t.acceleration); f(t.scalar_48); }
};

struct Reader {
    const std::vector<std::uint32_t>& w;
    std::size_t at = 0;
    std::uint32_t u() {
        if (at >= w.size()) throw std::runtime_error("Truncated input record");
        return w[at++];
    }
    float f() { return wf(u()); }
    V4 v() { return {f(), f(), f(), f()}; }
    Frame frame() { return {v(), v(), v(), v()}; }
};
SelectorInput read_input(Reader& r) {
    SelectorInput i;
    i.gravity = r.v(); i.ground_normal = r.v(); i.contact_position = r.v(); i.heading_direction = r.v();
    i.reference_up = r.v(); i.board_vertical_velocity = r.f(); i.directional_input = r.f();
    i.previous_physics_state = r.u(); i.flags_2472 = r.u(); i.flags_2476 = r.u(); i.offboard_flags_1776 = r.u();
    i.grind_lock_distance = r.f();
    return i;
}
LaunchInfo read_launch(Reader& r) {
    LaunchInfo i;
    i.reckoning_transform = r.frame(); i.reckoning_inverse = r.frame();
    i.start_velocity = r.v(); i.com_velocity = r.v(); i.skeleton_vector_160 = r.v(); i.skeleton_vector_176 = r.v();
    i.board_position = r.v(); i.animation_com_position = r.v(); i.start_position_override = r.v();
    i.board_position_override = r.v(); i.cone_angle_x = r.f(); i.cone_angle_z = r.f(); i.timestep = r.f();
    i.player_jumped = r.u() != 0; i.use_position_override = r.u() != 0;
    i.trajectory_count = static_cast<std::uint16_t>(r.u());
    return i;
}
PhysicsAirFrame read_frame(Reader& r) {
    PhysicsAirFrame p;
    p.current_velocity_400 = r.v(); p.ground_position_y_500 = r.f(); p.trajectory_position_592 = r.v();
    p.trajectory_velocity_608 = r.v(); p.jump_velocity_848 = r.v(); p.flags_2468 = r.u();
    p.previous_physics_state_2504 = static_cast<std::int32_t>(r.u());
    p.previous_physics_category_2516 = static_cast<std::int32_t>(r.u());
    p.frames_since_jump_correction_2576 = static_cast<std::int32_t>(r.u());
    p.delta_time_2604 = r.f(); p.gravity_y_2648 = r.f(); p.state_timer_2664 = r.f();
    return p;
}

std::vector<std::uint32_t> hex_words(std::istringstream& in) {
    std::vector<std::uint32_t> out;
    std::string token;
    while (in >> token) out.push_back(static_cast<std::uint32_t>(std::stoul(token, nullptr, 16)));
    return out;
}
std::string format_line(const char* tag, std::size_t tick, const std::vector<std::uint32_t>& words) {
    std::string line = std::string(tag) + " " + std::to_string(tick);
    char buffer[12];
    for (std::uint32_t w : words) {
        std::snprintf(buffer, sizeof buffer, " %08x", w);
        line += buffer;
    }
    return line;
}

struct Totals {
    std::size_t scenarios = 0, ticks = 0, lines = 0, words = 0, mismatched_lines = 0, mismatched_words = 0;
    std::size_t reported = 0;
};
std::size_t count_words(const std::string& line) {
    std::istringstream in(line);
    std::string token;
    std::size_t n = 0;
    while (in >> token) ++n;
    return n >= 2 ? n - 2 : 0;
}
void compare(Totals& totals, const std::string& scenario, const std::string& expected, const std::string& actual) {
    ++totals.lines;
    const std::size_t words = count_words(expected);
    totals.words += words;
    if (expected == actual) return;
    ++totals.mismatched_lines;
    std::istringstream a(expected), b(actual);
    std::string x, y;
    std::size_t index = 0, first = 0, diff = 0;
    while (true) {
        const bool ha = static_cast<bool>(a >> x), hb = static_cast<bool>(b >> y);
        if (!ha && !hb) break;
        if (!ha || !hb || x != y) {
            if (diff++ == 0) first = index;
        }
        ++index;
    }
    totals.mismatched_words += std::max<std::size_t>(diff, 1);
    if (totals.reported++ < 12) {
        std::cerr << "MISMATCH " << scenario << " token " << first << "\n  rust: " << expected.substr(0, 400)
                  << "\n  c++ : " << actual.substr(0, 400) << "\n";
    }
}

struct WorldData {
    std::string name;
    std::unique_ptr<CollisionWorld> world;
    std::unique_ptr<TrajectoryWorld> trajectory;
    std::optional<std::array<float, 6>> crop;
    std::vector<Triangle> triangles;
};

// Crop rule shared with the harness: keep a triangle whose AABB overlaps the box.
bool overlaps(const Triangle& t, const std::array<float, 6>& box) {
    float lo[3], hi[3];
    const float p[3][3] = {{t.points[0].x, t.points[0].y, t.points[0].z},
                           {t.points[1].x, t.points[1].y, t.points[1].z},
                           {t.points[2].x, t.points[2].y, t.points[2].z}};
    for (int i = 0; i < 3; ++i) {
        lo[i] = std::fmin(std::fmin(p[0][i], p[1][i]), p[2][i]);
        hi[i] = std::fmax(std::fmax(p[0][i], p[1][i]), p[2][i]);
    }
    return !(hi[0] < box[0] || lo[0] > box[3] || hi[1] < box[1] || lo[1] > box[4] || hi[2] < box[2] || lo[2] > box[5]);
}
bool same_triangle(const Triangle& a, const Triangle& b) {
    for (int i = 0; i < 3; ++i)
        if (fw(a.points[i].x) != fw(b.points[i].x) || fw(a.points[i].y) != fw(b.points[i].y) ||
            fw(a.points[i].z) != fw(b.points[i].z))
            return false;
    return a.surface == b.surface;
}

int run(const std::filesystem::path& reference, const std::filesystem::path& db, const std::filesystem::path& university) {
    // ==== bug-scan ==== the recording predates the sticky 9652 grind lock (82D68C80 / 82D69D38); see rust_parity.hpp.
    skate3::viewer::reference::rust_parity::trajectory_lock_per_candidate = true;
    std::ifstream file(reference);
    if (!file) throw std::runtime_error("Cannot open " + reference.string());
    const auto collections = anim::StockCollections::load(db);
    const SelectorSettings settings = SelectorSettings::load(collections);
    Totals totals;
    std::size_t settings_mismatch = 0, crop_checked = 0, builder_checks = 0, builder_mismatch = 0;
    std::vector<WorldData> worlds;
    std::string line;
    std::getline(file, line);
    if (line != "AIRTRAJ 1") throw std::runtime_error("Unexpected reference header: " + line);
    while (std::getline(file, line)) {
        std::istringstream in(line);
        std::string tag;
        in >> tag;
        if (tag == "SETTINGS") {
            std::size_t n{};
            in >> n;
            const auto expected = hex_words(in);
            const auto actual = settings.words();
            if (expected.size() != n || actual.size() != n) throw std::runtime_error("Settings word count differs");
            for (std::size_t i = 0; i < n; ++i) settings_mismatch += expected[i] != actual[i];
            totals.words += n;
        } else if (tag == "MODE") {
            std::string mode;
            in >> mode;
            const auto expected = hex_words(in);
            const float actual = grind_lock_distance(collections, mode.c_str());
            settings_mismatch += expected.at(0) != fw(actual);
            totals.words += 1;
        } else if (tag == "WORLD") {
            WorldData data;
            std::size_t count{};
            in >> data.name >> count;
            CollisionAsset asset;
            asset.name = data.name;
            for (std::size_t i = 0; i < count;) {
                if (!std::getline(file, line)) throw std::runtime_error("Truncated world");
                std::istringstream t(line);
                if (line.rfind("CROP", 0) == 0) {
                    std::string skip;
                    t >> skip;
                    const auto w = hex_words(t);
                    data.crop = std::array<float, 6>{wf(w.at(0)), wf(w.at(1)), wf(w.at(2)), wf(w.at(3)), wf(w.at(4)), wf(w.at(5))};
                    continue;
                }
                const auto w = hex_words(t);
                if (w.size() != 10 || w[9] > 0xFFFFu) throw std::runtime_error("Bad triangle record");
                Triangle tri;
                for (int k = 0; k < 3; ++k) tri.points[k] = Vec3{wf(w[3 * k]), wf(w[3 * k + 1]), wf(w[3 * k + 2])};
                tri.surface = static_cast<std::uint16_t>(w[9]);
                tri.has_surface = true;
                asset.triangles.push_back(tri);
                ++i;
            }
            data.triangles = asset.triangles;
            data.world = std::make_unique<CollisionWorld>(std::move(asset));
            data.trajectory = std::make_unique<TrajectoryWorld>(*data.world);
            if (data.crop && !university.empty() && std::filesystem::exists(university)) {
                // The viewer's own decode of the same package (debug_viewer.cpp path).
                const auto map = assets::load_skate_map(university);
                const auto rwcm = std::find_if(map.extensions.begin(), map.extensions.end(), [](const auto& e) {
                    return std::string_view(e.tag.data(), 4) == "RWCM" && e.schema == 1;
                });
                if (rwcm == map.extensions.end()) throw std::runtime_error("University package has no RWCM archive");
                const CollisionAsset decoded = decode_rwcmset(rwcm->payload);
                std::vector<Triangle> cropped;
                for (const Triangle& t : decoded.triangles)
                    if (overlaps(t, *data.crop)) cropped.push_back(t);
                std::size_t differing = cropped.size() == data.triangles.size() ? 0 : 1;
                for (std::size_t i = 0; i < std::min(cropped.size(), data.triangles.size()); ++i)
                    differing += !same_triangle(cropped[i], data.triangles[i]);
                std::cout << "University crop: C++ decode " << decoded.triangles.size() << " triangles, cropped "
                          << cropped.size() << " vs Rust " << data.triangles.size() << ", differing " << differing << "\n";
                if (differing) throw std::runtime_error("The viewer's RWCM decode differs from the Rust crop");
                crop_checked = cropped.size();
            }
            worlds.push_back(std::move(data));
        } else if (tag == "SCENARIO") {
            std::string name, world_name;
            std::size_t ticks{};
            in >> name >> world_name >> ticks;
            const auto world = std::find_if(worlds.begin(), worlds.end(), [&](const auto& w) { return w.name == world_name; });
            if (world == worlds.end()) throw std::runtime_error("Unknown world " + world_name);
            const TrajectoryWorld& tw = *world->trajectory;
            // Group the scenario's lines by tick (the I line opens a tick).
            std::vector<std::pair<std::vector<std::uint32_t>, std::vector<std::string>>> records;
            while (std::getline(file, line) && line != "ENDSCENARIO") {
                if (line.rfind("I ", 0) == 0) {
                    std::istringstream t(line);
                    std::string skip;
                    std::size_t tick{};
                    t >> skip >> tick;
                    if (tick != records.size()) throw std::runtime_error("Out-of-order tick in " + name);
                    records.push_back({hex_words(t), {}});
                } else {
                    if (records.empty()) throw std::runtime_error("Output before input in " + name);
                    records.back().second.push_back(line);
                }
            }
            if (records.size() != ticks) throw std::runtime_error("Tick count differs in " + name);
            AirTrajectoryRuntime runtime(settings);
            PhysicsAirTrajectory air;
            KnownAirLandingClock known;
            std::vector<std::string> produced;
            std::size_t tick = 0;
            runtime.set_submit_observer([&](const TrajectorySelector& s, const std::vector<QueryResult>& results) {
                produced.push_back(format_line("R", tick, {static_cast<std::uint32_t>(s.requests().size())}));
                for (std::size_t i = 0; i < s.requests().size(); ++i) {
                    Words w;
                    w.u(static_cast<std::uint32_t>(i));
                    w.request(s.requests()[i]);
                    produced.push_back(format_line("r", tick, w.w));
                }
                Words b;
                const auto& batch = *s.batch();
                b.v(batch.origin); b.v(batch.board_position); b.v(batch.local_board_position);
                b.v(batch.local_com_position); b.v(batch.com_displacement);
                produced.push_back(format_line("B", tick, b.w));
                for (std::size_t i = 0; i < results.size(); ++i) {
                    Words w;
                    w.u(static_cast<std::uint32_t>(i));
                    w.result(results[i]);
                    produced.push_back(format_line("q", tick, w.w));
                }
            });
            for (tick = 0; tick < records.size(); ++tick) {
                produced.clear();
                Reader r{records[tick].first};
                const std::uint32_t phase = r.u();
                const SelectorInput input = read_input(r);
                const LaunchInfo info = read_launch(r);
                const PhysicsAirFrame frame = read_frame(r);
                const V4 landing_1152 = r.v();
                // PostInput 82DB56B0.
                const bool valid = runtime.update(input, tw);
                produced.push_back(format_line("U", tick, {valid ? 1u : 0u}));
                bool launched = false;
                switch (phase) {
                case 0: { // Ground takeoff launch + update.
                    SelectorInput ground = input;
                    ground.board_vertical_velocity = info.start_velocity[1];
                    runtime.launch(info, ground, tw);
                    runtime.update(ground, tw);
                    break;
                }
                case 1: case 2: case 5: {
                    if (phase == 5) known.exit(runtime.selector());
                    if (phase != 2) air.enter(frame);
                    const LaunchInfo base = physics_air_launch_info(
                        info.reckoning_transform, info.reckoning_inverse, info.start_velocity, info.com_velocity,
                        info.skeleton_vector_160, info.skeleton_vector_176, info.board_position,
                        info.animation_com_position, info.timestep, frame.flags_2468, settings);
                    Words a, b;
                    a.launch(base);
                    b.launch(info);
                    ++builder_checks;
                    builder_mismatch += a.w != b.w;
                    launched = air.advance(frame, base, input, landing_1152, runtime, tw);
                    break;
                }
                case 3: case 4:
                    if (phase == 3) known.enter(runtime.selector());
                    known.update(runtime.selector(), frame.flags_2468, frame.delta_time_2604);
                    break;
                default: throw std::runtime_error("Unknown phase");
                }
                const TrajectorySelector& s = runtime.selector();
                Words st;
                st.u(s.pending()); st.u(s.valid()); st.u(s.just_changed()); st.u(s.all_predictions_missed());
                st.u(s.suggested_normal().has_value());
                st.v(s.suggested_normal().value_or(V4{}));
                st.u(s.selected_index() ? static_cast<std::uint32_t>(*s.selected_index()) : 0xFFFFFFFFu);
                st.u(s.grind_locked_to_middle());
                st.u(s.grind_normal().has_value());
                st.v(s.grind_normal().value_or(V4{}));
                produced.push_back(format_line("S", tick, st.w));
                if (const auto& sel = s.selection()) {
                    Words p;
                    p.u(static_cast<std::uint32_t>(sel->candidate_index));
                    p.result(sel->prediction.result);
                    p.request(sel->prediction.request);
                    p.v(sel->start_velocity); p.v(sel->landing_normal); p.v(sel->collision_velocity);
                    p.v(sel->collision_position);
                    p.trajectory(sel->com_trajectory);
                    p.u(sel->surface_category); p.u(sel->wall_ride); p.u(sel->grind.has_value());
                    produced.push_back(format_line("P", tick, p.w));
                }
                if (const auto& li = s.launch_info()) {
                    Words l;
                    l.launch(*li);
                    produced.push_back(format_line("L", tick, l.w));
                }
                if (phase == 1 || phase == 2 || phase == 5) {
                    if (launched) {
                        Words l;
                        l.launch(*air.last_launch_info());
                        produced.push_back(format_line("l", tick, l.w));
                    }
                    Words a;
                    a.u(launched); a.u(static_cast<std::uint32_t>(air.trajectory_query_countdown()));
                    a.u(air.selector_latch_174()); a.u(air.use_centre_of_mass_velocity());
                    a.v(air.landing_normal());
                    const auto write = air.air_184_write();
                    a.u(write.has_value()); a.f(write.value_or(0.f));
                    a.com(air.centre_of_mass_trajectory());
                    produced.push_back(format_line("A", tick, a.w));
                }
                if (phase == 3 || phase == 4) {
                    Words k;
                    k.f(known.collision_time_196()); k.f(known.time_in_state_180());
                    k.f(known.time_until_collision_184(frame.flags_2468)); k.u(known.valid_437());
                    k.v(known.landing_normal_64());
                    produced.push_back(format_line("K", tick, k.w));
                }
                const auto& expected = records[tick].second;
                if (expected.size() != produced.size()) {
                    ++totals.mismatched_lines;
                    if (totals.reported++ < 12)
                        std::cerr << "LINE COUNT " << name << " tick " << tick << ": rust " << expected.size() << " c++ "
                                  << produced.size() << "\n";
                }
                for (std::size_t i = 0; i < std::min(expected.size(), produced.size()); ++i)
                    compare(totals, name, expected[i], produced[i]);
            }
            ++totals.scenarios;
            totals.ticks += records.size();
        } else if (tag == "END") {
            break;
        } else {
            throw std::runtime_error("Unexpected record: " + line.substr(0, 80));
        }
    }
    std::cout << "air_trajectory_vs_rust: scenarios " << totals.scenarios << ", ticks " << totals.ticks << ", lines "
              << totals.lines << ", words " << totals.words << " (settings mismatches " << settings_mismatch
              << "), mismatched lines " << totals.mismatched_lines << ", mismatched words " << totals.mismatched_words
              << ", launch-info builder checks " << builder_checks << " (mismatches " << builder_mismatch << ")"
              << ", University crop triangles cross-checked " << crop_checked << "\n";
    const bool ok = totals.mismatched_lines == 0 && settings_mismatch == 0 && builder_mismatch == 0 && totals.scenarios > 0;
    std::cout << (ok ? "PASS" : "FAIL") << "\n";
    return ok ? 0 : 1;
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "usage: skate3_air_trajectory_tests REFERENCE.txt DB.BIG [University.skate]\n";
        return 2;
    }
    const std::filesystem::path reference = argv[1], db = argv[2];
    const std::filesystem::path university = argc > 3 ? argv[3] : "";
    if (!std::filesystem::exists(reference) || !std::filesystem::exists(db)) {
        std::cout << "SKIP: private Rust recording or db.big absent (" << reference.string() << ")\n";
        return 0;
    }
    try {
        return run(reference, db, university);
    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << "\n";
        return 1;
    }
}
