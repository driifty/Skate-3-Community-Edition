// plants_vs_rust: replays the private Rust reference trace
// (research/private/plants-ref-stage: verbatim copies of the crate-private
// skate-game boneless / plant_skeleton / footplant / handplant code over the
// read-only skate-core leaves, with recorded trajectory queries and grind
// surface probes) through tools/deck_viewer/plants.hpp, requiring every output
// word to be bit-identical; the recorded callback requests must match too.
// The stock settings lines (SB / SF / SH) are compared with the
// anim::StockCollections loads from db.big.
// Usage: skate3_plants_tests TRACE.txt DB.BIG (exit 0 "skip" when either is absent).
#include "plants.hpp"
#include <cstdio>
#include <deque>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {
namespace rf = skate3::viewer::reference;
namespace pl = rf::plants;
namespace gr = rf::grind;
using Words = std::vector<std::uint32_t>;
using V = pl::V;
using F = rf::Frame;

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
    F t() { return {v(), v(), v(), v()}; }
    pl::Trajectory traj() {
        pl::Trajectory out;
        out.position = v();
        out.velocity = v();
        out.acceleration = v();
        out.duration = f();
        return out;
    }
    pl::QueryResult qres() {
        pl::QueryResult r;
        r.contact_position = v();
        r.contact_normal = v();
        r.landing_normal = v();
        r.contact_time = f();
        r.contact_transform = t();
        r.contact_frame = s();
        r.surface = u();
        r.geometry = u();
        return r;
    }
    pl::Primitive prim() {
        pl::Primitive p;
        p.start = v();
        p.end = v();
        const std::uint64_t lo = u(), hi = u();
        p.owner = lo | (hi << 32);
        return p;
    }
    template <std::size_t N>
    void graph(pl::Graph<N>& g) {
        for (auto& x : g.x) x = f();
        for (auto& y : g.y) y = f();
    }
    Words rest() { return Words(w.begin() + static_cast<std::ptrdiff_t>(i), w.end()); }
};
struct Writer {
    Words w;
    void u(std::uint32_t x) { w.push_back(x); }
    void s(std::int32_t x) { w.push_back(static_cast<std::uint32_t>(x)); }
    void f(float x) { w.push_back(std::bit_cast<std::uint32_t>(x)); }
    void b(bool x) { w.push_back(x ? 1u : 0u); }
    void v(const V& x) { for (const float y : x) f(y); }
    void t(const F& x) { for (const auto& c : x) v(c); }
    void traj(const pl::Trajectory& x) {
        v(x.position);
        v(x.velocity);
        v(x.acceleration);
        f(x.duration);
    }
    void qreq(const pl::QueryRequest& q) {
        traj(q.trajectory);
        f(q.radius);
        f(q.start_error);
        f(q.end_error);
    }
    void qres(const pl::QueryResult& r) {
        v(r.contact_position);
        v(r.contact_normal);
        v(r.landing_normal);
        f(r.contact_time);
        t(r.contact_transform);
        s(r.contact_frame);
        u(r.surface);
        u(r.geometry);
    }
    void prim(const pl::Primitive& p) {
        v(p.start);
        v(p.end);
        u(static_cast<std::uint32_t>(p.owner));
        u(static_cast<std::uint32_t>(p.owner >> 32));
    }
    template <std::size_t N>
    void graph(const pl::Graph<N>& g) {
        for (const float x : g.x) f(x);
        for (const float y : g.y) f(y);
    }
};

struct Totals {
    std::size_t lines = 0, words = 0, mismatched_words = 0, mismatched_lines = 0, calls = 0;
    std::vector<std::string> first;
};
void note(Totals& totals, const std::string& text) {
    if (totals.first.size() < 12) totals.first.push_back(text);
}
void compare(Totals& totals, const std::string& tag, std::size_t line, const Words& expected, const Words& actual) {
    ++totals.lines;
    totals.words += expected.size();
    std::size_t bad = expected.size() == actual.size() ? 0 : 1;
    std::size_t first = std::min(expected.size(), actual.size());
    for (std::size_t i = 0; i < std::min(expected.size(), actual.size()); ++i)
        if (expected[i] != actual[i]) {
            ++bad;
            if (first == std::min(expected.size(), actual.size())) first = i;
        }
    if (bad) {
        totals.mismatched_words += bad;
        ++totals.mismatched_lines;
        char text[260];
        std::snprintf(text, sizeof text, "%s line %zu output word %zu: expected %08X, got %08X (sizes %zu / %zu)", tag.c_str(), line, first,
                      first < expected.size() ? expected[first] : 0u, first < actual.size() ? actual[first] : 0u, expected.size(),
                      actual.size());
        note(totals, text);
    }
}

