// offboard_possession_vs_rust: replays the private Rust reference trace
// (research/private/offboard-ref-stage/possession: the read-only skate-core SkateboardController
// board_possession, player/lifecycle.rs set_physics_state's controller branch and the grab_scene
// records/query/qualify/selection, plus verbatim copies of the crate-private skate-game adapters:
// board_manager Owner/Transition, the board_possession Effects over a recording mock board,
// settings, drives, runtime observe/surface/publish, ground_board, grab_runtime, grab, the grab
// Scene with a mock world sweep) through tools/deck_viewer/offboard_possession.hpp and requires
// every output word to be bit-identical.
// Arguments: <trace> <db.big>. Skips (exit 0) when the trace is absent; the S record (stock
// settings) is skipped and LX takes its LiveState from the trace when db.big is absent.
// Every struct's field order below (fields()) is its Rust declaration order, the order the
// harness's `Put` writes; std::optional = flag word, then the value only when present;
// std::vector = count, then the elements.
#include "offboard_possession.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace {
namespace ob = skate3::viewer::reference::offboard;
namespace ref = skate3::viewer::reference;
namespace bp = ob::board_possession;
namespace bg = ob::board_possession_game;
namespace gs = ob::grab_scene;
using Words = std::vector<std::uint32_t>;
using ob::Frame;
using ob::Vector;
template <std::size_t N>
using Graph = skate3::anim::input::PointGraph<N>;

// ---------------------------------------------------------------- field lists (Rust order)
template <class V> void fields(V& v, ob::Vector3& t) { v(t.x); v(t.y); v(t.z); }
template <class V> void fields(V& v, ob::player_lifecycle::SkateboardControllerFields& t) { v(t.word_444); v(t.state_448); v(t.system_on_452); }
template <class V> void fields(V& v, bp::Retrieval& t) {
    v(t.initial_0); v(t.target_64); v(t.current_128); v(t.elapsed_192); v(t.duration_196); v(t.progress_200); v(t.weight_204);
}
template <class V> void fields(V& v, bp::HandDrive& t) { v(t.child); v(t.parent); v(t.dynamics); }
template <class V> void fields(V& v, bp::State& t) { v(t.retrieval); v(t.hands); v(t.selected_hand_424); }
template <class V> void fields(V& v, bp::Processed& t) {
    v(t.board_frame_64); v(t.player_frame_192); v(t.position_592); v(t.velocity_912); v(t.direction_400); v(t.hide_direction_464);
    v(t.flags_2476); v(t.flags_2480); v(t.flags_2488);
}
template <class V> void fields(V& v, bp::Fill& t) {
    v(t.angle_36); v(t.angle_40); v(t.held_311); v(t.free_312); v(t.returning_313); v(t.hiding_321); v(t.flag_322); v(t.flag_323); v(t.flag_324);
}
template <class V> void fields(V& v, bp::lifecycle::Settings& t) {
    v(t.hide_distance); v(t.hide_offset); v(t.return_distance); v(t.mounted_return_distance); v(t.mounting_time); v(t.retrieval_time);
    v(t.retrieval_weight); v(t.throw_pitch); v(t.throw_velocity); v(t.throw_target_pitch); v(t.throw_pitch_scalar);
    v(t.throw_roll_scalar); v(t.throw_yaw_scalar);
}
template <class V> void fields(V& v, bp::lifecycle::Observation& t) {
    v(t.processed); v(t.board_collision_flags_872); v(t.board_state_840); v(t.hand_contacts); v(t.physical_hand_positions);
    v(t.animation_board_frame_12624); v(t.animation_hand_frames); v(t.attachment_frame_0);
}
template <class V> void fields(V& v, bp::lifecycle::Alignment& t) { v(t.first_1008); v(t.second_1024); v(t.factor_1040); v(t.flag_1044); }
template <class V> void fields(V& v, bp::manager::Hand& t) { v(t.vectors_0_to_64); v(t.word_80); v(t.flag_84); v(t.scalars_96_100); v(t.flags_104_to_107); }
template <class V> void fields(V& v, bp::manager::State& t) {
    v(t.hands); v(t.vectors_224_to_272); v(t.scalars_288_to_296); v(t.word_300); v(t.flags_304_to_307); v(t.words_308_to_316);
}
template <class V> void fields(V& v, bg::ContactMaterial& t) { v(t.static_friction); v(t.dynamic_friction); v(t.restitution); }
template <class V> void fields(V& v, bg::AffineTransform& t) { v(t.columns); v(t.translation); }
template <class V> void fields(V& v, bg::VolumeFlags& t) { v(t.deck); v(t.trucks); v(t.wheels); v(t.deck_children); }
template <class V> void fields(V& v, bg::drives::DriveParams& t) { v(t.spring_or_max_velocity); v(t.damping); v(t.max_strength); }
template <class V> void fields(V& v, ob::board_manager::runtime::LiveState& t) {
    v(t.volumes); v(t.alignment); v(t.alignment_active); v(t.standard_materials); v(t.released_material); v(t.standard_drag); v(t.output);
}
template <class V> void fields(V& v, ob::board_manager::runtime::ObserveInput& t) {
    v(t.toolkit_deck); v(t.deck_frame); v(t.effective_anim_transform_192); v(t.position_592); v(t.velocity_912); v(t.direction_400);
    v(t.hide_direction_464); v(t.flags_2476); v(t.flags_2480); v(t.flags_2488); v(t.collision_flags); v(t.physics_surfaces);
    v(t.wheel_in_contact); v(t.hand_group_3); v(t.hand_pose_translation); v(t.drive_frames_0_3_7); v(t.animation_to_world);
}
template <class V> void fields(V& v, ob::board_manager::runtime::PartContact& t) { v(t.in_contact); v(t.normal); }
template <class V> void fields(V& v, ob::board_manager::runtime::OffBoardPublication& t) {
    v(t.angle_36); v(t.angle_40); v(t.flag_311); v(t.free_board_312); v(t.returning_board_313); v(t.hiding_board_321);
    v(t.dropping_board_322); v(t.retrieving_board_323); v(t.flag_324);
}
template <class V> void fields(V& v, ob::ground_query::QueryContext& t) { v(t.selection_flags_2948); v(t.matching_id_2952); }
template <class V> void fields(V& v, ob::ground_sync::Bounds& t) { v(t.frame); v(t.extents); }
template <class V> void fields(V& v, ob::ground_sync::BoardLimits& t) { v(t.margin); v(t.angle_a); v(t.angle_b); }
template <class V> void fields(V& v, ob::ground_sync::BoardSettings& t) {
    v(t.extent_0); v(t.extent_16); v(t.offset_32); v(t.angle_436); v(t.angle_440); v(t.margin_444); v(t.angle_452); v(t.angle_456);
}
template <class V> void fields(V& v, ob::ground_entry::State& t) {
    v(t.frame_80); v(t.flags_144_to_150); v(t.counter_152); v(t.counter_156); v(t.elapsed_160); v(t.distance_164); v(t.elapsed_168);
    v(t.angle_172); v(t.angular_velocity_176); v(t.duration_180);
}
template <class V> void fields(V& v, gs::Descriptor& t) { v(t.kind); v(t.id); }
template <class V> void fields(V& v, gs::Hit& t) { v(t.fraction); v(t.assembly); }
template <class V> void fields(V& v, gs::Line& t) {
    v(t.start); v(t.end); v(t.radius); v(t.group); v(t.reject_flags); v(t.source_pool_mask); v(t.selection_flags);
}
template <class V> void fields(V& v, gs::Query& t) {
    v(t.position); v(t.sort_position); v(t.bounds); v(t.limits); v(t.mode); v(t.capacity); v(t.context);
}
template <class V> void fields(V& v, gs::RatesData& t) { v(t.identity); v(t.vector_48); v(t.transform_position_48); }
template <class V> void fields(V& v, gs::PartData& t) { v(t.identity); v(t.rates); v(t.coefficients_0_to_36); }
template <class V> void fields(V& v, gs::AssemblyData& t) { v(t.identity); v(t.first_part); }
template <class V> void fields(V& v, gs::Geometry& t) { v(t.id); v(t.points); v(t.approach_vectors); v(t.word_60); }
template <class V> void fields(V& v, ob::grab::Input& t) {
    v(t.frame); v(t.position); v(t.bone); v(t.flags_2476); v(t.flags_2480); v(t.flags_2484); v(t.elapsed); v(t.timer_2852); v(t.context);
}

