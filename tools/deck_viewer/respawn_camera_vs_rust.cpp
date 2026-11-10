// ==== respawn / camera ==== respawn_camera_vs_rust: replays the private Rust reference trace
// (research/private/respawn-camera-ref-stage: the read-only skate-core checkpoint History and
// camera Compass / SubjectPosePublisher, plus verbatim copies of the crate-private skate-game
// respawn Scene, BipedToolkit probe query, teleport spawn and camera effective root) through
// tools/deck_viewer/respawn.hpp and include/skate3/camera_compass.hpp and requires every output
// word to be bit-identical.
// Arguments: <trace> [db.big] [University.skate]. Skips (exit 0) when the trace is absent.
// Without the University package the records on worlds 0 and 1 are skipped (counted); without
// db.big the RS settings are replayed from the trace but not compared with the stock data.
// Field order = the Rust declaration order the harness writes; Option = flag word then the
// value; Vec = count then the elements; usize / bool / u16 = one word.
#include "respawn.hpp"
#include "skate3/assets/skate_map.hpp"
#include "skate3/camera_compass.hpp"
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {
namespace rs = skate3::viewer::reference::respawn;
namespace bw = skate3::viewer::reference::offboard::board_world;
namespace cn = skate3::research::camera_native;
using Words = std::vector<std::uint32_t>;
using skate3::viewer::reference::offboard::Vector3;
using rs::Matrix;
using skate3::viewer::reference::V4;

// ---------------------------------------------------------------- reader / writer
struct Reader {
    const Words& w;
    std::size_t i = 0;
    std::uint32_t u() {
        if (i >= w.size()) throw std::runtime_error("trace line too short");
        return w[i++];
    }
    float f() { return std::bit_cast<float>(u()); }
    bool b() { return u() != 0u; }
    V4 v4() { return {f(), f(), f(), f()}; }
    Matrix m() { return {v4(), v4(), v4(), v4()}; }
    Vector3 v3() { return {f(), f(), f()}; }
    rs::Candidate candidate() {
        rs::Candidate c;
        c.transform = m();
        c.stance = u();
        c.offboard = b();
        c.score = f();
        return c;
    }
};
struct Writer {
    Words w;
    void operator()(float x) { w.push_back(std::bit_cast<std::uint32_t>(x)); }
    void operator()(std::uint32_t x) { w.push_back(x); }
    void operator()(std::int32_t x) { w.push_back(static_cast<std::uint32_t>(x)); }
    void operator()(bool x) { w.push_back(x ? 1u : 0u); }
    void operator()(const V4& v) { for (const float x : v) (*this)(x); }
    void operator()(const Matrix& m) { for (const auto& c : m) (*this)(c); }
    void operator()(const Vector3& v) { (*this)(v.x); (*this)(v.y); (*this)(v.z); }
    void operator()(const std::array<float, 3>& a) { for (const float x : a) (*this)(x); }
    void operator()(const rs::Candidate& c) { (*this)(c.transform); (*this)(c.stance); (*this)(c.offboard); (*this)(c.score); }
};

struct Totals {
    std::size_t lines = 0, words = 0, mismatched_words = 0, mismatched_lines = 0;
    std::string first;
};
struct Line {
    Reader& r;
    Totals& totals;
    const std::string& tag;
    std::size_t number;
    std::size_t bad = 0, expected = 0;
    std::string first;
    void expect(const Writer& actual) {
        for (const std::uint32_t got : actual.w) {
            const bool have = r.i < r.w.size();
            const std::uint32_t want = have ? r.w[r.i] : 0u;
            if (have) ++r.i;
            ++expected;
            if (!have || want != got) {
                if (bad == 0) {
                    char text[200];
                    std::snprintf(text, sizeof text, "%s line %zu word %zu: expected %08X, got %08X", tag.c_str(), number, r.i - (have ? 1 : 0), want,
                                  got);
                    first = text;
                }
                ++bad;
            }
        }
    }
    void finish() {
        if (r.i != r.w.size()) {
            if (bad == 0) first = tag + " line " + std::to_string(number) + ": " + std::to_string(r.w.size() - r.i) + " trailing words";
            bad += r.w.size() - r.i;
            expected += r.w.size() - r.i;
        }
        ++totals.lines;
        totals.words += expected;
        if (bad) {
            totals.mismatched_words += bad;
            ++totals.mismatched_lines;
            if (totals.first.empty()) totals.first = first;
        }
    }
};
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
                                    : c >= 'a' && c <= 'f' ? static_cast<std::uint32_t>(c - 'a' + 10)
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
std::uint32_t fnv(const std::vector<std::uint32_t>& words) {
    std::uint32_t h = 0x811c9dc5u;
    for (const std::uint32_t w : words)
        for (int b = 0; b < 4; ++b) {
            h ^= (w >> (8 * b)) & 0xFFu;
            h *= 0x01000193u;
        }
    return h;
}

// ---------------------------------------------------------------- replay state
struct Replay {
    std::filesystem::path university;
    std::optional<std::vector<bw::WorldTriangle>> university_triangles;
    std::optional<bw::QueryMetadata> university_metadata;
    std::map<std::uint32_t, std::unique_ptr<bw::BoardWorld>> worlds;
    struct Building {
        std::uint32_t index{}, kind{}, triangles{}, meshes{}, edges{}, island_flags{};
        std::vector<bw::WorldTriangle> inline_triangles;
        std::vector<std::uint16_t> inline_surfaces;
        bw::QueryMetadata metadata;
        bool available{};
    };
    std::optional<Building> building;
    rs::Settings settings;
    // History session.
    std::optional<rs::History> history;
    std::uint32_t history_world = 0;
    bool history_available = false;
    // Camera.
    cn::Compass compass;
    cn::M4 previous_physical{{{1.f, 0.f, 0.f, 0.f}, {0.f, 1.f, 0.f, 0.f}, {0.f, 0.f, 1.f, 0.f}, {0.f, 0.f, 0.f, 0.f}}};
    // Coverage.
    std::size_t inserted = 0, automatic_current = 0;

    void load_university() {
        if (university_triangles || university.empty() || !std::filesystem::exists(university)) return;
        const auto map = skate3::assets::load_skate_map(university);
        const auto rwcm = std::find_if(map.extensions.begin(), map.extensions.end(),
                                       [](const auto& e) { return std::string_view(e.tag.data(), 4) == "RWCM" && e.schema == 1; });
        if (rwcm == map.extensions.end()) throw std::runtime_error("University package has no RWCM archive");
        const bw::BoardWorld retail = bw::retail_collision_world(skate3::decode_rwcmset(rwcm->payload));
        university_triangles = retail.triangles();
        university_metadata = retail.query_metadata();
        std::printf("University: %zu triangles, %zu query meshes (C++ RWCM decode + retail_collision_world)\n", university_triangles->size(),
                    university_metadata->meshes.size());
    }
    bool available(std::uint32_t world) const { return worlds.count(world) != 0; }
    const bw::BoardWorld& world(std::uint32_t index) const { return *worlds.at(index); }
    rs::Scene scene(std::uint32_t index) const { return rs::Scene{&world(index), &settings}; }
};

void state(Writer& w, const rs::History& h) {
    w(h.current_orientation);
    w(h.current_position);
    w(h.cooldown());
    w(static_cast<std::uint32_t>(h.entries().size()));
    for (const rs::Candidate& c : h.entries()) w(c);
}

// W / T / M / E: the query worlds (the offboard contacts replay's world records).
void build_world(Replay& R, const std::string& tag, Line& L) {
    Reader& r = L.r;
    if (tag == "W") {
        Replay::Building b;
        b.index = r.u();
        b.kind = r.u();
        b.triangles = r.u();
        b.meshes = r.u();
        b.edges = r.u();
        b.island_flags = r.u();
        b.metadata.island_flags = b.island_flags;
        if (b.kind == 0) R.load_university();
        b.available = b.kind == 1 || R.university_triangles.has_value();
        if (b.kind == 0 && b.available) {
            Writer w;
            w(static_cast<std::uint32_t>(R.university_triangles->size()));
            w(static_cast<std::uint32_t>(R.university_metadata->meshes.size()));
            r.i = 2;
            L.expect(w);
            r.i = r.w.size();
        }
        R.building = std::move(b);
        return;
    }
    Replay::Building& b = *R.building;
    if (tag == "T") {
        bw::WorldTriangle t;
        t.vertices = {r.v3(), r.v3(), r.v3()};
        const std::uint16_t surface = static_cast<std::uint16_t>(r.u());
        t.tag = surface;
        const auto checked = bw::WorldTriangle::from_vertices(t.vertices, t.tag);
        if (!checked) throw std::runtime_error("inline triangle rejected by from_vertices");
        b.inline_triangles.push_back(*checked);
        b.inline_surfaces.push_back(surface);
    } else if (tag == "M") {
        bw::QueryMesh m;
        const std::size_t k = b.metadata.meshes.size();
        const bool retail = b.kind == 0 && b.available;
        if (retail) {
            if (k >= R.university_metadata->meshes.size()) throw std::runtime_error("more meshes than the C++ partition");
            const bw::QueryMesh& c = R.university_metadata->meshes[k];
            Words hash_words;
            for (std::size_t i = c.triangle_range.start; i < c.triangle_range.end; ++i) {
                for (const Vector3& p : (*R.university_triangles)[i].vertices) {
                    hash_words.push_back(std::bit_cast<std::uint32_t>(p.x));
                    hash_words.push_back(std::bit_cast<std::uint32_t>(p.y));
                    hash_words.push_back(std::bit_cast<std::uint32_t>(p.z));
                }
                hash_words.push_back(R.university_metadata->packed_surfaces[i]);
            }
            m = c;
            Writer w;
            w(static_cast<std::uint32_t>(c.triangle_range.start));
            w(static_cast<std::uint32_t>(c.triangle_range.end));
            w(c.local_bounds.min);
            w(c.local_bounds.max);
            L.expect(w);
            m.pool = static_cast<bw::QueryPool>(r.u()); // the variant's test attributes are inputs
            m.matching_group = static_cast<std::int32_t>(r.u());
            m.rejection_flags = r.u();
            m.geometry = r.u();
            if (b.index == 0 && !(m.pool == c.pool && m.matching_group == c.matching_group && m.rejection_flags == c.rejection_flags &&
                                  m.geometry == c.geometry))
                throw std::runtime_error("University mesh attributes differ from the C++ partition");
            Writer h;
            h(fnv(hash_words));
            L.expect(h);
        } else {
            m.triangle_range.start = r.u();
            m.triangle_range.end = r.u();
            m.local_bounds.min = r.v3();
            m.local_bounds.max = r.v3();
            m.pool = static_cast<bw::QueryPool>(r.u());
            m.matching_group = static_cast<std::int32_t>(r.u());
            m.rejection_flags = r.u();
            m.geometry = r.u();
            if (b.kind == 1) {
                Words hash_words;
                for (std::size_t i = m.triangle_range.start; i < m.triangle_range.end && i < b.inline_triangles.size(); ++i) {
                    for (const Vector3& p : b.inline_triangles[i].vertices) {
                        hash_words.push_back(std::bit_cast<std::uint32_t>(p.x));
                        hash_words.push_back(std::bit_cast<std::uint32_t>(p.y));
                        hash_words.push_back(std::bit_cast<std::uint32_t>(p.z));
                    }
                    hash_words.push_back(b.inline_surfaces[i]);
                }
                Writer h;
                h(fnv(hash_words));
                L.expect(h);
            } else {
                r.u(); // hash of an unavailable decoded world
            }
        }
        b.metadata.meshes.push_back(m);
    } else if (tag == "E") {
        bw::EdgeSegment e;
        e.start = r.v3();
        e.end = r.v3();
        e.local_bounds.min = r.v3();
        e.local_bounds.max = r.v3();
        b.metadata.static_edges.push_back(e);
    }
    if (b.metadata.meshes.size() == b.meshes && b.metadata.static_edges.size() == b.edges && (b.kind == 0 || b.inline_triangles.size() == b.triangles)) {
        if (b.available) {
            std::vector<bw::WorldTriangle> triangles = b.kind == 0 ? *R.university_triangles : std::move(b.inline_triangles);
            b.metadata.packed_surfaces = b.kind == 0 ? R.university_metadata->packed_surfaces : std::move(b.inline_surfaces);
            R.worlds[b.index] = std::make_unique<bw::BoardWorld>(std::move(triangles), std::move(b.metadata));
            std::printf("world %u built: %zu triangles, %zu meshes, %zu edges\n", b.index, R.worlds[b.index]->triangles().size(),
                        R.worlds[b.index]->query_metadata().meshes.size(), R.worlds[b.index]->query_metadata().static_edges.size());
        }
        R.building.reset();
    }
}

void replay(Replay& R, const std::string& tag, Line& L) {
    Reader& r = L.r;
    Writer w;
    if (tag == "W" || tag == "T" || tag == "M" || tag == "E") {
        build_world(R, tag, L);
        return;
    }
    if (tag == "RQ") {
        const std::uint32_t index = r.u();
        rs::Probe probe;
        probe.start = r.v4();
        probe.end = r.v4();
        probe.radius = r.f();
        const std::uint32_t matching = r.u();
        const auto hit = rs::query(R.world(index), probe, matching);
        w(hit.has_value());
        if (hit) {
            w(hit->geometry.position);
            w(hit->geometry.normal);
            w(hit->geometry.fraction);
            w(hit->geometry.volume_parameter);
            w(static_cast<std::uint32_t>(hit->packed_surface));
            w(static_cast<std::uint32_t>(hit->mesh_index));
            for (const auto& c : hit->support_frame.columns) w(c);
            w(hit->support_frame.translation);
        }
    } else if (tag == "RG") {
        const std::uint32_t index = r.u();
        const Matrix t = r.m();
        const auto ground = R.scene(index).ground(t);
        w(ground.has_value());
        if (ground) {
            w(ground->position);
            w(ground->offboard);
        }
    } else if (tag == "RE") {
        const std::uint32_t index = r.u();
        const Matrix t = r.m();
        w(R.scene(index).edges(t));
    } else if (tag == "RH") {
        const Matrix m = r.m();
        const V4 v = r.v4();
        w(rs::heading(m, v));
    } else if (tag == "RF") {
        Matrix m = r.m();
        rs::flip(m);
        w(m);
    } else if (tag == "RT") {
        const Matrix requested = r.m();
        const std::uint32_t flags = r.u();
        const Matrix spawn = rs::horizontal_spawn(requested);
        w(spawn);
        w(rs::match_board_stance(spawn, flags));
    } else if (tag == "HN") {
        R.history_world = r.u();
        R.history.emplace(r.candidate());
    } else if (tag == "HO") {
        rs::Observation o;
        o.measurements = static_cast<std::int32_t>(r.u());
        o.root_position = r.v4();
        o.com_position = r.v4();
        o.teleport_requested = r.b();
        o.physical_state = r.u();
        o.state_frames = r.u();
        o.ground_suppressed = r.b();
        o.offboard_correction = r.b();
        o.ground_category = r.u();
        o.foot_categories = {r.u(), r.u()};
        o.riding_transform = r.m();
        o.offboard_transform = r.m();
        o.stance = r.u();
        o.alternate_world = r.b();
        const std::uint32_t minimum = r.u();
        const std::size_t before = R.history->entries().size();
        const std::int32_t cooldown_before = R.history->cooldown();
        rs::Scene scene = R.scene(R.history_world);
        R.history->observe(o, minimum, scene);
        if (R.history->cooldown() == 20 && (R.history->entries().size() != before || cooldown_before != 20)) ++R.inserted;
        state(w, *R.history);
    } else if (tag == "HD") {
        const std::int32_t measurements = static_cast<std::int32_t>(r.u());
        const V4 root = r.v4();
        w(R.history->recording_due(measurements, root));
        state(w, *R.history);
    } else if (tag == "HI") {
        R.history->insert(r.candidate());
        state(w, *R.history);
    } else if (tag == "HA") {
        const std::uint32_t stance = r.u();
        rs::Scene scene = R.scene(R.history_world);
        const rs::Candidate selected = R.history->automatic(stance, scene);
        if (selected.score == 0.f && selected.transform[3] == R.history->current_position) ++R.automatic_current;
        w(selected);
        state(w, *R.history);
    } else if (tag == "CN") {
        R.compass = cn::Compass{};
    } else if (tag == "CO") {
        const float dt = r.f();
        const V4 position = r.v4(), forward = r.v4(), camera = r.v4();
        const float look_x = r.f();
        const std::uint32_t selected = r.u();
        const bool air_flag = r.b();
        const V4 look_target = r.v4(), velocity = r.v4();
        cn::update_orbit(R.compass, dt, position, camera, look_x, selected);
        cn::update_follow(R.compass, position, camera, selected, air_flag, look_target, velocity);
        R.compass.headings[8] = cn::camera_heading_8(position, forward, camera);
        w(R.compass.headings[6]);
        w(R.compass.headings[7]);
        w(R.compass.headings[8]);
        w(R.compass.orbit_position);
        w(R.compass.orbit_delta);
    } else if (tag == "CR") {
        const Matrix root = r.m();
        const std::uint32_t flags = r.u();
        w(cn::effective_skeleton_root(root, flags));
    } else if (tag == "CP") {
        const Matrix physical = r.m(), root = r.m();
        const bool wiping = r.b(), state_75 = r.b();
        w(cn::subject_transform(R.previous_physical, root, wiping, state_75));
        R.previous_physical = physical;
    } else {
        throw std::runtime_error("unknown trace tag " + tag);
    }
    L.expect(w);
}

bool world_tag(const std::string& tag) { return tag == "RQ" || tag == "RG" || tag == "RE"; }
} // namespace