// ---------------------------------------------------------------- state writers (the harness order)
void put_effects(Writer& w, const pl::PlantEffects& fx) {
    w.u(static_cast<std::uint32_t>(fx.targets.size()));
    for (const auto& t : fx.targets) {
        w.u(static_cast<std::uint32_t>(t.limb));
        w.b(t.external);
        w.v(t.position);
        w.f(t.blend);
    }
    w.u(static_cast<std::uint32_t>(fx.disables.size()));
    for (const auto& d : fx.disables) {
        w.u(static_cast<std::uint32_t>(d.part));
        w.u(d.frames);
    }
}
void put_fp(Writer& w, const pl::Footplant& fp) {
    w.b(fp.enabled);
    w.qres(fp.result);
    w.u(fp.selected_toe ? static_cast<std::uint32_t>(*fp.selected_toe) : 0xFFFFFFFFu);
    for (const bool b : {fp.candidate, fp.hit, fp.perform, fp.flag_627, fp.launch_valid, fp.lock_valid, fp.contact_active, fp.requested}) w.b(b);
    for (const float f : {fp.contact_time, fp.scalar_596, fp.scalar_600, fp.target_blend, fp.active_elapsed, fp.scalar_612}) w.f(f);
    w.u(fp.surface);
    for (const auto& v : {fp.contact, fp.adjusted_contact, fp.current_up, fp.selected_world, fp.selected_record, fp.leg_direction}) w.v(v);
    for (const auto& v : fp.vectors_352_368) w.v(v);
    for (const auto& v : fp.curve) w.v(v);
    for (const auto& v : {fp.physical_com, fp.animation_com, fp.launch_direction, fp.locked_target}) w.v(v);
    w.traj(fp.request);
    w.traj(fp.completed_trajectory);
    const auto p = fp.publish();
    w.f(p.contact_time_208);
    w.f(p.duration_212);
    w.f(p.surface_height_216);
    w.u(p.surface_224);
    w.b(p.flag_447);
    w.b(p.flag_448);
    w.b(p.left_449);
    w.b(p.right_450);
}
void put_candidate(Writer& w, const pl::HandplantCandidate& c) {
    w.v(c.point);
    w.prim(c.edge);
    w.s(c.side);
}
void put_hp(Writer& w, const pl::Handplant& h) {
    w.u(h.flags);
    w.f(h.phase);
    w.v(h.anchor);
    w.v(h.previous_candidate_point);
    w.b(h.pending.has_value());
    if (h.pending) {
        put_candidate(w, h.pending->candidate);
        w.v(h.pending->com);
        w.v(h.pending->velocity);
        w.v(h.pending->normal);
        w.v(h.pending->heading);
    }
    w.b(h.candidate.has_value());
    if (h.candidate) put_candidate(w, *h.candidate);
    w.traj(h.initial);
    w.traj(h.entry);
    w.traj(h.outgoing[0]);
    w.traj(h.outgoing[1]);
    for (const auto& v : h.curve) w.v(v);
    for (const auto& r : h.rotations) w.t(r);
    w.v(h.direction);
    for (const float f : {h.travel_sign, h.elapsed, h.warped, h.apex, h.estimated_phase, h.out_duration}) w.f(f);
    w.b(h.continuation);
    w.s(h.direction_hint);
    w.s(h.direction_count);
    w.f(h.ik_blend);
    w.f(h.ik_distance);
    w.b(h.ik_released);
    w.b(h.ik_latched);
}

