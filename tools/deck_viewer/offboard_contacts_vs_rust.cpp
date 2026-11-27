// offboard_contacts_vs_rust: replays the private Rust reference trace
// (research/private/offboard-ref-stage/contacts: the read-only skate-core contact toolkit and
// BoardWorld query metadata, plus verbatim copies of the crate-private skate-game StaticScene,
// ground_query scene, ground_sync SceneService and ground_geometry State, and skate_world.rs
// retail_collision_world) through tools/deck_viewer/offboard_contacts.{hpp,cpp} and requires
// every output word to be bit-identical.
// Arguments: <trace> <db.big> <University.skate>. Skips (exit 0) when the trace is absent.
// Without the University package the records on its two worlds are skipped (counted); without
// db.big the S record and the Ground geometry sessions are skipped.
// Every struct's field order below (fields()) is its Rust declaration order, the order the
// harness's `Put` writes; std::optional = flag word, then the value only when present;
// std::vector = count, then the elements; usize = one word.
#include "offboard_contacts.hpp"
#include "skate3/assets/skate_map.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace {
namespace ob = skate3::viewer::reference::offboard;
namespace ct = ob::contact_toolkit;
namespace gq = ob::ground_query;
namespace gs = ob::ground_query_scene;
namespace bw = ob::board_world;
namespace tj = skate3::viewer::reference::trajectory;
using Words = std::vector<std::uint32_t>;
using ob::Vector;
using ob::Vector3;

// ---------------------------------------------------------------- field lists (Rust order)
template <class V> void fields(V& v, Vector3& t) { v(t.x); v(t.y); v(t.z); }
template <class V> void fields(V& v, tj::Trajectory& t) { v(t.position); v(t.velocity); v(t.acceleration); v(t.duration); }
template <class V> void fields(V& v, tj::QueryRequest& t) { v(t.trajectory); v(t.radius); v(t.start_error); v(t.end_error); }
template <class V> void fields(V& v, tj::QueryResult& t) {
    v(t.contact_position); v(t.contact_normal); v(t.landing_normal); v(t.contact_time); v(t.contact_transform); v(t.contact_frame);
    v(t.surface); v(t.geometry);
}
template <class V> void fields(V& v, ct::Input& t) {
    v(t.position); v(t.forward); v(t.up); v(t.right); v(t.velocity); v(t.animation_up); v(t.animation_right);
}
template <class V> void fields(V& v, ct::LineProbe& t) { v(t.start); v(t.end); v(t.radius); }
template <class V> void fields(V& v, ct::Descriptor& t) { v(t.line); v(t.forward_index); v(t.reverse_index); }
template <class V> void fields(V& v, ct::Batch& t) {
    v(t.input); v(t.matching_group); v(t.mesh_reject_mask); v(t.trajectories); v(t.lines); v(t.secondary); v(t.primary);
}
template <class V> void fields(V& v, ct::ProbeLayout& t) { v(t.trajectories); v(t.secondary); v(t.primary); }
template <class V> void fields(V& v, ct::LineHit& t) { v(t.position); v(t.normal); v(t.fraction); v(t.surface); v(t.mesh_frame); v(t.geometry); }
template <class V> void fields(V& v, ct::QueryResults& t) { v(t.trajectories); v(t.lines); v(t.edges); }
template <class V> void fields(V& v, ob::ContactPrefix& t) {
    v(t.position); v(t.normal); v(t.support_frame); v(t.target_position); v(t.target_normal); v(t.edge_position);
    v(t.edge_normal); v(t.scalar_160); v(t.kind_164); v(t.distance_168); v(t.distance_172); v(t.flags_176); v(t.support_180);
}
template <class V> void fields(V& v, ct::ContactSample& t) {
    v(t.position); v(t.normal); v(t.forward_distance); v(t.height); v(t.flags); v(t.sort_distance);
}
template <class V> void fields(V& v, ct::Samples& t) { v(t.ground); v(t.other); v(t.original_ground_count); }
template <class V> void fields(V& v, ct::candidate::Candidate& t) {
    v(t.position); v(t.normal); v(t.direction); v(t.flags); v(t.low); v(t.high); v(t.order); v(t.segment); v(t.kind);
}
template <class V> void fields(V& v, ct::classification::History& t) { v(t.accepted); v(t.samples); v(t.cursor); }
template <class V> void fields(V& v, ct::profile::Segment& t) { v(t.kind); v(t.start); v(t.end); v(t.direction); v(t.normal); v(t.length); }
template <class V> void fields(V& v, gq::Frame& t) { v(t.right); v(t.up); v(t.forward); v(t.position); }
template <class V> void fields(V& v, gq::QueryContext& t) { v(t.selection_flags_2948); v(t.matching_id_2952); }
template <class V> void fields(V& v, gq::Edge& t) { v(t.start); v(t.end); }
template <class V> void fields(V& v, gq::EdgeSearch& t) { v(t.min); v(t.max); v(t.frame); v(t.context); v(t.narrow_forward); }
template <class V> void fields(V& v, gq::EdgeSelection& t) { v(t.edge); v(t.closest); }
template <class V> void fields(V& v, gq::Line& t) { v(t.start); v(t.end); v(t.radius); }
template <class V> void fields(V& v, gq::GroundQueryPacket& t) { v(t.context); v(t.center); v(t.up); v(t.tangent); v(t.lines); }
template <class V> void fields(V& v, gq::LineHit& t) { v(t.position); v(t.face_normal); v(t.fraction); v(t.packed_surface); }
template <class V> void fields(V& v, gq::GroundGeometry& t) { v(t.frame); v(t.kind); v(t.flag26); v(t.flag27); v(t.flag28); }
template <class V> void fields(V& v, gq::ConsumeInput& t) {
    v(t.frame_80); v(t.contact_position_192); v(t.contact_flags_368); v(t.reach_364); v(t.previous_input_up_416);
}
template <class V> void fields(V& v, gq::GroundAdjustment& t) { v(t.state_752); v(t.state_753); v(t.state_754); v(t.frame_768); v(t.input_up_416); }
template <class V> void fields(V& v, bw::Bounds& t) { v(t.min); v(t.max); }
template <class V> void fields(V& v, bw::AffineTransform& t) { v(t.columns); v(t.translation); }