// ==== bug-scan ==== TU3 respawn rules the Rust recording predates (it replays with the rust_parity switches set).
int tu3_respawn_checks() {
    namespace ref = skate3::viewer::reference;
    int failures = 0;
    { // TeleportPlayerNow 82DB8A90: a near-vertical At keeps the identity axes; the 0.1 m clearance still applies.
        rs::Matrix requested = ref::kIdentity;
        requested[0] = {0.f, 0.f, -1.f, 0.f};
        requested[1] = {1.f, 0.f, 0.f, 0.f};
        requested[2] = {0.f, 1.f, 0.f, 0.f};
        requested[3] = {5.f, 2.f, 7.f, 0.f};
        const rs::Matrix m = rs::horizontal_spawn(requested);
        if (m[0] != ref::kIdentity[0] || m[1] != ref::kIdentity[1] || m[2] != ref::kIdentity[2] || m[3][0] != 5.f || m[3][1] != 2.f + 0.1f) {
            std::puts("FAIL TU3 82DB8A90: vertical At does not keep the identity axes");
            ++failures;
        }
    }
    { // 82BFB35C: a category-8 ground checkpoint records 82591E30(true), the off-board frame.
        struct Scene {
            bool location(const rs::Matrix&) const { return true; }
            bool edges(const rs::Matrix&) const { return true; }
            bool ground(const rs::Matrix&) const { return true; }
        } scene;
        rs::History history(rs::Candidate{ref::kIdentity, 0u, false, 0.f});
        rs::Observation ob;
        ob.measurements = 200;
        ob.root_position = {10.f, 0.f, 10.f, 0.f};
        ob.physical_state = 100;
        ob.state_frames = 100;
        ob.ground_category = 8;
        ob.riding_transform = ref::kIdentity;
        ob.riding_transform[3] = {1.f, 1.f, 1.f, 0.f};
        ob.offboard_transform = ref::kIdentity;
        ob.offboard_transform[3] = {2.f, 2.f, 2.f, 0.f};
        for (int i = 0; i < 30 && history.entries().size() < 2; ++i) history.observe(ob, 15u, scene);
        if (history.entries().size() != 2 || history.entries().back().transform[3][0] != 2.f || !history.entries().back().offboard) {
            std::puts("FAIL TU3 82BFB35C: category-8 checkpoint does not record the off-board frame");
            ++failures;
        }
    }
    ref::rust_parity::spawn_ri_fallback = true;
    ref::rust_parity::respawn_degenerate_edges = true;
    ref::rust_parity::checkpoint_category8_riding_frame = true;
    return failures;
}