// ---------------------------------------------------------------- settings lines
void put_boneless_settings(Writer& w, const pl::BonelessSettings& s) {
    for (const auto& g : s.curves) w.graph(g);
}
pl::BonelessSettings read_boneless_settings(Reader& r) {
    pl::BonelessSettings s;
    for (auto& g : s.curves) r.graph(g);
    return s;
}
void put_footplant_settings(Writer& w, const pl::FootplantSettings& s) {
    w.v(s.deck_bounds);
    for (const float f : {s.max_leg_angle_error, s.leg_length_on_landing, s.foot_volume_y_offset, s.deck_bounds_y_offset}) w.f(f);
    w.graph(s.radial_speed_scale);
    for (const float f : {s.max_horizontal_speed, s.max_descending_speed, s.release_outward_speed, s.end_handle, s.end_angle,
                          s.end_leg_length, s.start_handle, s.min_duration, s.max_duration})
        w.f(f);
}
pl::FootplantSettings read_footplant_settings(Reader& r) {
    pl::FootplantSettings s;
    s.deck_bounds = r.v();
    s.max_leg_angle_error = r.f();
    s.leg_length_on_landing = r.f();
    s.foot_volume_y_offset = r.f();
    s.deck_bounds_y_offset = r.f();
    r.graph(s.radial_speed_scale);
    s.max_horizontal_speed = r.f();
    s.max_descending_speed = r.f();
    s.release_outward_speed = r.f();
    s.end_handle = r.f();
    s.end_angle = r.f();
    s.end_leg_length = r.f();
    s.start_handle = r.f();
    s.min_duration = r.f();
    s.max_duration = r.f();
    return s;
}
void put_handplant_settings(Writer& w, const pl::HandplantSettings& s) {
    for (const auto& g : s.window) w.graph(g);
    w.f(s.depth);
    w.f(s.window_drop);
    for (const auto* g : {&s.time_warp, &s.out_heading, &s.into_rotation, &s.out_rotation}) w.graph(*g);
    w.graph(s.hand_radius);
    for (const float f : {s.curve_half_time, s.entry_blend, s.hand_out, s.hand_into, s.hand_release, s.minimum_speed, s.minimum_slope,
                          s.rotation_time, s.committed_time, s.minimum_out_speed, s.hand_approach})
        w.f(f);
    w.s(s.direction_frames);
    w.f(s.apex_radius);
    w.f(s.apex_angle);
    for (const float f : s.animation) w.f(f);
    w.f(s.truck_distance);
}
pl::HandplantSettings read_handplant_settings(Reader& r) {
    pl::HandplantSettings s;
    for (auto& g : s.window) r.graph(g);
    s.depth = r.f();
    s.window_drop = r.f();
    for (auto* g : {&s.time_warp, &s.out_heading, &s.into_rotation, &s.out_rotation}) r.graph(*g);
    r.graph(s.hand_radius);
    for (float* f : {&s.curve_half_time, &s.entry_blend, &s.hand_out, &s.hand_into, &s.hand_release, &s.minimum_speed, &s.minimum_slope,
                     &s.rotation_time, &s.committed_time, &s.minimum_out_speed, &s.hand_approach})
        *f = r.f();
    s.direction_frames = r.s();
    s.apex_radius = r.f();
    s.apex_angle = r.f();
    for (float& f : s.animation) f = r.f();
    s.truck_distance = r.f();
    return s;
}

// ---------------------------------------------------------------- recorded callbacks
struct QueryReplay {
    std::deque<std::pair<Words, pl::QueryResult>> calls;
    std::size_t recorded = 0;
    void read(Reader& r) {
        const std::uint32_t n = r.u();
        recorded = n;
        for (std::uint32_t k = 0; k < n; ++k) {
            Words request;
            for (int i = 0; i < 16; ++i) request.push_back(r.u());
            calls.push_back({request, r.qres()});
        }
    }
};
struct ProbeCall {
    std::uint32_t index{};
    Words probe;
    std::optional<gr::ProbeHit> hit;
};