// ---------------------------------------------------------------- reader / writer
struct Reader {
    const Words& w;
    std::size_t i = 0;
    std::uint32_t u() {
        if (i >= w.size()) throw std::runtime_error("trace line too short");
        return w[i++];
    }
    std::uint32_t peek() const {
        if (i >= w.size()) throw std::runtime_error("trace line too short");
        return w[i];
    }
    float f() { return std::bit_cast<float>(u()); }
    void operator()(float& x) { x = f(); }
    void operator()(std::uint32_t& x) { x = u(); }
    void operator()(std::int32_t& x) { x = static_cast<std::int32_t>(u()); }
    void operator()(std::uint8_t& x) { x = static_cast<std::uint8_t>(u()); }
    void operator()(std::size_t& x) { x = u(); }
    void operator()(bool& x) { x = u() != 0u; }
    template <class T, std::size_t N> void operator()(std::array<T, N>& a) { for (auto& x : a) (*this)(x); }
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
    void operator()(std::vector<bool>& v) {
        v.resize(u());
        for (std::size_t k = 0; k < v.size(); ++k) v[k] = u() != 0u;
    }
    template <std::size_t N> void operator()(Graph<N>& g) { (*this)(g.x); (*this)(g.y); }
    void operator()(std::shared_ptr<const gs::Geometry>& g) {
        auto value = std::make_shared<gs::Geometry>();
        (*this)(*value);
        g = value;
    }
    void operator()(gs::Provider& p) {
        if (u() == 0u) {
            gs::Dmo d;
            (*this)(d.selection_variant);
            (*this)(d.matching_group);
            (*this)(d.record_enabled);
            p = d;
        } else {
            p = gs::LivingWorld{};
        }
    }
    void operator()(gs::Spline& s) { (*this)(s.descriptor); (*this)(s.geometry); (*this)(s.word_272); }
    void operator()(gs::Object& o) {
        (*this)(o.id); (*this)(o.provider); (*this)(o.disabled); (*this)(o.assembly_ready); (*this)(o.assembly); (*this)(o.frame);
        (*this)(o.object_vector_128); (*this)(o.splines);
    }
    template <class T>
        requires requires(Reader& r, T& t) { fields(r, t); }
    void operator()(T& t) { fields(*this, t); }
    template <class T> T get() {
        T t{};
        (*this)(t);
        return t;
    }
    // put_records: the 72 words, geometry id and points of each record.
    std::vector<gs::Record> records() {
        std::vector<gs::Record> out(u());
        for (auto& r : out) {
            (*this)(r.words);
            auto g = std::make_shared<gs::Geometry>();
            (*this)(g->id);
            (*this)(g->points);
            r.geometry = g;
        }
        return out;
    }
};
struct Writer {
    Words w;
    std::vector<bool> real; // per word: written as an f32 (NaN-payload classification only)
    void word(std::uint32_t x, bool is_real = false) {
        w.push_back(x);
        real.push_back(is_real);
    }
    void operator()(const float& x) { word(std::bit_cast<std::uint32_t>(x), true); }
    void operator()(const std::uint32_t& x) { word(x); }
    void operator()(const std::int32_t& x) { word(static_cast<std::uint32_t>(x)); }
    void operator()(const std::uint8_t& x) { word(x); }
    void operator()(const std::size_t& x) { word(static_cast<std::uint32_t>(x)); }
    void operator()(const bool& x) { word(x ? 1u : 0u); }
    template <class T, std::size_t N> void operator()(const std::array<T, N>& a) { for (const auto& x : a) (*this)(x); }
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
    void operator()(const std::vector<bool>& v) {
        word(static_cast<std::uint32_t>(v.size()));
        for (const bool x : v) word(x ? 1u : 0u);
    }
    template <std::size_t N> void operator()(const Graph<N>& g) { (*this)(g.x); (*this)(g.y); }
    // A record: 72 words, geometry id, point count.
    void operator()(const gs::Record& r) {
        (*this)(r.words);
        word(r.geometry->id);
        word(static_cast<std::uint32_t>(r.geometry->points.size()));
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
struct Line {
    Reader& r;
    Totals& totals;
    const std::string& tag;
    std::size_t number;
    std::size_t bad = 0;
    std::size_t expected_words = 0;
    std::size_t nan_payload = 0;
    std::string first;
    void expect(const Writer& actual) {
        for (std::size_t k = 0; k < actual.w.size(); ++k) {
            const std::uint32_t want = r.u();
            const std::uint32_t got = actual.w[k];
            ++expected_words;
            if (want != got) {
                // An f32 NaN whose sign/payload differs from the reference's NaN: which NaN an
                // operation returns when NaNs meet (commutative add/mul operand order chosen by
                // each compiler's codegen, fmaf operand priority) is not fixed by the reference
                // source. Counted and reported separately (the offboard_controller_vs_rust
                // policy); never a NaN-vs-number or number-vs-number difference.
                if (actual.real[k] && is_nan_word(want) && is_nan_word(got)) {
                    ++nan_payload;
                    continue;
                }
                if (bad++ == 0) {
                    char buffer[160];
                    std::snprintf(buffer, sizeof buffer, "line %zu word %zu (+%zu): want %08X got %08X", number, r.i - 1, k, want, got);
                    first = buffer;
                }
            }
        }
    }
    void finish() {
        if (r.i != r.w.size()) throw std::runtime_error("trace line " + std::to_string(number) + " (" + tag + ") not fully consumed");
        ++totals.lines;
        totals.words += expected_words;
        totals.mismatched_words += bad;
        totals.nan_payload_words += nan_payload;
        if (bad != 0) {
            ++totals.mismatched_lines;
            if (totals.first.empty()) totals.first = first;
        }
    }
};
bool parse_line(const std::string& line, std::string& tag, Words& words) {
    words.clear();
    std::size_t p = line.find(' ');
    tag = line.substr(0, p);
    while (p != std::string::npos) {
        const std::size_t start = p + 1;
        p = line.find(' ', start);
        const std::string token = line.substr(start, p == std::string::npos ? std::string::npos : p - start);
        if (token.size() != 8) return false;
        words.push_back(static_cast<std::uint32_t>(std::stoul(token, nullptr, 16)));
    }
    return true;
}

// Rust error message -> trace index (the harness's ERRORS table).
constexpr std::array<const char*, 15> kErrors{
    "This offboard provider implements native bounded mode4 only",
    "Native grab query buffer capacity is32",
    "Nonfinite grab query",
    "Grab geometry needs a real identity and native byte-sized point counts",
    "Nonfinite authored grab geometry/frame",
    "Zero assembly identity is reserved for native null",
    "Zero part identity is reserved for native null",
    "Zero rates identity is reserved for native null",
    "Interactable object ID zero is reserved for none",
    "Dmo body selection is a single bit",
    "Unknown native grab descriptor kind",
    "Duplicate authored interactable object ID",
    "Grab collision binding must name an existing mesh and nonzero physical assembly",
    "One canonical collision mesh cannot name two assemblies",
    "Invalid grab validation swept line",
};
std::uint32_t error_index(const std::exception& e) {
    for (std::size_t k = 0; k < kErrors.size(); ++k)
        if (std::string(e.what()) == kErrors[k]) return static_cast<std::uint32_t>(k + 1);
    return 99;
}

// ---------------------------------------------------------------- recording native Effects
// Log entries [id, argument words...] (the harness's Recorder).
struct Recorder {
    std::vector<Words> log;
    template <class T>
    void push(std::uint32_t id, const T& value) {
        Writer w;
        w.word(id);
        w(value);
        log.push_back(w.w);
    }
    void enable_animation_soft() { log.push_back({0}); }
    void enable_animation_angular_only() { log.push_back({1}); }
    void disable_animation() { log.push_back({2}); }
    void disable_linear_drive() { log.push_back({3}); }
    void standard_board() { log.push_back({4}); }
    void released_board() { log.push_back({5}); }
    void collision_volumes(bool enabled) { push(6, enabled); }
    void clear_alignment() { log.push_back({7}); }
    void alignment(const bp::lifecycle::Alignment& value) { push(8, value); }
    void velocity(const Vector& value) { push(9, value); }
    void position(const Vector& value) { push(10, value); }
    void hook_frame(const Frame& value) { push(11, value); }
    void target_position_velocity(const Vector& value) { push(12, value); }
    void torque(const Vector& value) { push(13, value); }
};

// ---------------------------------------------------------------- mock board (the harness's mock::BoardRuntime)
struct MockBody {
    ob::Vector3 linear_velocity{};
    float angular_drag{};
    ob::Vector3 position{};
    ob::Vector3 angular_velocity{};
    std::array<std::array<float, 3>, 3> world_inverse_inertia{};
    ob::Vector3 torque_acceleration{};
    std::uint32_t cool_down{};
};
template <class V> void fields(V& v, MockBody& t) {
    v(t.linear_velocity); v(t.angular_drag); v(t.position); v(t.angular_velocity); v(t.world_inverse_inertia); v(t.torque_acceleration); v(t.cool_down);
}
struct MockBoard {
    std::array<MockBody, 7> bodies{};
    std::uint32_t group{};
    bg::AffineTransform part_6{};
    std::vector<bg::AffineTransform> transforms;
    std::vector<bg::AffineTransform> hook_transforms;
    std::vector<std::uint32_t> drive_calls;
    void hook_enable_animation_soft(std::uint8_t& animated) { animated = 1; drive_calls.push_back(0); }
    void hook_enable_angular_only(std::uint8_t& animated) { animated = 1; drive_calls.push_back(1); }
    void hook_disable_animation(std::uint8_t& animated) { animated = 0; drive_calls.push_back(2); }
    void hook_disable_linear() { drive_calls.push_back(3); }
    void set_angular_drag(std::size_t body, float drag) { bodies.at(body).angular_drag = drag; }
    void set_collision_group(std::uint32_t g) { group = g; }
    void set_linear_velocity(std::size_t body, const ob::Vector3& v) { bodies.at(body).linear_velocity = v; }
    bg::AffineTransform part_transform(std::size_t part) const {
        if (part != 6) throw std::runtime_error("mock board holds part 6 only");
        return part_6;
    }
    void set_transform(const bg::AffineTransform& t) { transforms.push_back(t); }
    void set_hook_transform(const bg::AffineTransform& t) { hook_transforms.push_back(t); }
    ob::Vector3 position(std::size_t body) const { return bodies.at(body).position; }
    ob::Vector3 angular_velocity(std::size_t body) const { return bodies.at(body).angular_velocity; }
    std::array<std::array<float, 3>, 3> world_inverse_inertia(std::size_t body) const { return bodies.at(body).world_inverse_inertia; }
    ob::Vector3 torque_acceleration(std::size_t body) const { return bodies.at(body).torque_acceleration; }
    void set_torque_acceleration(std::size_t body, const ob::Vector3& v) { bodies.at(body).torque_acceleration = v; }
    void set_cool_down(std::size_t body, std::uint32_t v) { bodies.at(body).cool_down = v; }
};
template <class V> void fields(V& v, MockBoard& t) { v(t.bodies); v(t.group); v(t.part_6); v(t.transforms); v(t.hook_transforms); v(t.drive_calls); }

// ---------------------------------------------------------------- mock grab world (the harness's game_grab_scene::BoardWorld)
struct MockWorld {
    std::uint32_t mode{};
    std::optional<ob::grab_scene_game::SweepHit> grab_line_sweep(const gs::Line& line, const Vector& delta) const {
        if (mode == 1) return std::nullopt;
        std::uint64_t h = 0xcbf2'9ce4'8422'2325ull;
        const std::array<std::uint32_t, 14> words{ob::to_bits(line.start[0]), ob::to_bits(line.start[1]), ob::to_bits(line.start[2]),
                                                  ob::to_bits(line.start[3]), ob::to_bits(line.end[0]),   ob::to_bits(line.end[1]),
                                                  ob::to_bits(line.end[2]),   ob::to_bits(line.end[3]),   ob::to_bits(line.radius),
                                                  static_cast<std::uint32_t>(line.group), line.reject_flags,
                                                  static_cast<std::uint32_t>(line.source_pool_mask), line.selection_flags,
                                                  ob::to_bits(delta[0])};
        for (const std::uint32_t w : words) {
            h ^= w;
            h *= 0x0000'0100'0000'01b3ull;
        }
        const std::uint32_t u = static_cast<std::uint32_t>(h >> 32);
        if (u % 4 == 0) return std::nullopt;
        const float fraction = u % 7 == 0 ? 0.f : u % 7 == 1 ? 1.f : static_cast<float>((u >> 8) & 0xffffu) / 65536.f;
        return ob::grab_scene_game::SweepHit{fraction, (u >> 3) % 5 + 1};
    }
};
const std::array<std::uint32_t, 5> kWorldMeshes{1, 2, 3, 4, 5};

void put_owner(Writer& w, const ob::grab_runtime::Owner& o) {
    w(o.queries); w(o.query_result); w(o.pending); w(o.validated); w(o.validation); w(o.requests); w(o.data); w(o.data_ready);
    w(o.interactable_request); w(o.interactable_result); w(o.interactable_latched); w(o.flags_12836); w(o.query_position);
    w(o.validation_position);
}

// ---------------------------------------------------------------- coverage counters
struct Coverage {
    std::map<std::string, std::size_t> counts;
    void add(const std::string& key) { ++counts[key]; }
};
Coverage coverage;

// The harness's lifecycle_transition: set_physics_state's controller branch through Transition.
template <class E>
std::uint32_t lifecycle_transition(std::uint32_t requested, std::uint32_t flags_2480, ob::player_lifecycle::SkateboardControllerFields& f,
                                   ob::board_manager::Owner& owner, const bp::lifecycle::Observation& o, E& e) {
    const auto id = ref::physical_state(requested);
    if (!id) return 1;
    ob::player_lifecycle::SkateboardControllerFields data = f;
    ob::board_manager::Transition<E> transition(owner, o, e, data);
    ob::player_lifecycle::prepare_skateboard_controller(*id, data, flags_2480, transition);
    transition.finish(data);
    f = data;
    return 0;
}

struct LoState {
    bp::lifecycle::Settings settings;
    bp::State state;
    bp::lifecycle::Observation observation;
};
struct Context {
    std::optional<skate3::anim::StockCollections> data;
    LoState lo;
};

void replay(const std::string& tag, Line& L, Context& ctx) {
    Reader& r = L.r;
    Writer w;
    using Fields = ob::player_lifecycle::SkateboardControllerFields;
    if (tag == "QA") {
        const float y = r.f(), x = r.f();
        w(bp::math::quadrant_angle(y, x));
    } else if (tag == "PA") {
        const auto a = r.get<Vector>(), b = r.get<Vector>(), axis = r.get<Vector>();
        w(bp::math::projected_angle(a, b, axis));
    } else if (tag == "WR") {
        w(bp::math::wrap(r.f()));
    } else if (tag == "UN") {
        const auto v = r.get<Vector>(), fallback = r.get<Vector>();
        w(bp::math::unit(v, fallback));
        w(bp::math::length(v));
    } else if (tag == "TV") {
        const auto p = r.get<bp::Processed>();
        const auto s = r.get<bp::lifecycle::Settings>();
        w(bp::motion::throw_velocity(p, s));
    } else if (tag == "TT") {
        const auto p = r.get<bp::Processed>();
        const auto s = r.get<bp::lifecycle::Settings>();
        w(bp::motion::throw_torques(p, s));
    } else if (tag == "AD") {
        const auto request = r.get<Vector>(), omega = r.get<Vector>();
        const auto tensor = r.get<std::array<Vector, 3>>();
        w(bp::angular::acceleration_delta(request, omega, tensor));
    } else if (tag == "FL") {
        const auto f = r.get<Fields>();
        const auto s = r.get<bp::State>();
        const auto p = r.get<bp::Processed>();
        const auto bone = r.get<Frame>();
        w(bp::fill(f, s, p, bone));
    } else if (tag == "MG") {
        auto m = r.get<bp::manager::State>();
        const auto previous = r.u(), current = r.u();
        bool enabled = r.u() != 0;
        auto v468 = r.get<std::array<float, 4>>();
        auto v484 = r.get<std::array<float, 4>>();
        auto w500 = r.get<std::array<std::uint32_t, 4>>();
        const auto op = r.u();
        if (op == 0)
            m.reset();
        else
            m.enter(previous, current, bp::manager::SkeletonReset{enabled, v468, v484, w500});
        w(m); w(enabled); w(v468); w(v484); w(w500);
    } else if (tag == "ST") {
        ob::board_manager::Owner owner;
        owner.settings = r.get<bp::lifecycle::Settings>();
        owner.state = r.get<bp::State>();
        auto f = r.get<Fields>();
        const auto ticks = r.u();
        for (std::uint32_t t = 0; t < ticks; ++t) {
            const auto op = r.u();
            const auto arg = r.u();
            const auto arg_frame = r.get<Frame>();
            const auto o = r.get<bp::lifecycle::Observation>();
            Recorder e;
            bool panicked = false;
            std::uint32_t extra = 0;
            std::optional<bp::Fill> filled;
            const std::uint32_t before = f.state_448;
            try {
                switch (op) {
                case 0: owner.update(f, o, e); break;
                case 1: owner.state.update_state(f, o, owner.settings, e); break;
                case 2: owner.hold(f, o, e); break;
                case 3: owner.let_go(f, o, e); break;
                case 4: owner.stop(f, o, e); break;
                case 5: owner.state.hide(o, e); break;
                case 6: owner.state.retrieve(f, o, owner.settings, e); break;
                case 7: owner.state.update_drive_frames(o); break;
                case 8: owner.state.disable_hand(); break;
                case 9: owner.reset_for_teleport(f, o, e); break;
                case 10: f.system_on_452 = true; break;
                case 11: extra = lifecycle_transition(arg, o.processed.flags_2480, f, owner, o, e); break;
                case 12: extra = ob::ground_board::update_possession<true>(arg, f, owner, [&] { return o; }, e) ? 1u : 0u; break;
                case 13: filled = owner.fill(f, o.processed, arg_frame); break;
                default: throw std::runtime_error("unknown ST op");
                }
            } catch (const std::out_of_range&) {
                panicked = true;
            }
            if (panicked) coverage.add("ST panic (hands[2])");
            if ((op == 0 || op == 1) && before != f.state_448)
                coverage.add("ST update_state " + std::to_string(before) + "->" + std::to_string(f.state_448));
            for (const auto& entry : e.log)
                if (entry[0] == 13) coverage.add("ST throw torque");
            w(panicked); w(owner.state); w(f); w(extra);
            if (op == 13) w(*filled);
            w(e.log);
            L.expect(w);
            w = Writer{};
            if (panicked) break;
        }
        return;
    } else if (tag == "LO") {
        ctx.lo.settings = r.get<bp::lifecycle::Settings>();
        ctx.lo.state = r.get<bp::State>();
        ctx.lo.observation = r.get<bp::lifecycle::Observation>();
        return;
    } else if (tag == "LC") {
        const auto requested = r.u(), flags = r.u();
        auto f = r.get<Fields>();
        ob::board_manager::Owner owner{ctx.lo.state, ctx.lo.settings};
        auto o = ctx.lo.observation;
        o.processed.flags_2480 = flags;
        Recorder e;
        const std::uint32_t error = lifecycle_transition(requested, flags, f, owner, o, e);
        w(error != 0); w(f); w(owner.state); w(e.log);
    } else if (tag == "GB") {
        const auto flags = r.u();
        auto f = r.get<Fields>();
        ob::board_manager::Owner owner{ctx.lo.state, ctx.lo.settings};
        owner.state.selected_hand_424 = r.u();
        Recorder e;
        const bool acted = ob::ground_board::update_possession<true>(flags, f, owner, [&] { return ctx.lo.observation; }, e);
        w(acted); w(f); w(owner.state); w(e.log);
    } else if (tag == "TR") {
        auto f = r.get<Fields>();
        const auto actions = r.get<std::vector<std::uint32_t>>();
        ob::board_manager::Owner owner{ctx.lo.state, ctx.lo.settings};
        Recorder e;
        {
            ob::board_manager::Transition<Recorder> t(owner, ctx.lo.observation, e, f);
            for (const auto a : actions) {
                if (a == 0)
                    t.hold_skateboard();
                else
                    t.let_go_of_skateboard();
            }
            t.finish(f);
        }
        w(f); w(owner.state); w(e.log);
    } else if (tag == "DR") {
        const auto s = r.get<bp::State>();
        const auto deck = r.u();
        const auto hands = r.get<std::array<std::uint32_t, 2>>();
        for (const auto& d : bg::drives::append(s, deck, hands)) {
            if (!d) {
                w(0u);
                continue;
            }
            w(1u);
            for (const auto x : d->raw_frames) w.word(x, true);
            for (const auto x : d->frames) w.word(x, true);
            w(d->linear); w(d->linear.drive_type); w(d->angular); w(d->angular.drive_type);
        }
    } else if (tag == "OB") {
        const auto input = r.get<ob::board_manager::runtime::ObserveInput>();
        w(ob::board_manager::runtime::observe(input));
    } else if (tag == "SF") {
        const auto flags = r.u();
        const auto surfaces = r.get<std::array<std::uint32_t, 4>>();
        const auto contacts = r.get<std::array<bool, 4>>();
        const auto s = ob::board_manager::runtime::surface(flags, surfaces, contacts);
        coverage.add("SF surface " + std::to_string(s));
        w(s);
    } else if (tag == "PB") {
        ob::board_manager::runtime::LiveState live;
        live.alignment = r.get<bp::lifecycle::Alignment>();
        live.alignment_active = r.u() != 0;
        std::uint32_t collision = r.u();
        const auto parts = r.get<std::array<ob::board_manager::runtime::PartContact, 7>>();
        const auto f = r.get<Fields>();
        ob::board_manager::Owner owner;
        owner.state = r.get<bp::State>();
        const auto input = r.get<ob::board_manager::runtime::ObserveInput>();
        const auto frame11 = r.get<Frame>();
        ob::board_manager::runtime::OffBoardPublication physical;
        const std::uint32_t before = collision;
        const auto filled = ob::board_manager::runtime::publish(live, collision, parts, f, owner, input, frame11, physical);
        if (before != collision) coverage.add("PB release bit set");
        w(collision); w(filled); w(physical); w(live.output);
    } else if (tag == "LX") {
        ob::board_manager::runtime::PhysicsSettingsView view;
        view.truck_collisions = r.u() != 0;
        r(view.deck_children_collision);
        r(view.standard_wheel_material);
        r(view.truck_material);
        r(view.deck_material);
        ob::board_manager::runtime::LiveState live;
        if (ctx.data) {
            live = ob::board_manager::runtime::LiveState::load(*ctx.data, view);
            Writer lw;
            lw(live);
            L.expect(lw);
        } else {
            r(live);
        }
        auto board = r.get<MockBoard>();
        auto materials = r.get<std::array<bg::ContactMaterial, 3>>();
        bool wiping_out = r.u() != 0;
        std::uint8_t animated = static_cast<std::uint8_t>(r.u());
        const float dt = r.f();
        ob::board_manager::Owner owner;
        owner.state = r.get<bp::State>();
        if (ctx.data) owner.settings = bg::settings::load(*ctx.data);
        auto f = r.get<Fields>();
        const auto ops = r.u();
        for (std::uint32_t k = 0; k < ops; ++k) {
            const auto op = r.u();
            auto e = live.effects(board, materials[0], materials[1], materials[2], wiping_out, animated, dt);
            Writer ow;
            switch (op) {
            case 0: e.enable_animation_soft(); break;
            case 1: e.enable_animation_angular_only(); break;
            case 2: e.disable_animation(); break;
            case 3: e.disable_linear_drive(); break;
            case 4: e.standard_board(); break;
            case 5: e.released_board(); break;
            case 6: e.collision_volumes(r.u() != 0); break;
            case 7: e.clear_alignment(); break;
            case 8: e.alignment(r.get<bp::lifecycle::Alignment>()); break;
            case 9: e.velocity(r.get<Vector>()); break;
            case 10: e.position(r.get<Vector>()); break;
            case 11: e.hook_frame(r.get<Frame>()); break;
            case 12: e.target_position_velocity(r.get<Vector>()); break;
            case 13: e.torque(r.get<Vector>()); break;
            case 20: {
                if (!ctx.data) throw std::runtime_error("LX owner update needs the stock settings (db.big)");
                const auto o = r.get<bp::lifecycle::Observation>();
                bool ok = true;
                try {
                    owner.update(f, o, e);
                } catch (const std::out_of_range&) {
                    ok = false;
                }
                ow(ok);
                break;
            }
            case 21: {
                const auto o = r.get<bp::lifecycle::Observation>();
                owner.reset_for_teleport(f, o, e);
                break;
            }
            default: throw std::runtime_error("unknown LX op");
            }
            ow(live); ow(board); ow(materials); ow(wiping_out); ow(animated); ow(owner.state); ow(f);
            L.expect(ow);
        }
        bool truck = !view.truck_collisions;
        std::vector<bool> published;
        for (const bool b : view.deck_children_collision) published.push_back(!b);
        published.push_back(true);
        live.publish_volumes(truck, published);
        using CB = ob::board_manager::runtime::CollisionBody;
        const std::array<bool, 5> enabled{live.volume_enabled(CB::deck), live.volume_enabled(CB::front_truck), live.volume_enabled(CB::back_truck),
                                          live.volume_enabled(CB::other_board_part), live.volume_enabled(CB::not_board)};
        w(truck); w(published); w(enabled);
    } else if (tag == "GR") {
        gs::RecordInput in;
        in.descriptor = r.get<gs::Descriptor>();
        r(in.geometry);
        in.frame = r.get<Frame>();
        in.object_vector_128 = r.get<Vector>();
        const auto assembly = r.get<std::optional<gs::AssemblyData>>();
        in.assembly = assembly ? &*assembly : nullptr;
        in.word_272 = r.u();
        try {
            const gs::Record rec = gs::Record::from_geometry(in);
            w(0u);
            w(rec.words);
        } catch (const std::runtime_error& e) {
            w(error_index(e));
        }
    } else if (tag == "GQ") {
        const auto records = r.records();
        const auto position = r.get<Vector>();
        const auto bounds = r.get<ob::ground_sync::Bounds>();
        const auto limits = r.get<ob::ground_sync::BoardLimits>();
        const bool q = gs::qualify(records.at(0), position, bounds, limits);
        coverage.add(q ? "GQ qualified" : "GQ rejected");
        w(q);
    } else if (tag == "GC") {
        const auto p = r.get<Vector>();
        const auto seg = r.get<std::array<Vector, 2>>();
        w(gs::closest_point(p, seg));
    } else if (tag == "GS") {
        const auto records = r.records();
        const auto position = r.get<Vector>();
        const auto best = gs::best_spline(records, position);
        coverage.add(best ? "GS selected" : (records.empty() ? "GS empty" : "GS none eligible"));
        std::optional<std::array<std::uint32_t, 72>> words;
        if (best) words = best->words;
        w(words);
    } else if (tag == "GY") {
        gs::Registry registry;
        r(registry.objects);
        const auto q = r.get<gs::Query>();
        try {
            const auto records = gs::query(registry, q);
            coverage.add("GY records " + std::to_string(records.size()));
            w(0u);
            w(records);
        } catch (const std::runtime_error& e) {
            coverage.add("GY error " + std::to_string(error_index(e)));
            w(error_index(e));
        }
    } else if (tag == "GN") {
        auto objects = r.get<std::vector<gs::Object>>();
        std::optional<gs::Registry> registry;
        std::uint32_t error = 0;
        try {
            registry = gs::Registry::create(std::move(objects));
        } catch (const std::runtime_error& e) {
            error = error_index(e);
        }
        coverage.add("GN result " + std::to_string(error));
        const bool trace_ok = r.peek() == 0;
        w(error);
        L.expect(w);
        w = Writer{};
        if (trace_ok) {
            const auto hits = r.get<std::vector<gs::Hit>>();
            std::vector<std::optional<std::uint32_t>> found;
            for (const auto& h : hits) found.push_back(registry ? registry->eligible_object(h) : std::nullopt);
            w(found);
        }
    } else if (tag == "GV") {
        auto records = r.records();
        const auto hits = r.get<std::vector<std::optional<gs::Hit>>>();
        ob::grab_runtime::validate(records, hits);
        w(records);
    } else if (tag == "GO") {
        MockWorld world{r.u()};
        auto objects = r.get<std::vector<gs::Object>>();
        const bool empty = objects.empty();
        std::vector<ob::grab_scene_game::MeshAssembly> bindings(r.u());
        for (auto& b : bindings) {
            b.mesh = r.u();
            b.assembly = r.u();
        }
        const auto registry = ob::grab_scene_game::Registry::create(kWorldMeshes, std::move(objects), std::move(bindings));
        const ob::grab_scene_game::Scene<MockWorld> scene{world, registry};
        const auto settings = r.get<ob::ground_sync::BoardSettings>();
        auto state = r.get<ob::ground_entry::State>();
        ob::grab_runtime::Owner owner;
        const auto ticks = r.u();
        for (std::uint32_t t = 0; t < ticks; ++t) {
            const auto op = r.u();
            const auto input = r.get<ob::grab::Input>();
            std::uint32_t error = 0;
            std::optional<ob::grab_runtime::Publication> publication;
            try {
                switch (op) {
                case 0: owner.execute_queries(scene); break;
                case 1: publication = owner.publish(); break;
                case 2: owner.sync(scene, input.context); break;
                case 3: ob::grab::sync(state, owner, settings, input); break;
                case 4: owner.invalidate(); break;
                case 5: owner.enter_reset(); break;
                case 6: state.flags_144_to_150[0] = false; break;
                default: throw std::runtime_error("unknown GO op");
                }
            } catch (const std::runtime_error& e) {
                error = error_index(e);
            }
            const std::string kind = empty ? "GO empty registry: " : "GO registry: ";
            if (!owner.validated.empty()) coverage.add(kind + "validated candidates");
            if (op == 3 && state.flags_144_to_150[0]) coverage.add(kind + "grab qualified (144[0])");
            if (publication) {
                if (publication->records[0]) coverage.add(kind + "published primary record");
                if (publication->object) coverage.add(kind + (publication->object->has_value() ? "published object" : "published no-object"));
            }
            w(error);
            put_owner(w, owner);
            w(state);
            if (op == 1) {
                w(publication->records);
                w(publication->object);
            }
            L.expect(w);
            w = Writer{};
            if (error != 0) break;
        }
        return;
    } else if (tag == "GW") {
        const MockWorld world{r.u()};
        auto objects = r.get<std::vector<gs::Object>>();
        std::vector<ob::grab_scene_game::MeshAssembly> bindings(r.u());
        for (auto& b : bindings) {
            b.mesh = r.u();
            b.assembly = r.u();
        }
        std::optional<ob::grab_scene_game::Registry> registry;
        std::uint32_t error = 0;
        try {
            registry = ob::grab_scene_game::Registry::create(kWorldMeshes, std::move(objects), std::move(bindings));
        } catch (const std::runtime_error& e) {
            error = error_index(e);
        }
        const bool trace_ok = r.peek() == 0;
        w(error);
        L.expect(w);
        w = Writer{};
        if (trace_ok) {
            if (!registry) throw std::runtime_error("GW registry diverged");
            const ob::grab_scene_game::Scene<MockWorld> scene{world, *registry};
            for (int k = 0; k < 4; ++k) {
                const auto line = r.get<gs::Line>();
                try {
                    const auto hit = scene.line(line);
                    w(0u);
                    w(hit);
                } catch (const std::runtime_error& e) {
                    w(error_index(e));
                }
                L.expect(w);
                w = Writer{};
                const auto d = r.get<gs::Descriptor>();
                try {
                    const auto rec = scene.resolve(d);
                    w(0u);
                    w(rec);
                } catch (const std::runtime_error& e) {
                    w(error_index(e));
                }
                L.expect(w);
                w = Writer{};
            }
        }
    } else {
        throw std::runtime_error("unknown trace tag " + tag);
    }
    L.expect(w);
}

Words settings_words(const skate3::anim::StockCollections& data) {
    Writer w;
    w(bg::settings::load(data));
    w(bg::settings::standard_angular_drag(data));
    w(data.real("physics_wipeout", "default", "SkateboardFriction"));
    w(data.real("physics_wipeout", "default", "SkateboardRestitution"));
    return w.w;
}

// ---------------------------------------------------------------- hand-made checks
// The reference's own unit tests (skate-core board_possession/tests.rs, skate-game
// grab_runtime/tests.rs), with the same synthetic settings / observations.
std::size_t unit_checks() {
    std::size_t failed = 0;
    const auto check = [&](bool ok, const char* what) {
        if (!ok) {
            std::printf("unit check failed: %s\n", what);
            ++failed;
        }
    };
    const auto constant = [](float v) {
        Graph<8> g;
        for (std::size_t i = 0; i < 8; ++i) {
            g.x[i] = static_cast<float>(i);
            g.y[i] = v;
        }
        return g;
    };
    bp::lifecycle::Settings s{30.f, 1000.f, 30.f, 5.f, 0.1f, constant(1.f), constant(0.5f), 18.f, constant(1.f), 20.f, 0.1f, 0.1f, 0.2f};
    const auto observation = [] {
        bp::lifecycle::Observation o{};
        o.processed.board_frame_64 = ob::IDENTITY;
        o.processed.player_frame_192 = ob::IDENTITY;
        o.processed.direction_400 = {0.f, 0.f, 1.f, 0.f};
        o.processed.hide_direction_464 = {0.f, 0.f, 1.f, 0.f};
        o.animation_board_frame_12624 = ob::IDENTITY;
        o.animation_hand_frames = {ob::IDENTITY, ob::IDENTITY};
        o.attachment_frame_0 = ob::IDENTITY;
        return o;
    };
    using Fields = ob::player_lifecycle::SkateboardControllerFields;
    const auto fields = [](std::uint32_t state) { return Fields{0, state, true}; };
    const auto ids = [](const Recorder& e) {
        std::vector<std::uint32_t> out;
        for (const auto& x : e.log) out.push_back(x[0]);
        return out;
    };
    { // drop runs the same-tick first throw and exactly eight batches
        bp::State st;
        auto f = fields(1);
        auto o = observation();
        Recorder e;
        o.processed.flags_2476 = 0x3000;
        st.update(f, o, s, e);
        check(f.state_448 == 2 && f.word_444 == 7, "drop: state 2, word 7");
        const auto order = ids(e);
        check(order.size() >= 5 && (std::vector<std::uint32_t>(order.begin(), order.begin() + 5) == std::vector<std::uint32_t>{2, 5, 6, 7, 9}),
              "drop: call order");
        for (int i = 0; i < 8; ++i) st.update(f, o, s, e);
        std::size_t torques = 0;
        for (const auto id : ids(e)) torques += id == 13;
        check(torques == 24 && f.word_444 == 0, "drop: 24 torques");
    }
    { // recall wins over distance hide and mount clamps duration down
        bp::State st;
        auto f = fields(2);
        auto o = observation();
        Recorder e;
        o.processed.board_frame_64[3] = {100.f, 0.f, 0.f, 7.f};
        o.processed.flags_2480 = 0x80000;
        st.update_state(f, o, s, e);
        check(f.state_448 == 4 && st.retrieval.duration_196 == 0.1f, "recall: state 4, duration 0.1");
        check(std::fabs(st.retrieval.initial_0[3][0] - 5.f) < 1e-5f && st.retrieval.initial_0[3][3] != 0.f, "recall: clamped position");
        check((ids(e) == std::vector<std::uint32_t>{6, 7, 1, 10}), "recall: call order");
    }
    { // returning contact precedes completion but mount ignores contact
        bp::State st;
        auto f = fields(4);
        auto o = observation();
        Recorder e;
        st.retrieval.progress_200 = 1.f;
        o.hand_contacts[1] = true;
        st.update_state(f, o, s, e);
        check(f.state_448 == 2, "returning contact: let go");
        f.state_448 = 4;
        o.processed.flags_2480 = 0x80000;
        e.log.clear();
        st.update_state(f, o, s, e);
        check(f.state_448 == 1 && (ids(e) == std::vector<std::uint32_t>{9, 0, 4, 6}), "mounted: hold");
    }
    { // unordered progress completes and only the selected hand is armed
        bp::State st;
        auto f = fields(4);
        const auto o = observation();
        Recorder e;
        st.retrieval.progress_200 = std::numeric_limits<float>::quiet_NaN();
        st.update_state(f, o, s, e);
        check(st.selected_hand_424 == 1, "NaN progress: hand 1");
        check((st.hands[0].dynamics == std::array<std::array<std::uint32_t, 4>, 2>{{{0, 0, 0, 2}, {0, 0, 0, 2}}}), "NaN progress: hand 0 off");
        check((st.hands[1].dynamics == std::array<std::array<std::uint32_t, 4>, 2>{{{0x4395ffff, 0, 0x468c9fff, 2}, {0x4395ffff, 0, 0x468c9fff, 2}}}),
              "NaN progress: hand 1 armed");
    }
    { // stop preserves the throw word from release and an off controller is inert
        bp::State st;
        auto f = fields(1);
        auto o = observation();
        Recorder e;
        o.processed.flags_2476 = 0x1000;
        st.stop(f, o, s, e);
        check(f.word_444 == 8 && f.state_448 == 0 && !f.system_on_452, "stop: word 8");
        e.log.clear();
        st.update(f, o, s, e);
        st.stop(f, o, s, e);
        check(e.log.empty() && f.word_444 == 8, "stop: inert");
    }
    { // angular request rejects orthogonal omega and retains singular behaviour
        const std::array<Vector, 3> tensor{{{2.f, 0.f, 0.f, 0.f}, {0.f, 3.f, 0.f, 0.f}, {0.f, 0.f, 5.f, 0.f}}};
        const auto a = bp::angular::acceleration_delta({0.1f, 0.f, 0.f, 0.f}, {2.f, 99.f, 0.f, 0.f}, tensor);
        check(std::fabs(a[0] - 240.f) < 0.01f && a[1] == 0.f, "angular: 240");
        const auto singular = bp::angular::acceleration_delta({0.1f, 0.f, 0.f, 0.f}, ob::ZERO, {});
        check(std::isnan(singular[0]) || std::isnan(singular[1]) || std::isnan(singular[2]), "angular: singular NaN");
    }
    { // fill uses the hidden initial position and the zero-axis quadrant
        bp::State st;
        const auto o = observation();
        st.retrieval.initial_0[3] = {1.f, 0.f, 0.f, 0.f};
        const auto result = bp::fill(fields(3), st, o.processed, ob::IDENTITY);
        check(ob::to_bits(result.angle_36) == 0x3fc90fdbu && result.free_312 && result.hiding_321, "fill: hidden");
        check(ob::to_bits(bp::math::quadrant_angle(-0.f, 0.f)) == 0xbfc90fdbu, "fill: signed zero");
    }
    // grab_runtime/tests.rs
    const auto record = [](std::uint32_t id, float y, float z) {
        gs::Record r;
        const Vector a{-1.f, y, z, 0.f}, b{1.f, y, z, 0.f};
        auto g = std::make_shared<gs::Geometry>();
        g->id = id;
        g->points = {a, b};
        r.geometry = g;
        r.words[47] = 2;
        r.words[48] = id;
        r.words[49] = id;
        r.words[52] = id;
        r.set_vector(64, a);
        r.set_vector(80, b);
        return r;
    };
    { // S3 validation reprocesses swap with the next hit, not the next triplet
        std::vector<gs::Record> records{record(1, 0.f, 1.f), record(2, 0.f, 1.f), record(3, 0.f, 1.f)};
        const std::vector<std::optional<gs::Hit>> hits{gs::Hit{0.5f, std::nullopt}, gs::Hit{0.5f, 3u}, std::nullopt, std::nullopt, gs::Hit{0.5f, 2u},
                                                       std::nullopt, std::nullopt, std::nullopt, std::nullopt};
        ob::grab_runtime::validate(records, hits);
        check(records.size() == 2 && records[0].descriptor().id == 3 && records[1].descriptor().id == 2, "validate: swap order");
    }
    { // nearest ineligible suppresses farther eligible; both height boundaries are exclusive
        const auto near = record(1, 0.6f, 0.1f), far = record(2, 0.f, 2.f);
        check(ob::grab_runtime::selection::best({far}, ob::ZERO).has_value(), "best: far eligible");
        check(!ob::grab_runtime::selection::best({far, near}, ob::ZERO).has_value(), "best: near suppresses");
        for (const float h : {-0.6f, 0.6f}) check(!ob::grab_runtime::selection::best({record(1, h, 0.2f)}, ob::ZERO).has_value(), "best: exclusive height");
    }
    { // invalidation preserves retained candidates and interactable completion
        ob::grab_runtime::Owner owner;
        owner.validated.push_back(record(1, 0.f, 1.f));
        owner.flags_12836 = 0xff;
        owner.interactable_result = std::optional<std::uint32_t>{44u};
        owner.data_ready = {true, true};
        owner.invalidate();
        check(owner.flags_12836 == 0x3f && owner.validated.size() == 1 && owner.interactable_result && **owner.interactable_result == 44 &&
                  !owner.data_ready[0] && !owner.data_ready[1],
              "invalidate");
        owner.enter_reset();
        check(!owner.interactable_result, "enter_reset");
    }
    { // publication consumes ready, not retained data
        ob::grab_runtime::Owner owner;
        owner.data[0] = record(1, 0.f, 1.f);
        owner.data_ready[0] = true;
        owner.interactable_result = std::optional<std::uint32_t>{55u};
        const auto first = owner.publish();
        check(first.records[0].has_value() && first.object && **first.object == 55 && owner.interactable_latched, "publish: first");
        const auto second = owner.publish();
        check(!second.records[0] && !second.object && owner.data[0].has_value(), "publish: second");
    }
    { // the empty registry (the viewer's): every tick's outputs
        const MockWorld world{0};
        const auto registry = ob::grab_scene_game::Registry::create(kWorldMeshes, {}, {});
        const ob::grab_scene_game::Scene<MockWorld> scene{world, registry};
        ob::grab_runtime::Owner owner;
        ob::ground_entry::State state;
        ob::grab::Input input;
        input.frame = ob::IDENTITY;
        input.flags_2476 = 0x400000;
        input.context = {0u, -1};
        const ob::ground_sync::BoardSettings settings{};
        for (int tick = 0; tick < 4; ++tick) {
            owner.execute_queries(scene);
            const auto p = owner.publish();
            check(!p.records[0] && !p.records[1], "empty: no records");
            check(tick == 0 ? !p.object : (p.object && !p.object->has_value()), "empty: completed no-object");
            check(!owner.interactable_latched, "empty: not latched");
            owner.sync(scene, input.context);
            check(owner.validated.empty() && (tick == 0 || (owner.flags_12836 & 0x80u) != 0), "empty: empty completed batch");
            state.flags_144_to_150[0] = false;
            ob::grab::sync(state, owner, settings, input);
            check(!state.flags_144_to_150[0] && state.counter_152 == 0 && state.counter_156 == 0, "empty: never grabs");
        }
    }
    return failed;
}
} // namespace

int main(int argc, char** argv) {
    if (const std::size_t failed = unit_checks(); failed != 0) {
        std::printf("FAIL: %zu hand-made unit checks\n", failed);
        return 1;
    }
    std::puts("hand-made unit checks passed");
    // ==== bug-scan ==== the recording predates TeleportPlayerNow's second Stop pass (82DB8D6C..8DA4); see rust_parity.hpp.
    skate3::viewer::reference::rust_parity::teleport_keeps_throw_countdown = true;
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
    Context ctx;
    std::optional<Words> stock;
    if (argc >= 3 && std::filesystem::exists(argv[2])) {
        ctx.data = skate3::anim::StockCollections::load(argv[2]);
        stock = settings_words(*ctx.data);
    } else {
        std::puts("S (stock settings) and LX (live Effects) records skipped: db.big absent");
    }
    std::map<std::string, Totals> totals;
    std::string line, tag;
    Words words;
    std::size_t number = 0;
    try {
        while (std::getline(in, line)) {
            ++number;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty() || line[0] == '#') continue;
            if (!parse_line(line, tag, words)) throw std::runtime_error("malformed trace line " + std::to_string(number));
            Reader r{words};
            Line L{r, totals[tag], tag, number};
            // LX runs the live Effects with the stock LiveState / possession settings.
            if ((tag == "S" || tag == "LX") && !stock) continue;
            if (tag == "S") {
                Writer w;
                for (const std::uint32_t x : *stock) w.word(x);
                L.expect(w);
            } else {
                replay(tag, L, ctx);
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
    std::puts("coverage:");
    for (const auto& [key, count] : coverage.counts) std::printf("  %-48s %zu\n", key.c_str(), count);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("total: records %zu words %zu mismatched words %zu (lines %zu); f32 words differing only in NaN sign/payload %zu; %.1f s\n", lines,
                total_words, bad_words, bad_lines, nan_words, seconds);
    if (lines == 0) {
        std::puts("FAIL: empty trace");
        return 1;
    }
    return bad_words == 0 ? 0 : 1;
}