// ---------------------------------------------------------------- reader / writer
struct Reader {
    const Words& w;
    std::size_t i = 0;
    std::uint32_t u() {
        if (i >= w.size()) throw std::runtime_error("trace line too short");
        return w[i++];
    }
    float f() { return std::bit_cast<float>(u()); }
    void operator()(float& x) { x = f(); }
    void operator()(std::uint32_t& x) { x = u(); }
    void operator()(std::int32_t& x) { x = static_cast<std::int32_t>(u()); }
    void operator()(std::uint16_t& x) { x = static_cast<std::uint16_t>(u()); }
    void operator()(std::size_t& x) { x = u(); }
    void operator()(bool& x) { x = u() != 0u; }
    template <class T, std::size_t N> void operator()(std::array<T, N>& a) { for (auto& x : a) (*this)(x); }
    template <class A, class B> void operator()(std::pair<A, B>& p) { (*this)(p.first); (*this)(p.second); }
    template <class T> void operator()(std::optional<T>& o) {
        if (u() != 0u) {
            T value{};
            (*this)(value);
            o = value;
        } else {
            o.reset();
        }
    }
    template <class T> void operator()(std::vector<T>& v) {
        v.resize(u());
        for (auto& x : v) (*this)(x);
    }
    template <class T>
        requires requires(Reader& r, T& t) { fields(r, t); }
    void operator()(T& t) { fields(*this, t); }
    template <class T> T get() {
        T t{};
        (*this)(t);
        return t;
    }
};
struct Writer {
    Words w;
    std::vector<bool> real;
    void word(std::uint32_t x, bool is_real = false) {
        w.push_back(x);
        real.push_back(is_real);
    }
    void operator()(const float& x) { word(std::bit_cast<std::uint32_t>(x), true); }
    void operator()(const std::uint32_t& x) { word(x); }
    void operator()(const std::int32_t& x) { word(static_cast<std::uint32_t>(x)); }
    void operator()(const std::uint16_t& x) { word(x); }
    void operator()(const std::size_t& x) { word(static_cast<std::uint32_t>(x)); }
    void operator()(const bool& x) { word(x ? 1u : 0u); }
    template <class T, std::size_t N> void operator()(const std::array<T, N>& a) { for (const auto& x : a) (*this)(x); }
    template <class A, class B> void operator()(const std::pair<A, B>& p) { (*this)(p.first); (*this)(p.second); }
    template <class T> void operator()(const std::optional<T>& o) {
        if (o) {
            word(1u);
            (*this)(*o);
        } else {
            word(0u);
        }
    }
    template <class T> void operator()(const std::vector<T>& v) {
        word(static_cast<std::uint32_t>(v.size()));
        for (const auto& x : v) (*this)(x);
    }
    template <class T>
        requires requires(Writer& wr, T& t) { fields(wr, t); }
    void operator()(const T& t) { fields(*this, const_cast<T&>(t)); }
};