pl::HandplantSkeleton read_skeleton(Reader& r) {
    pl::HandplantSkeleton sk;
    sk.animation_to_world = r.t();
    for (auto& v : sk.record_translations) v = r.v();
    for (auto& v : sk.target_translations) v = r.v();
    return sk;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: skate3_plants_tests TRACE.txt DB.BIG\n");
        return 2;
    }
    const std::filesystem::path trace = argv[1], db = argv[2];
    // ==== bug-scan ==== the recording predates the TU3 FootPlant height re-read (82D6FCEC) and the HandPlant hint
    // structure (82D38520..860C); see rust_parity.hpp.
    rf::rust_parity::footplant_entry_height = true;
    rf::rust_parity::handplant_hint_chain = true;
    if (!std::filesystem::exists(trace) || !std::filesystem::exists(db)) {
        std::printf("skip plants_vs_rust: needs %s and %s\n", trace.string().c_str(), db.string().c_str());
        return 0;
    }
    try {
        const auto collections = skate3::anim::StockCollections::load(db);
        std::ifstream file(trace);
        std::string text;
        Totals totals;
        std::size_t line_number = 0;
        std::optional<pl::BonelessSettings> bset;
        std::optional<pl::FootplantSettings> fset;
        std::optional<pl::HandplantSettings> hset;
        std::optional<pl::Footplant> fp;
        std::optional<pl::Handplant> hp;
        std::vector<pl::Primitive> world_edges;
        std::size_t settings_words = 0;
        const auto call_mismatch = [&](const std::string& tag, const std::string& what) {
            ++totals.mismatched_words;
            note(totals, tag + " line " + std::to_string(line_number) + ": " + what);
        };
        while (std::getline(file, text)) {
            ++line_number;
            if (text.empty() || text[0] == '#') continue;
            std::istringstream row(text);
            std::string tag;
            row >> tag;
            Words words;
            std::string word;
            while (row >> word) words.push_back(static_cast<std::uint32_t>(std::stoul(word, nullptr, 16)));
            Reader r{words};
            Writer w;
            // Recorded trajectory queries: the requests must match, the results replay in order.
            QueryReplay replay;
            const pl::WorldQuery query = [&](const pl::QueryRequest& request) {
                ++totals.calls;
                Writer q;
                q.qreq(request);
                if (replay.calls.empty()) {
                    call_mismatch(tag, "unrecorded trajectory query");
                    return pl::QueryResult::miss();
                }
                auto [expected, result] = replay.calls.front();
                replay.calls.pop_front();
                totals.words += expected.size();
                if (expected != q.w) call_mismatch(tag, "trajectory query request differs");
                return result;
            };
            if (tag == "SB") {
                bset = read_boneless_settings(r);
                put_boneless_settings(w, pl::BonelessSettings::load(collections));
                compare(totals, tag, line_number, words, w.w);
                settings_words += words.size();
            } else if (tag == "SF") {
                fset = read_footplant_settings(r);
                put_footplant_settings(w, pl::FootplantSettings::load(collections));
                compare(totals, tag, line_number, words, w.w);
                settings_words += words.size();
            } else if (tag == "SH") {
                hset = read_handplant_settings(r);
                put_handplant_settings(w, pl::HandplantSettings::load(collections));
                compare(totals, tag, line_number, words, w.w);
                settings_words += words.size();
            } else if (tag == "BL") {
                const std::uint32_t flags = r.u();
                const V toe19 = r.v(), toe15 = r.v();
                const V up = r.v(), current = r.v(), prepared = r.v(), forward = r.v(), com = r.v();
                pl::Boneless b;
                b.enter(flags, toe19, toe15);
                const auto launch = pl::boneless_launch(*bset, b.anchor, up, current, prepared, forward, com);
                w.u(static_cast<std::uint32_t>(b.toe));
                w.v(b.anchor);
                w.b(b.right);
                w.v(launch.velocity);
                w.v(launch.position);
                compare(totals, tag, line_number, r.rest(), w.w);
            } else if (tag == "PR") {
                const F reckoning = r.t(), heading = r.t();
                const V world_anchor = r.v(), animation_anchor = r.v();
                rf::SkeletonRootFrames roots;
                roots.heading_alignment = heading;
                pl::update_plant_roots(roots, reckoning, world_anchor, animation_anchor);
                w.t(roots.animation_to_world);
                w.t(roots.world_to_animation);
                compare(totals, tag, line_number, r.rest(), w.w);
            } else if (tag == "HF") { // plant_skeleton.rs hold_foot
                const bool right = r.b();
                const V position = r.v();
                const std::uint32_t frames = r.u();
                pl::PlantEffects fx;
                pl::hold_foot(fx, right, position, frames);
                put_effects(w, fx);
                compare(totals, tag, line_number, r.rest(), w.w);
            } else if (tag == "RF") {
                const V heading = r.v(), up = r.v();
                w.t(pl::hp::frame(heading, up));
                compare(totals, tag, line_number, r.rest(), w.w);
            } else if (tag == "RB") {
                const F a = r.t(), b = r.t();
                const float weight = r.f();
                w.t(pl::hp::blend(a, b, weight));
                compare(totals, tag, line_number, r.rest(), w.w);
            } else if (tag == "FN") {
                fp.emplace(*fset);
            } else if (tag == "FK") {
                const std::uint32_t flags_2476 = r.u();
                const float time_in_state = r.f(), collision_time = r.f();
                const V collision_position = r.v(), landing_normal = r.v();
                const std::int32_t index = r.s();
                const pl::Trajectory selector = r.traj();
                pl::FootplantFrame frame;
                frame.flags_2480 = r.u();
                frame.up_544 = r.v();
                frame.inverse_effective = r.t();
                frame.deck_position = r.v();
                frame.board_com = r.v();
                frame.animation_to_world = r.t();
                frame.world_to_animation = r.t();
                frame.animation_com = r.v();
                frame.animation_toes = {r.v(), r.v()};
                frame.physical_toes = {r.v(), r.v()};
                frame.gravity = r.v();
                std::vector<pl::Primitive> edges(r.u());
                for (auto& e : edges) e = r.prim();
                frame.edges = &edges;
                replay.read(r);
                pl::PlantEffects fx;
                const bool ran = pl::known_air_footplant(*fp, flags_2476, time_in_state, collision_time, collision_position, landing_normal,
                                                         index, selector, frame, fx, query);
                if (!replay.calls.empty()) call_mismatch(tag, "recorded trajectory queries left over");
                w.b(ran);
                put_effects(w, fx);
                put_fp(w, *fp);
                compare(totals, tag, line_number, r.rest(), w.w);
            } else if (tag == "FS") {
                fp->adjusted_contact = r.v();
                fp->current_up = r.v();
                const std::uint32_t toe = r.u();
                fp->selected_toe = toe == 0xFFFFFFFFu ? std::nullopt : std::optional<std::size_t>{toe};
                const V com = r.v(), velocity = r.v();
                w.u(fp->start(com, velocity));
                put_fp(w, *fp);
                compare(totals, tag, line_number, r.rest(), w.w);
            } else if (tag == "FG") {
                const std::array<float, 2> body_adjust{r.f(), r.f()};
                const auto step = fp->ground_step(body_adjust);
                w.v(step.position);
                w.b(step.launched);
                w.v(step.anchor);
                w.v(step.velocity);
                w.b(step.right);
                put_fp(w, *fp);
                compare(totals, tag, line_number, r.rest(), w.w);
            } else if (tag == "FP") {
                const V up = r.v(), velocity = r.v();
                const auto requests = pl::footplant_post_physics(*fset, up, velocity);
                w.u(static_cast<std::uint32_t>(requests.size()));
                for (const auto& [reason, value] : requests) {
                    w.u(static_cast<std::uint32_t>(reason));
                    w.f(value);
                }
                compare(totals, tag, line_number, r.rest(), w.w);
            } else if (tag == "HN") {
                hp.emplace(*hset);
            } else if (tag == "HW") {
                world_edges.assign(r.u(), {});
                for (auto& e : world_edges) e = r.prim();
            } else if (tag == "HS") {
                const V com = r.v(), velocity = r.v(), normal = r.v();
                const std::int32_t hint = r.s();
                std::vector<pl::Primitive> edges(r.u());
                for (auto& e : edges) e = r.prim();
                const auto c = pl::hp::select(*hset, com, velocity, normal, hint, edges);
                w.b(c.has_value());
                if (c) put_candidate(w, *c);
                compare(totals, tag, line_number, r.rest(), w.w);
            } else if (tag == "HQ") {
                const std::uint32_t flags_2476 = r.u(), flags_2480 = r.u();
                const V com = r.v(), velocity = r.v(), normal = r.v(), heading = r.v();
                hp->ground_query(flags_2476, flags_2480, com, velocity, normal, heading, world_edges);
                put_hp(w, *hp);
                compare(totals, tag, line_number, r.rest(), w.w);
            } else if (tag == "HU") {
                const std::uint32_t flags_2476 = r.u();
                const V reckoning_heading = r.v();
                std::deque<ProbeCall> probes;
                const std::uint32_t n = r.u();
                for (std::uint32_t k = 0; k < n; ++k) {
                    ProbeCall c;
                    c.index = r.u();
                    for (int i = 0; i < 9; ++i) c.probe.push_back(r.u());
                    if (r.b()) {
                        gr::ProbeHit hit;
                        hit.fraction = r.f();
                        hit.position = r.v();
                        hit.normal = r.v();
                        hit.packed_surface = r.u();
                        c.hit = hit;
                    }
                    probes.push_back(c);
                }
                const gr::ProbeQuery probe = [&](std::size_t index, const gr::Probe& p) -> std::optional<gr::ProbeHit> {
                    ++totals.calls;
                    if (probes.empty()) {
                        call_mismatch(tag, "unrecorded surface probe");
                        return std::nullopt;
                    }
                    const ProbeCall c = probes.front();
                    probes.pop_front();
                    Writer q;
                    q.v(p.start);
                    q.v(p.end);
                    q.f(p.radius);
                    totals.words += 10;
                    if (c.index != index || c.probe != q.w) call_mismatch(tag, "surface probe request differs");
                    return c.hit;
                };
                const float truck = hset->truck_distance;
                const bool ik = hp->ground_update(flags_2476, reckoning_heading, [&](const pl::HandplantCandidate& c) {
                    gr::InvestigationInput in;
                    in.start = c.edge.start;
                    in.end = c.edge.end;
                    in.reference = c.point;
                    in.optional_probe = std::nullopt;
                    in.deck_center_to_truck = truck;
                    const gr::GrindSurface surface = gr::investigate_surface(in, probe);
                    return gr::prepare_surface(in).has_value() && surface.kind != gr::GeometryType::Impossible;
                });
                if (!probes.empty()) call_mismatch(tag, "recorded surface probes left over");
                w.b(ik);
                put_hp(w, *hp);
                compare(totals, tag, line_number, r.rest(), w.w);
            } else if (tag == "HI") {
                const bool ground = r.b();
                const std::uint32_t flags_2480 = r.u(), flags_2476 = r.u();
                const auto sk = read_skeleton(r);
                pl::PlantEffects fx;
                hp->ik_update(ground, flags_2480, (flags_2476 & 4u) != 0u, sk, fx);
                put_effects(w, fx);
                put_hp(w, *hp);
                compare(totals, tag, line_number, r.rest(), w.w);
            } else if (tag == "HK") {
                pl::Handplant h(*hset);
                h.flags = r.u();
                h.phase = r.f();
                h.anchor = r.v();
                h.ik_blend = r.f();
                h.ik_distance = r.f();
                h.ik_released = r.b();
                h.ik_latched = r.b();
                const bool ground = r.b();
                const std::uint32_t flags_2480 = r.u(), flags_2476 = r.u();
                const auto sk = read_skeleton(r);
                pl::PlantEffects fx;
                h.ik_update(ground, flags_2480, (flags_2476 & 4u) != 0u, sk, fx);
                put_effects(w, fx);
                w.f(h.ik_blend);
                w.f(h.ik_distance);
                w.b(h.ik_released);
                w.b(h.ik_latched);
                compare(totals, tag, line_number, r.rest(), w.w);
            } else if (tag == "HE") {
                const V com = r.v(), velocity = r.v();
                replay.read(r);
                hp->enter(com, velocity, query);
                if (!replay.calls.empty()) call_mismatch(tag, "recorded trajectory queries left over");
                put_hp(w, *hp);
                compare(totals, tag, line_number, r.rest(), w.w);
            } else if (tag == "HT") {
                const auto sk = read_skeleton(r);
                const V physical_com = r.v();
                const std::uint32_t flags_2480 = r.u(), flags_2476 = r.u();
                // The update's pose: the record parts composed through the root (compose_affine translation).
                const float foot_y = std::fmax(rf::transform_point(sk.animation_to_world, sk.record_translations[15])[1],
                                               rf::transform_point(sk.animation_to_world, sk.record_translations[19])[1]);
                hp->advance_clock();
                const auto values = hp->values(foot_y, physical_com);
                pl::PlantEffects fx;
                hp->ik_update(false, flags_2480, (flags_2476 & 4u) != 0u, sk, fx);
                w.v(values.com);
                w.v(values.up);
                w.v(values.heading);
                put_effects(w, fx);
                put_hp(w, *hp);
                compare(totals, tag, line_number, r.rest(), w.w);
            } else {
                throw std::runtime_error("Unknown plants trace record " + tag);
            }
        }
        if (totals.lines == 0) throw std::runtime_error("The plants trace holds no records");
        for (const auto& m : totals.first) std::printf("MISMATCH %s\n", m.c_str());
        std::printf("plants-vs-rust: %zu records, %zu words (%zu settings words, %zu recorded callbacks), %zu mismatches (%zu records)\n",
                    totals.lines, totals.words, settings_words, totals.calls, totals.mismatched_words, totals.mismatched_lines);
        return totals.mismatched_words == 0 ? 0 : 1;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "plants_vs_rust: %s\n", e.what());
        return 1;
    }
}