int main(int argc, char** argv) {
    if (tu3_respawn_checks() != 0) return 1;
    if (argc < 2) {
        std::puts("SKIP: no trace argument");
        return 0;
    }
    const std::filesystem::path trace = argv[1];
    std::ifstream in(trace, std::ios::binary);
    if (!in) {
        std::printf("SKIP: %s absent\n", trace.string().c_str());
        return 0;
    }
    const auto start = std::chrono::steady_clock::now();
    std::optional<skate3::anim::StockCollections> data;
    if (argc >= 3 && std::filesystem::exists(argv[2])) data.emplace(skate3::anim::StockCollections::load(argv[2]));
    else std::puts("db.big absent: the RS settings are replayed from the trace without the stock comparison");
    Replay R;
    if (argc >= 4) R.university = argv[3];
    if (R.university.empty() || !std::filesystem::exists(R.university)) std::puts("University package absent: records on worlds 0 and 1 skipped");
    std::map<std::string, Totals> totals;
    std::map<std::string, std::size_t> skipped;
    std::string line, tag;
    Words words;
    std::size_t number = 0;
    try {
        while (std::getline(in, line)) {
            ++number;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty() || line[0] == '#') continue;
            if (!parse_line(line, tag, words)) throw std::runtime_error("malformed trace line " + std::to_string(number));
            if (tag == "RS") {
                Reader r{words};
                R.settings = {r.f(), r.f(), r.f(), r.f(), r.u()};
                if (!data) {
                    ++skipped[tag];
                    continue;
                }
                Reader again{words};
                Line L{again, totals[tag], tag, number};
                const rs::Settings s = rs::Settings::load(*data);
                Writer w;
                w(s.height);
                w(s.radius);
                w(s.drop);
                w(s.normal_y);
                w(s.minimum_frames);
                L.expect(w);
                L.finish();
                continue;
            }
            if (world_tag(tag) && !R.available(words.at(0))) {
                ++skipped[tag];
                continue;
            }
            if (tag == "HN") R.history_available = R.available(words.at(0));
            if ((tag == "HN" || tag == "HO" || tag == "HD" || tag == "HI" || tag == "HA") && !R.history_available) {
                ++skipped[tag];
                continue;
            }
            Reader r{words};
            Line L{r, totals[tag], tag, number};
            replay(R, tag, L);
            L.finish();
        }
    } catch (const std::exception& e) {
        std::printf("FAIL: line %zu: %s\n", number, e.what());
        return 1;
    }
    std::size_t lines = 0, total_words = 0, bad_words = 0, bad_lines = 0;
    for (const auto& [name, t] : totals) {
        std::printf("%-3s records %7zu words %10zu mismatched words %6zu lines %4zu%s%s\n", name.c_str(), t.lines, t.words, t.mismatched_words,
                    t.mismatched_lines, t.first.empty() ? "" : "  first: ", t.first.c_str());
        lines += t.lines;
        total_words += t.words;
        bad_words += t.mismatched_words;
        bad_lines += t.mismatched_lines;
    }
    for (const auto& [name, n] : skipped) std::printf("skipped %-3s %zu\n", name.c_str(), n);
    std::printf("coverage: %zu history insertions, %zu automatic selections at the current position\n", R.inserted, R.automatic_current);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("respawn_camera_vs_rust: %zu records, %zu words, %zu mismatched words in %zu records (%.1f s)\n", lines, total_words, bad_words,
                bad_lines, seconds);
    return bad_words == 0 ? 0 : 1;
}