// ---------------------------------------------------------------- comparison
struct Totals {
    std::size_t lines = 0, words = 0, mismatched_words = 0, mismatched_lines = 0, nan_payload_words = 0;
    std::string first;
};
bool is_nan_word(std::uint32_t w) { return (w & 0x7F80'0000u) == 0x7F80'0000u && (w & 0x007F'FFFFu) != 0u; }
std::size_t dump_line() {
    std::size_t line = 0;
#ifdef _MSC_VER
    char* value = nullptr;
    std::size_t size = 0;
    if (_dupenv_s(&value, &size, "OFFBOARD_DUMP_LINE") == 0 && value) {
        line = static_cast<std::size_t>(std::strtoull(value, nullptr, 10));
        std::free(value);
    }
#else
    if (const char* value = std::getenv("OFFBOARD_DUMP_LINE")) line = static_cast<std::size_t>(std::strtoull(value, nullptr, 10));
#endif
    return line;
}
struct Line {
    Reader& r;
    Totals& totals;
    const std::string& tag;
    std::size_t number;
    std::size_t bad = 0;
    std::size_t expected_words = 0;
    std::size_t nan_payload = 0;
    std::string first;
    // Compare the next actual.size() trace words with the replay's words.
    void expect(const Writer& actual) {
        static const std::size_t dump = dump_line();
        for (std::size_t k = 0; k < actual.w.size(); ++k) {
            const std::uint32_t got = actual.w[k];
            const bool have = r.i < r.w.size();
            const std::uint32_t want = have ? r.w[r.i] : 0u;
            if (dump == number) std::printf("   [%zu] want %08X got %08X%s\n", r.i, want, got, want == got ? "" : "  <<");
            if (have) ++r.i;
            ++expected_words;
            // A NaN whose sign / payload differs: chosen by each compiler, not by the reference.
            if (have && want != got && actual.real[k] && is_nan_word(want) && is_nan_word(got)) {
                ++nan_payload;
                continue;
            }
            if (!have || want != got) {
                if (bad == 0) {
                    char text[200];
                    std::snprintf(text, sizeof text, "%s line %zu word %zu: expected %08X, got %08X", tag.c_str(), number,
                                  r.i - (have ? 1 : 0), want, got);
                    first = text;
                }
                ++bad;
            }
        }
    }
    template <class T> void expect_value(const T& value) {
        Writer w;
        w(value);
        expect(w);
    }
    void finish() {
        if (r.i != r.w.size()) {
            if (bad == 0) first = tag + " line " + std::to_string(number) + ": " + std::to_string(r.w.size() - r.i) + " trailing words";
            bad += r.w.size() - r.i;
            expected_words += r.w.size() - r.i;
        }
        ++totals.lines;
        totals.words += expected_words;
        totals.nan_payload_words += nan_payload;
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
struct Coverage {
    std::array<std::size_t, 10> kinds{};
    std::array<std::size_t, 12> prefix_bits{};
    std::array<std::size_t, 9> classified{};
    std::size_t submit_errors = 0, edges_present = 0, selections = 0, packets = 0, ground_hits = 0, scene_errors = 0;
};

struct Replay {
    std::filesystem::path university;
    const skate3::anim::StockCollections* data{};
    std::optional<std::vector<bw::WorldTriangle>> university_triangles;
    std::optional<bw::QueryMetadata> university_metadata;
    std::map<std::uint32_t, std::unique_ptr<bw::BoardWorld>> worlds;
    std::map<std::uint32_t, std::size_t> skipped;
    std::uint32_t current_world = 0;
    bool world_available = false;
    ct::Owner owner = [] { ct::Owner o; o.rust_reference_simplify = true; return o; }(); // the reference's 82D830A8 short-outgoing drop
    std::optional<ob::ground_geometry::State> geometry;
    Coverage coverage;

    // Pending world construction.
    struct Building {
        std::uint32_t index{}, kind{}, triangles{}, meshes{}, edges{}, island_flags{};
        std::vector<bw::WorldTriangle> inline_triangles;
        std::vector<std::uint16_t> inline_surfaces;
        bw::QueryMetadata metadata;
        bool available{};
    };
    std::optional<Building> building;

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
};

void state(Writer& w, const ct::Owner& owner) {
    w(owner.readiness());
    w(owner.has_pending());
    w(owner.prefix());
    w(owner.candidate_state());
    w(owner.history_state());
}
void collected(Writer& w, const std::optional<ct::Collected>& c) {
    if (c) {
        w(1u);
        w(c->prefix);
        w(c->samples);
    } else {
        w(0u);
    }
}
void note(Coverage& cov, const ob::ContactPrefix& p) {
    for (std::size_t b = 0; b < cov.prefix_bits.size(); ++b)
        if ((p.flags_176 >> b) & 1u) ++cov.prefix_bits[b];
    if (p.kind_164 < cov.classified.size()) ++cov.classified[p.kind_164];
}
struct ReplayScene {
    ct::QueryResults results;
    ct::QueryResults execute(const ct::Batch&) const { return results; }
};
struct RecordingScene {
    const ct::StaticScene* scene;
    mutable std::optional<std::pair<ct::Batch, ct::QueryResults>> last;
    ct::QueryResults execute(const ct::Batch& batch) const {
        ct::QueryResults r = scene->execute(batch);
        last.emplace(batch, r);
        return r;
    }
};

// Synthetic ground-query scene storage (GQ).
struct OwnedMesh {
    gq::Frame local_to_world, world_to_local;
    std::pair<Vector3, Vector3> bounds;
    std::int32_t group{};
    std::vector<bw::WorldTriangle> triangles;
    std::vector<std::uint16_t> surfaces;
};
struct OwnedBody {
    gq::Frame frame;
    std::pair<Vector3, Vector3> bounds;
    std::vector<gs::Segment> segments;
};
gs::Segment read_segment(Reader& r) {
    gs::Segment s;
    r(s.edge);
    r(s.local_bounds.min);
    r(s.local_bounds.max);
    return s;
}
OwnedBody read_body(Reader& r) {
    OwnedBody b;
    r(b.frame);
    r(b.bounds.first);
    r(b.bounds.second);
    const std::uint32_t n = r.u();
    for (std::uint32_t k = 0; k < n; ++k) b.segments.push_back(read_segment(r));
    return b;
}
gs::EdgeBody view(const OwnedBody& b) { return gs::EdgeBody{b.frame, gs::Bounds{b.bounds.first, b.bounds.second}, b.segments}; }

void replay(Replay& R, const std::string& tag, Line& L) {
    Reader& r = L.r;
    if (tag == "L") {
        L.expect_value(ct::ProbeLayout::stock());
    } else if (tag == "W") {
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
            Reader again{r.w, 2};
            Line check{again, L.totals, L.tag, L.number};
            check.expect(w);
            L.bad += check.bad;
            if (L.first.empty()) L.first = check.first;
        }
        R.building = std::move(b);
        if (R.building->triangles == 0 || (R.building->kind == 0 && R.building->meshes == 0)) throw std::runtime_error("empty world");
    } else if (tag == "T") {
        Replay::Building& b = *R.building;
        bw::WorldTriangle t;
        r(t.vertices[0]);
        r(t.vertices[1]);
        r(t.vertices[2]);
        const std::uint16_t surface = static_cast<std::uint16_t>(r.u());
        t.tag = surface;
        const auto checked = bw::WorldTriangle::from_vertices(t.vertices, t.tag);
        if (!checked) throw std::runtime_error("inline triangle rejected by from_vertices");
        b.inline_triangles.push_back(*checked);
        b.inline_surfaces.push_back(surface);
    } else if (tag == "M" || tag == "E") {
        Replay::Building& b = *R.building;
        if (tag == "M") {
            bw::QueryMesh m;
            const std::size_t k = b.metadata.meshes.size();
            const bool retail = b.kind == 0 && b.available;
            if (retail && k >= R.university_metadata->meshes.size()) throw std::runtime_error("more meshes than the C++ partition");
            // Outputs for decoded worlds: range, bounds, hash (and for world 0 the retail
            // attributes); inputs for inline worlds and the variant's attributes.
            Writer w;
            if (retail) {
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
                w(c.triangle_range.start);
                w(c.triangle_range.end);
                w(c.local_bounds.min);
                w(c.local_bounds.max);
                if (b.index == 0) {
                    w(static_cast<std::uint32_t>(c.pool));
                    w(c.matching_group);
                    w(c.rejection_flags);
                    w(c.geometry);
                    w(fnv(hash_words));
                    L.expect(w);
                } else {
                    L.expect(w);
                    m.pool = static_cast<bw::QueryPool>(r.u());
                    r(m.matching_group);
                    r(m.rejection_flags);
                    r(m.geometry);
                    Writer h;
                    h(fnv(hash_words));
                    L.expect(h);
                }
            } else {
                r(m.triangle_range.start);
                r(m.triangle_range.end);
                r(m.local_bounds.min);
                r(m.local_bounds.max);
                m.pool = static_cast<bw::QueryPool>(r.u());
                r(m.matching_group);
                r(m.rejection_flags);
                r(m.geometry);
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
        } else {
            bw::EdgeSegment e;
            r(e.start);
            r(e.end);
            r(e.local_bounds.min);
            r(e.local_bounds.max);
            b.metadata.static_edges.push_back(e);
        }
        // Complete the world after its last record.
        if (b.metadata.meshes.size() == b.meshes && b.metadata.static_edges.size() == b.edges &&
            (b.kind == 0 || b.inline_triangles.size() == b.triangles)) {
            if (b.available) {
                std::vector<bw::WorldTriangle> triangles = b.kind == 0 ? *R.university_triangles : std::move(b.inline_triangles);
                b.metadata.packed_surfaces = b.kind == 0 ? R.university_metadata->packed_surfaces : std::move(b.inline_surfaces);
                R.worlds[b.index] = std::make_unique<bw::BoardWorld>(std::move(triangles), std::move(b.metadata));
                std::printf("world %u built: %zu triangles, %zu meshes, %zu edges, triangle margin %08X\n", b.index,
                            R.worlds[b.index]->triangles().size(), R.worlds[b.index]->query_metadata().meshes.size(),
                            R.worlds[b.index]->query_metadata().static_edges.size(),
                            std::bit_cast<std::uint32_t>(R.worlds[b.index]->maximum_triangle_margin()));
            }
            R.building.reset();
        }
    } else if (tag == "TS") {
        R.current_world = r.u();
        R.world_available = R.current_world == 0xFFFFFFFFu || R.available(R.current_world);
        R.owner = ct::Owner{};
        R.owner.rust_reference_simplify = true;
    } else if (tag == "TB" || tag == "TR" || tag == "TF" || tag == "DR") {
        Writer w;
        if (tag == "DR") {
            R.owner.reset_history();
        } else {
            if (tag == "TF") {
                collected(w, R.owner.refresh());
            } else {
                ct::Owner copy = R.owner;
                collected(w, copy.refresh());
                if (tag == "TB") R.owner.begin_input(); else R.owner.reset_history();
            }
        }
        state(w, R.owner);
        L.expect(w);
        note(R.coverage, R.owner.prefix());
    } else if (tag == "TU") {
        const ct::Input input = r.get<ct::Input>();
        const std::int32_t group = static_cast<std::int32_t>(r.u());
        const ct::StaticScene scene(R.world(R.current_world));
        RecordingScene recording{&scene, std::nullopt};
        Writer w;
        try {
            R.owner.submit(input, group, recording);
            w(1u);
            w(recording.last->first);
            w(recording.last->second);
            if (!recording.last->second.edges.empty()) ++R.coverage.edges_present;
        } catch (const std::runtime_error&) {
            w(0u);
            ++R.coverage.submit_errors;
        }
        state(w, R.owner);
        L.expect(w);
    } else if (tag == "DS") {
        const ct::Input input = r.get<ct::Input>();
        const std::int32_t group = static_cast<std::int32_t>(r.u());
        const ct::QueryResults results = r.get<ct::QueryResults>();
        // Owner::refresh, stage by stage, on copies of the retained state.
        const ct::Batch batch = R.owner.layout().prepare(input, group);
        ct::candidate::Candidate retained = R.owner.candidate_state();
        ct::classification::History history = R.owner.history_state();
        ob::ContactPrefix prefix = ob::ContactPrefix::reset();
        ct::consume_support(prefix, batch.input, results.trajectories, retained.flags);
        Writer w;
        w(prefix);
        ct::Samples samples = ct::collection::collect(batch, R.owner.layout(), results);
        w(samples);
        ct::infill::insert_obstacles(batch.input, samples);
        w(samples);
        ct::infill::correct_normals(batch.input, samples);
        w(samples);
        const auto [obstruction, active] = ct::profile::simplify(batch.input, samples.ground, true);
        w(samples);
        w(obstruction);
        w(static_cast<std::uint32_t>(active));
        prefix.distance_172 = obstruction;
        const ct::profile::Profile profile = ct::profile::build(batch.input, std::span<const ct::ContactSample>(samples.ground.data(), active));
        w(profile.segments);
        w(static_cast<std::uint32_t>(profile.last_ground));
        std::vector<ct::candidate::Candidate> candidates = ct::generation::generate(batch.input, profile, prefix, obstruction, retained.flags);
        w(candidates);
        for (const auto& c : candidates)
            if (c.kind < R.coverage.kinds.size()) ++R.coverage.kinds[c.kind];
        ct::publication::publish(batch.input, profile, samples, candidates, obstruction, retained, history, prefix);
        w(candidates);
        w(prefix);
        w(retained);
        w(history);
        R.owner.submit(input, group, ReplayScene{results});
        const auto c = R.owner.refresh();
        collected(w, c);
        state(w, R.owner);
        L.expect(w);
        note(R.coverage, R.owner.prefix());
    } else if (tag == "SL") {
        const std::uint32_t index = r.u();
        const std::int32_t group = static_cast<std::int32_t>(r.u());
        const auto lines = r.get<std::vector<gq::Line>>();
        Writer w;
        try {
            const auto hits = ct::StaticScene(R.world(index)).lines(lines, group);
            w(1u);
            w(hits);
        } catch (const std::runtime_error&) {
            w(0u);
            ++R.coverage.scene_errors;
        }
        L.expect(w);
    } else if (tag == "ST") {
        const std::uint32_t index = r.u();
        const tj::QueryRequest request = r.get<tj::QueryRequest>();
        const std::int32_t group = static_cast<std::int32_t>(r.u());
        const std::uint32_t reject = r.u();
        Writer w;
        try {
            const tj::QueryResult result = ct::StaticScene(R.world(index)).trajectory(request, group, reject);
            w(1u);
            w(result);
        } catch (const std::runtime_error&) {
            w(0u);
            ++R.coverage.scene_errors;
        }
        L.expect(w);
    } else if (tag == "GS") {
        R.current_world = r.u();
        R.world_available = R.available(R.current_world);
        R.geometry = ob::ground_geometry::State::load(*R.data);
        R.geometry->rust_reference_line_4 = true; // replay the reference's 82C20C08 line-4 test (TU3 uses line 5)
    } else if (tag == "GR") {
        R.geometry->reset();
    } else if (tag == "GC") {
        const gq::ConsumeInput input = r.get<gq::ConsumeInput>();
        std::optional<gq::GroundGeometry> geometry;
        if (const auto& pending = R.geometry->pending()) geometry = gq::interpret_hits(pending->first, pending->second, true);
        Writer w;
        w(geometry);
        w(R.geometry->consume(input));
        L.expect(w);
    } else if (tag == "GU") {
        const ob::Frame frame = r.get<ob::Frame>();
        const Vector velocity = r.get<Vector>();
        const gq::QueryContext context = r.get<gq::QueryContext>();
        const std::uint32_t flags = r.u();
        const bw::BoardWorld& world = R.world(R.current_world);
        const gq::Frame f = ob::ground_geometry::query_frame(frame);
        const gq::EdgeSearch search = gq::edge_search(f, context, ob::ground_geometry::xyz(velocity), flags);
        const gs::SceneService service{&world};
        const std::vector<gq::Edge> candidates = service.edge_candidates(search);
        const auto selection = gq::select_edge(search, candidates);
        std::optional<gq::GroundQueryPacket> packet;
        if (selection) packet = gq::prepare_packet(f, context, *selection, R.geometry->collision_offset());
        std::optional<std::array<std::optional<gq::LineHit>, 7>> hits;
        if (packet) hits = service.query_lines(*packet);
        Writer w;
        w(search);
        w(candidates);
        w(selection);
        w(packet);
        w(hits);
        bool ok = true;
        try {
            R.geometry->submit(world, frame, velocity, context, flags);
        } catch (const std::runtime_error&) {
            ok = false;
        }
        w(ok);
        w(R.geometry->pending());
        L.expect(w);
        if (!candidates.empty()) ++R.coverage.edges_present;
        if (selection) ++R.coverage.selections;
        if (packet) ++R.coverage.packets;
        if (hits)
            for (const auto& h : *hits) R.coverage.ground_hits += h.has_value();
    } else if (tag == "GQ") {
        std::array<std::vector<OwnedMesh>, 3> pools;
        for (auto& pool : pools) {
            const std::uint32_t n = r.u();
            for (std::uint32_t k = 0; k < n; ++k) {
                OwnedMesh m;
                r(m.local_to_world);
                r(m.world_to_local);
                r(m.bounds.first);
                r(m.bounds.second);
                r(m.group);
                const std::uint32_t count = r.u();
                for (std::uint32_t t = 0; t < count; ++t) {
                    bw::WorldTriangle tri;
                    r(tri.vertices);
                    m.triangles.push_back(tri);
                }
                r(m.surfaces);
                pool.push_back(std::move(m));
            }
        }
        const std::uint32_t island_flags = r.u();
        std::vector<gs::Segment> statics(r.u());
        for (auto& s : statics) s = read_segment(r);
        const bool alternate = r.u() != 0;
        std::vector<OwnedBody> dynamic, vehicles;
        std::vector<std::pair<bool, std::array<std::optional<std::pair<OwnedBody, std::int32_t>>, 2>>> alternates;
        if (alternate) {
            alternates.resize(r.u());
            for (auto& [enabled, choices] : alternates) {
                enabled = r.u() != 0;
                for (auto& choice : choices) {
                    if (r.u() != 0) {
                        OwnedBody body = read_body(r);
                        const std::int32_t group = static_cast<std::int32_t>(r.u());
                        choice.emplace(std::move(body), group);
                    }
                }
            }
        } else {
            dynamic.resize(r.u());
            for (auto& b : dynamic) b = read_body(r);
            vehicles.resize(r.u());
            for (auto& b : vehicles) b = read_body(r);
        }
        std::vector<std::tuple<std::uint32_t, bool, OwnedBody>> indexed(r.u());
        for (auto& [id, disabled, body] : indexed) {
            id = r.u();
            disabled = r.u() != 0;
            body = read_body(r);
        }
        const gq::EdgeSearch search = r.get<gq::EdgeSearch>();
        const gq::GroundQueryPacket packet = r.get<gq::GroundQueryPacket>();
        // Borrowed views.
        std::array<std::vector<gs::Mesh>, 3> meshes;
        for (std::size_t p = 0; p < 3; ++p)
            for (const OwnedMesh& m : pools[p])
                meshes[p].push_back(gs::Mesh{m.local_to_world, m.world_to_local, gs::Bounds{m.bounds.first, m.bounds.second}, m.group, m.triangles,
                                             m.surfaces});
        std::vector<gs::EdgeBody> dynamic_views, vehicle_views;
        for (const auto& b : dynamic) dynamic_views.push_back(view(b));
        for (const auto& b : vehicles) vehicle_views.push_back(view(b));
        std::vector<std::array<std::optional<gs::EdgeBody>, 2>> alternate_bodies;
        for (const auto& record : alternates) {
            std::array<std::optional<gs::EdgeBody>, 2> views;
            for (std::size_t k = 0; k < 2; ++k)
                if (record.second[k]) views[k] = view(record.second[k]->first);
            alternate_bodies.push_back(views);
        }
        std::vector<gs::AlternateRecord> records;
        for (std::size_t k = 0; k < alternates.size(); ++k) {
            gs::AlternateRecord record;
            record.enabled = alternates[k].first;
            for (std::size_t c = 0; c < 2; ++c)
                if (alternate_bodies[k][c]) record.choices[c] = std::make_pair(&*alternate_bodies[k][c], alternates[k].second[c]->second);
            records.push_back(record);
        }
        std::vector<gs::EdgeBody> indexed_bodies;
        for (const auto& entry : indexed) indexed_bodies.push_back(view(std::get<2>(entry)));
        std::vector<gs::IndexedEdgeBody> indexed_views;
        for (std::size_t k = 0; k < indexed.size(); ++k)
            indexed_views.push_back(gs::IndexedEdgeBody{std::get<0>(indexed[k]), std::get<1>(indexed[k]), &indexed_bodies[k]});
        gs::Scene scene;
        scene.ground_pool = meshes[0];
        scene.island_pool = meshes[1];
        scene.conditional_pool = meshes[2];
        scene.island_flags = island_flags;
        scene.static_edges = statics;
        scene.primary_edges = alternate ? gs::PrimaryEdges::alternate_records(records) : gs::PrimaryEdges::normal(dynamic_views, vehicle_views);
        scene.indexed_edges = indexed_views;
        Writer w;
        w(scene.edge_candidates(search));
        try {
            const auto hits = scene.query_lines(packet);
            w(1u);
            w(hits);
        } catch (const std::runtime_error&) {
            w(0u);
            ++R.coverage.scene_errors;
        }
        L.expect(w);
    } else if (tag == "WT") {
        const auto vertices = r.get<std::array<Vector3, 3>>();
        const std::uint32_t t = r.u();
        L.expect_value(bw::WorldTriangle::from_vertices(vertices, t).has_value());
    } else if (tag == "WV") {
        // QueryMetadata::validate through BoardWorld::with_query_metadata: 0 = Ok, k + 1 = message k.
        static const std::array<std::string_view, 7> messages{
            "Query surface count must equal canonical triangle count",
            "Query meshes must partition canonical triangles in supplied order",
            "BoardWorld static query meshes require identity transforms",
            "Invalid query mesh bounds",
            "Query mesh bounds exclude canonical triangle geometry",
            "Query metadata leaves canonical triangles unassigned",
            "Invalid authored query edge"};
        std::vector<bw::WorldTriangle> triangles(r.u());
        for (auto& t : triangles) {
            r(t.vertices);
            r(t.tag);
        }
        bw::QueryMetadata metadata;
        r(metadata.packed_surfaces);
        metadata.meshes.resize(r.u());
        for (auto& m : metadata.meshes) {
            r(m.triangle_range.start);
            r(m.triangle_range.end);
            r(m.local_to_world);
            r(m.world_to_local);
            r(m.local_bounds);
            r(m.matching_group);
            r(m.rejection_flags);
            r(m.geometry);
            m.pool = static_cast<bw::QueryPool>(r.u());
        }
        metadata.static_edges.resize(r.u());
        for (auto& e : metadata.static_edges) {
            r(e.start);
            r(e.end);
            r(e.local_bounds);
        }
        r(metadata.island_flags);
        std::uint32_t result = 0;
        try {
            const bw::BoardWorld world(std::move(triangles), std::move(metadata));
        } catch (const std::runtime_error& e) {
            const auto at = std::find(messages.begin(), messages.end(), std::string_view(e.what()));
            result = at == messages.end() ? 99u : static_cast<std::uint32_t>(at - messages.begin()) + 1u;
        }
        L.expect_value(result);
    } else if (tag == "BW") {
        const std::uint32_t index = r.u();
        const Vector3 start = r.get<Vector3>();
        const Vector3 end = r.get<Vector3>();
        const float radius = r.f();
        const bw::BoardWorld& world = R.world(index);
        const auto bounds = world.line_candidate_bounds(start, end, radius);
        Writer w;
        w(bounds);
        w(world.line_candidates(start, end, radius));
        w(world.candidate_mesh_indices(bounds));
        L.expect(w);
    } else if (tag == "GW") {
        const std::uint32_t index = r.u();
        const gq::EdgeSearch search = r.get<gq::EdgeSearch>();
        const gq::GroundQueryPacket packet = r.get<gq::GroundQueryPacket>();
        const gs::SceneService service{&R.world(index)};
        Writer w;
        w(service.edge_candidates(search));
        try {
            const auto hits = service.query_lines(packet);
            w(1u);
            w(hits);
        } catch (const std::runtime_error&) {
            w(0u);
            ++R.coverage.scene_errors;
        }
        L.expect(w);
    } else if (tag == "MT") {
        const float x = r.f();
        L.expect_value(ct::analyzer_math::tangent(x));
    } else if (tag == "MR") {
        const float x = r.f();
        const Vector v = r.get<Vector>();
        const Vector f = r.get<Vector>();
        Writer w;
        w(ct::analyzer_math::reciprocal(x));
        w(ct::analyzer_math::normalize(v, f));
        w(ct::detail::length(v));
        w(ct::detail::cross(v, f));
        w(ct::analyzer_math::madd(v, x, f));
        L.expect(w);
    } else if (tag == "MP") {
        const Vector p = r.get<Vector>(), n = r.get<Vector>(), a = r.get<Vector>(), b = r.get<Vector>();
        L.expect_value(ct::analyzer_math::plane_segment(p, n, a, b));
    } else if (tag == "MC") {
        const Vector a = r.get<Vector>(), b = r.get<Vector>(), n = r.get<Vector>();
        L.expect_value(ct::analyzer_math::clamp_normal(a, b, n));
    } else if (tag == "MI") {
        using P2 = std::array<float, 2>;
        const P2 a = r.get<P2>(), b = r.get<P2>(), c = r.get<P2>(), d = r.get<P2>();
        L.expect_value(ct::analyzer_math::intersection(a, b, c, d));
    } else if (tag == "MS") {
        ob::ContactPrefix prefix = r.get<ob::ContactPrefix>();
        const ct::Input input = r.get<ct::Input>();
        const auto hits = r.get<std::array<tj::QueryResult, 3>>();
        const std::uint32_t flags = r.u();
        ct::consume_support(prefix, input, hits, flags);
        L.expect_value(prefix);
    } else if (tag == "MV") {
        const ct::Input input = r.get<ct::Input>();
        const float height = r.f();
        const Vector a = r.get<Vector>(), b = r.get<Vector>();
        Writer w;
        w(ct::candidate::up_slope(input, height));
        w(ct::candidate::down_slope(input, height));
        w(ct::candidate::between_slope(input, a, b));
        L.expect(w);
    } else if (tag == "MX") {
        const auto tri = r.get<std::array<Vector, 3>>();
        L.expect_value(ct::triangle_normal(tri));
    } else if (tag == "MH") {
        const std::uint32_t n = r.u();
        std::vector<std::pair<Vector, std::uint32_t>> steps(n);
        for (auto& s : steps) r(s);
        ct::classification::History history;
        for (const auto& [direction, flags] : steps) {
            ob::ContactPrefix prefix = ob::ContactPrefix::reset();
            prefix.flags_176 = flags;
            history.classify(prefix, direction);
            Writer w;
            w(prefix);
            w(history);
            L.expect(w);
            if (prefix.kind_164 < R.coverage.classified.size()) ++R.coverage.classified[prefix.kind_164];
        }
    } else if (tag == "MW") {
        const ct::LineProbe probe = r.get<ct::LineProbe>();
        const auto hit = r.get<std::optional<ct::LineHit>>();
        const auto triangles = r.get<std::vector<std::array<Vector, 3>>>();
        const tj::QueryResult result = ct::query_sweep(
            probe, [&](const ct::LineProbe&) { return hit; }, [&](const Vector&, float) { return triangles; });
        L.expect_value(result);
    } else if (tag == "MA") {
        const ct::Input input = r.get<ct::Input>();
        const std::uint32_t n = r.u();
        ct::Samples samples;
        for (std::uint32_t k = 0; k < n; ++k) {
            const Vector position = r.get<Vector>();
            const Vector normal = r.get<Vector>();
            const std::uint32_t category = r.u();
            const float sort = r.f();
            const std::uint32_t provenance = r.u();
            L.expect_value(samples.insert(input, position, normal, category, sort, provenance));
        }
        L.expect_value(samples);
    } else {
        throw std::runtime_error("unknown trace tag " + tag);
    }
}

// The static index must match the full mesh walk even when one mesh spans many
// irrelevant triangles and the order of the pools differs from canonical mesh order.
void check_indexed_world_lines() {
    const auto floor = [](float x, float y) {
        return bw::WorldTriangle{{Vector3{x - 2.f, y, -2.f}, Vector3{x, y, 2.f}, Vector3{x + 2.f, y, -2.f}}, 0};
    };
    std::vector<bw::WorldTriangle> triangles{floor(0.f, 0.f), floor(0.f, 0.f), floor(0.f, 0.f)};
    bw::QueryMetadata metadata;
    metadata.packed_surfaces = {11, 21, 22};
    for (int i = 0; i < 1024; ++i) {
        triangles.push_back(floor(10.f + i, 0.f));
        metadata.packed_surfaces.push_back(23);
    }
    const std::size_t ground_end = triangles.size();
    triangles.push_back(floor(0.f, 0.5f));
    triangles.push_back(floor(0.f, 1.f));
    metadata.packed_surfaces.insert(metadata.packed_surfaces.end(), {31, 41});
    const bw::Bounds bounds{{-2.f, 0.f, -2.f}, {1035.f, 1.f, 2.f}};
    metadata.meshes = {
        {.triangle_range = {0, 1}, .local_bounds = bounds, .matching_group = 7, .pool = bw::QueryPool::Island},
        {.triangle_range = {1, ground_end}, .local_bounds = bounds, .matching_group = 7, .pool = bw::QueryPool::Ground},
        {.triangle_range = {ground_end, ground_end + 1}, .local_bounds = bounds, .matching_group = 7, .pool = bw::QueryPool::Conditional},
        {.triangle_range = {ground_end + 1, triangles.size()}, .local_bounds = bounds, .matching_group = 8, .pool = bw::QueryPool::Ground},
    };
    std::array<std::vector<gs::Mesh>, 3> pools;
    for (const auto& mesh : metadata.meshes) {
        const auto [start, end] = mesh.triangle_range;
        pools[static_cast<std::size_t>(mesh.pool)].push_back(
            {gq::IDENTITY, gq::IDENTITY, {bounds.min, bounds.max}, mesh.matching_group,
             std::span<const bw::WorldTriangle>(triangles).subspan(start, end - start),
             std::span<const std::uint16_t>(metadata.packed_surfaces).subspan(start, end - start)});
    }
    gq::GroundQueryPacket packet{};
    packet.context.matching_id_2952 = 7;
    packet.lines[0] = {{0.f, 2.f, 0.f}, {0.f, -2.f, 0.f}, 0.f};
    packet.lines[1] = {{0.f, 2.f, 0.f}, {0.f, -2.f, 0.f}, 0.25f};
    packet.lines[2] = {{-4.f, 2.f, 0.f}, {-4.f, -2.f, 0.f}, 0.25f};
    packet.lines[3] = {{0.f, 0.f, 0.f}, {0.f, 0.f, 0.f}, 0.25f};
    packet.lines[4] = {{1.06f, 2.f, 0.f}, {1.06f, -2.f, 0.f}, 0.25f};
    // Exercise a parallel thick sweep as well as the vertical probes.
    packet.lines[5] = {{0.f, 0.9f, 0.f}, {0.5f, 0.9f, 0.f}, 0.001f};
    for (const auto flags : {0u, 3u}) {
        metadata.island_flags = flags;
        const bw::BoardWorld world(triangles, metadata);
        const auto indexed = gs::WorldScene(world, {}).query_lines(packet);
        const auto reference = gs::lines::query_pools(
            {pools[0], pools[1], flags == 3 ? std::span<const gs::Mesh>(pools[2]) : std::span<const gs::Mesh>{}}, packet);
        Writer actual, expected;
        actual(indexed);
        expected(reference);
        const std::uint16_t surface = flags == 3 ? 31 : 21;
        if (actual.w != expected.w || !indexed[0] || indexed[0]->packed_surface != surface ||
            !indexed[1] || !indexed[4] || indexed[2] || indexed[3])
            throw std::runtime_error("Indexed Biped line results differ from the full mesh walk");
    }
}

// Records that need a world absent here (no University package / db.big).
bool needs_world(const std::string& tag) {
    return tag == "TU" || tag == "TB" || tag == "TR" || tag == "TF" || tag == "SL" || tag == "ST" || tag == "GU" || tag == "GC" || tag == "GR" ||
           tag == "BW" || tag == "GW";
}
} // namespace

int main(int argc, char** argv) {
    try {
        check_indexed_world_lines();
        std::puts("PASS: indexed Biped line queries match the full mesh walk");
    } catch (const std::exception& error) {
        std::printf("FAIL: %s\n", error.what());
        return 1;
    }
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
    if (argc >= 3 && std::filesystem::exists(argv[2])) {
        data.emplace(skate3::anim::StockCollections::load(argv[2]));
    } else {
        std::puts("db.big absent: S record and Ground geometry sessions skipped");
    }
    Replay R;
    if (argc >= 4) R.university = argv[3];
    if (R.university.empty() || !std::filesystem::exists(R.university))
        std::puts("University package absent: records on worlds 0 and 1 skipped");
    R.data = data ? &*data : nullptr;
    std::map<std::string, Totals> totals;
    std::map<std::string, std::size_t> skipped;
    std::string line, tag;
    Words words;
    std::size_t number = 0;
    bool geometry_session = false;
    try {
        while (std::getline(in, line)) {
            ++number;
            if (line.empty() || line[0] == '#') continue;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!parse_line(line, tag, words)) throw std::runtime_error("malformed trace line " + std::to_string(number));
            if (tag == "GS") geometry_session = data.has_value();
            if (tag == "S") {
                if (!data) {
                    ++skipped[tag];
                    continue;
                }
            }
            if (tag == "GS" || tag == "GU" || tag == "GC" || tag == "GR") {
                if (!geometry_session || (tag == "GS" ? !R.available(words.at(0)) : !R.world_available)) {
                    if (tag == "GS") R.world_available = false;
                    ++skipped[tag];
                    continue;
                }
            } else if (needs_world(tag)) {
                const bool have = (tag == "SL" || tag == "ST" || tag == "BW" || tag == "GW") ? R.available(words.at(0)) : R.world_available;
                if (!have) {
                    ++skipped[tag];
                    continue;
                }
            }
            Reader r{words};
            Line L{r, totals[tag], tag, number};
            if (tag == "S") {
                L.expect_value(ob::ground_geometry::State::load(*data).collision_offset());
            } else {
                replay(R, tag, L);
            }
            L.finish();
        }
    } catch (const std::exception& e) {
        std::printf("FAIL: line %zu: %s\n", number, e.what());
        return 1;
    }
    std::size_t lines = 0, total_words = 0, bad_words = 0, bad_lines = 0, nan_words = 0;
    for (const auto& [name, t] : totals) {
        std::printf("%-3s records %7zu words %10zu mismatched words %6zu lines %4zu nan-payload-only %5zu%s%s\n", name.c_str(), t.lines, t.words,
                    t.mismatched_words, t.mismatched_lines, t.nan_payload_words, t.first.empty() ? "" : "  first: ", t.first.c_str());
        lines += t.lines;
        total_words += t.words;
        bad_words += t.mismatched_words;
        bad_lines += t.mismatched_lines;
        nan_words += t.nan_payload_words;
    }
    for (const auto& [name, n] : skipped) std::printf("%-3s skipped %zu (data absent)\n", name.c_str(), n);
    const Coverage& c = R.coverage;
    std::printf("coverage: generated candidate kinds 0..9:");
    for (const std::size_t k : c.kinds) std::printf(" %zu", k);
    std::printf("\n          published kind_164 0..8:");
    for (const std::size_t k : c.classified) std::printf(" %zu", k);
    std::printf("\n          prefix flag bits 0..11:");
    for (const std::size_t k : c.prefix_bits) std::printf(" %zu", k);
    std::printf("\n          submit errors %zu, scene errors %zu, edge lists %zu, ground selections %zu, packets %zu, ground line hits %zu\n",
                c.submit_errors, c.scene_errors, c.edges_present, c.selections, c.packets, c.ground_hits);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("total: records %zu words %zu mismatched words %zu (lines %zu); f32 words differing only in NaN sign/payload %zu; %.1f s\n",
                lines, total_words, bad_words, bad_lines, nan_words, seconds);
    if (lines == 0) {
        std::puts("FAIL: empty trace");
        return 1;
    }
    return bad_words == 0 ? 0 : 1;
}
