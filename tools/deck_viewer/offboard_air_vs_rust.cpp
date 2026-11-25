// offboard_air_vs_rust: replays the private Rust reference trace
// (research/private/offboard-ref-stage/air: the read-only skate-core off-board air launch, BipedAir
// recovered state, air selector, hippy jump, landing manager / state and skeleton placement, plus
// verbatim copies / explicit-input re-expressions of the crate-private skate-game adapters, see
// that member's game.rs) through tools/deck_viewer/offboard_air.hpp and requires every output word
// to be bit-identical.
// Arguments: <trace> <db.big> <University.skate> [stock asset root]. Skips (exit 0) when the trace
// or db.big is absent; without the University package the owner sequences on world 0 are skipped
// (counted).
// Every struct's field order below (fields()) is its Rust declaration order, the order the
// harness's `Put` writes; std::optional = flag word, then the value only when present;
// std::vector = count, then the elements; usize = one word. Results: 0 then the value, or 1 then
// fnv32 of the error message.
#include "offboard_air.hpp"
#include "skate3/assets/skate_map.hpp"
#include <algorithm>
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
#include <type_traits>
#include <vector>

namespace {
namespace ob = skate3::viewer::reference::offboard;
namespace rc = ob::biped_air::recovered;
namespace cs = ob::air_selector;
namespace ld = ob::landing_deck;
namespace ls = ob::landing_state;
namespace gq = ob::ground_query;
namespace bw = ob::board_world;
namespace tj = skate3::viewer::reference::trajectory;
namespace fk = skate3::viewer::reference::foot_ik;
namespace wo = skate3::viewer::reference::wipeout;
namespace bg = ob::biped_air_game;
namespace lg = ob::landing_on_deck;
using Words = std::vector<std::uint32_t>;
using ob::Frame;
using ob::Vector;
using ob::Vector3;
using RootFrames = skate3::viewer::reference::SkeletonRootFrames;
using skate3::anim::input::PointGraph;

// ---------------------------------------------------------------- field lists (Rust order)
template <class V> void fields(V& v, Vector3& t) { v(t.x); v(t.y); v(t.z); }
template <class V> void fields(V& v, tj::Trajectory& t) { v(t.position); v(t.velocity); v(t.acceleration); v(t.duration); }
template <class V> void fields(V& v, tj::QueryRequest& t) { v(t.trajectory); v(t.radius); v(t.start_error); v(t.end_error); }
template <class V> void fields(V& v, tj::QueryResult& t) {
    v(t.contact_position); v(t.contact_normal); v(t.landing_normal); v(t.contact_time); v(t.contact_transform); v(t.contact_frame);
    v(t.surface); v(t.geometry);
}
template <class V> void fields(V& v, tj::Prediction& t) { v(t.result); v(t.request); }
template <class V> void fields(V& v, ob::air_launch::Packet& t) {
    v(t.velocity_0); v(t.secondary_velocity_16); v(t.position_32); v(t.up_48); v(t.forward_64); v(t.board_position_80); v(t.scalar_96);
    v(t.scalar_100); v(t.scalar_104); v(t.kind_108); v(t.kind_112); v(t.has_board_position_116); v(t.flag_117);
}
template <class V> void fields(V& v, ob::air_launch::DepartureGeometry& t) { v(t.point_1120); v(t.axis_1136); }
template <class V> void fields(V& v, ob::air_launch::Processed& t) {
    v(t.board_position_112); v(t.forward_224); v(t.up_544); v(t.position_592); v(t.velocity_608); v(t.velocity_912); v(t.departure_geometry);
    v(t.flags_2472); v(t.flags_2476); v(t.flags_2480); v(t.previous_state_2504); v(t.current_state_2508); v(t.current_category_2512);
    v(t.previous_category_2516); v(t.raw_x_2692); v(t.raw_z_2688);
}
template <class V> void fields(V& v, ob::air_launch::Settings& t) { v(t.jump_speed_scalar); v(t.jump_height); }
template <class V> void fields(V& v, rc::TrajectoryResult& t) {
    v(t.position_272); v(t.velocity_288); v(t.normal_304); v(t.contact_velocity_320); v(t.contact_position_336); v(t.adjustment_352); v(t.apex_368);
    v(t.time_remaining_384); v(t.duration_388); v(t.scalar_392); v(t.apex_time_396); v(t.frame_400); v(t.valid_404); v(t.word_408);
}
template <class V> void fields(V& v, rc::OffBoardOutput& t) {
    v(t.scalar_32); v(t.vector_64); v(t.scalar_92); v(t.vector_96); v(t.word_144); v(t.scalar_148); v(t.scalar_152); v(t.scalar_156);
    v(t.vector_160); v(t.vector_176); v(t.vector_192); v(t.vector_208); v(t.vector_224); v(t.vector_240); v(t.flag_320); v(t.flag_328);
    v(t.flag_331);
}
template <class V> void fields(V& v, ob::cadence::BipedPhase& t) { v(t.phase); v(t.rate); v(t.target); v(t.duration); v(t.forward_target); }
template <class V> void fields(V& v, ob::cadence::BipedCadence& t) { v(t.phase); v(t.locomotion_index); }
template <class V> void fields(V& v, rc::State& t) {
    v(t.frame_80); v(t.frame_144); v(t.frame_208); v(t.result); v(t.body_target_416); v(t.height_432); v(t.body_offset_436); v(t.blend_440);
    v(t.time_remaining_444); v(t.duration_448); v(t.frame_452); v(t.local_contact_464); v(t.initial_up_480); v(t.adjustment_496);
    v(t.vector_512); v(t.restart_normal_528); v(t.flags_544_550); v(t.cadence); v(t.active);
}
template <class V> void fields(V& v, rc::EnterInput& t) {
    v(t.animation_frame); v(t.body_position_15872); v(t.body_position_15936); v(t.position_592); v(t.up_544); v(t.flags_2484);
}
template <class V> void fields(V& v, rc::height::HeightInput& t) { v(t.bone15); v(t.bone19); v(t.bone1); v(t.up_544); v(t.velocity_608); }
template <class V> void fields(V& v, rc::post::PostInput& t) {
    v(t.flags_2484); v(t.state_timer_2664); v(t.forward_224); v(t.side_192); v(t.input_2708); v(t.input_2704);
}
template <class V> void fields(V& v, rc::post::checks::Thresholds& t) { v(t.squash); v(t.displacement); v(t.body_contact); v(t.arm_contact); }
template <class V> void fields(V& v, rc::post::Settings& t) { v(t.skeleton_air); v(t.offboard_air); v(t.offboard_min_speed); }
template <class V> void fields(V& v, rc::collision::Response& t) { v(t.request_52); v(t.restart); }
template <class V> void fields(V& v, rc::sampling::Selection& t) {
    v(t.trajectory_8144); v(t.normal_6144); v(t.velocity_6160); v(t.position_6176); v(t.valid_6200); v(t.result_present_3888);
    v(t.landing_frame_8480); v(t.scalar_8392); v(t.word_8396); v(t.candidate_scalar_100);
}
template <class V> void fields(V& v, rc::sampling::SelectorState& t) {
    v(t.pending_8492); v(t.restart_allowed_8493); v(t.preinitialized_8494); v(t.fallback_8208); v(t.selection); v(t.adjustment_8336);
    v(t.blend_8384); v(t.elapsed_8388); v(t.frame_8484);
}
template <class V> void fields(V& v, rc::selection::Candidate& t) {
    v(t.trajectory); v(t.normal_64); v(t.contact_velocity_80); v(t.contact_position_96); v(t.start_frame_112); v(t.landing_frame_116);
    v(t.valid_120); v(t.special_121);
}
template <class V> void fields(V& v, rc::feet::Line& t) { v(t.position); v(t.normal); v(t.surface); v(t.valid); }
template <class V> void fields(V& v, rc::feet::Input& t) {
    v(t.lines); v(t.local_foot_pairs); v(t.world_foot_pairs); v(t.root); v(t.inverse_root); v(t.effective_root); v(t.position); v(t.velocity);
    v(t.flags_2476); v(t.flags_2480); v(t.flags_2484); v(t.state);
}
template <class V> void fields(V& v, rc::feet::Target& t) { v(t.position); v(t.world); v(t.blend); v(t.normal); }
template <class V> void fields(V& v, ob::board_possession::manager::Hand& t) {
    v(t.vectors_0_to_64); v(t.word_80); v(t.flag_84); v(t.scalars_96_100); v(t.flags_104_to_107);
}
template <class V> void fields(V& v, ob::board_possession::manager::State& t) {
    v(t.hands); v(t.vectors_224_to_272); v(t.scalars_288_to_296); v(t.word_300); v(t.flags_304_to_307); v(t.words_308_to_316);
}
template <class V> void fields(V& v, cs::Settings& t) { v(t.height); v(t.sphere_radius); v(t.start_index); }
template <class V> void fields(V& v, cs::Context& t) { v(t.selection_flags_2948); v(t.matching_group_2952); v(t.up_544); v(t.forward_224); }
template <class V> void fields(V& v, cs::Selector& t) {
    v(t.sampling); v(t.launch); v(t.candidates); v(t.predictions); v(t.scores); v(t.selected_index); v(t.selected_candidate); v(t.offset_8272);
    v(t.correction_8304); v(t.ledge_normal_8320); v(t.ledge_selected_8496); v(t.just_changed_8497); v(t.requery_pending_8499);
    v(t.requery_count_8488); v(t.requery_position_8352); v(t.requery_normal_8368);
}
template <class V> void fields(V& v, cs::ledge::Adjustment& t) { v(t.edge); v(t.point); v(t.lowered_trajectory); v(t.landing_frame); v(t.radius); }
template <class V> void fields(V& v, gq::Frame& t) { v(t.right); v(t.up); v(t.forward); v(t.position); }
template <class V> void fields(V& v, gq::QueryContext& t) { v(t.selection_flags_2948); v(t.matching_id_2952); }
template <class V> void fields(V& v, gq::Edge& t) { v(t.start); v(t.end); }
template <class V> void fields(V& v, gq::EdgeSearch& t) { v(t.min); v(t.max); v(t.frame); v(t.context); v(t.narrow_forward); }
template <class V> void fields(V& v, gq::Line& t) { v(t.start); v(t.end); v(t.radius); }
template <class V> void fields(V& v, gq::LineHit& t) { v(t.position); v(t.face_normal); v(t.fraction); v(t.packed_surface); }
template <class V> void fields(V& v, ld::Settings& t) { v(t.deck_min_uprightness); v(t.approximate_com_height); }
template <class V> void fields(V& v, ld::Input& t) {
    v(t.board_up_80); v(t.board_position_112); v(t.board_velocity_400); v(t.up_544); v(t.support_1776); v(t.flags_2480); v(t.mode_2540);
    v(t.wheel_contacts_2556);
}
template <class V> void fields(V& v, ld::SyncInput& t) { v(t.position_592); v(t.flags_2488); }
template <class V> void fields(V& v, ld::UpdateOutput& t) {
    v(t.can_land); v(t.trajectory_valid); v(t.time_to_land); v(t.elapsed); v(t.landing_time); v(t.apex_time); v(t.position); v(t.landing_velocity);
    v(t.launch_position); v(t.landing_position); v(t.normal); v(t.apex_position); v(t.direction); v(t.up); v(t.query);
}
template <class V> void fields(V& v, ld::FillOutput& t) { v(t.can_land_316); v(t.hippy_hurdling_317); v(t.moving_contact); }
template <class V> void fields(V& v, ld::Manager& t) {
    v(t.trajectory_32); v(t.proposed_96); v(t.elapsed_160); v(t.trajectory_valid_164); v(t.ik_offset_176); v(t.vector_192); v(t.moving_contact_208);
    v(t.vector_224); v(t.obstruction_height_240); v(t.time_to_land_244); v(t.proposed_time_248); v(t.completed_queries_252); v(t.can_land_256);
    v(t.force_257); v(t.blocked_258); v(t.tested_259); v(t.hippy_hurdling_260); v(t.publish_moving_contact_261); v(t.pending_262);
}
template <class V> void fields(V& v, ls::Settings& t) {
    v(t.minimum_auto_angle); v(t.automatic_speed); v(t.input_speed); v(t.input_delta); v(t.automatic_delta); v(t.maximum_landing_speed);
}
template <class V> void fields(V& v, ls::State& t) {
    v(t.output); v(t.time_to_land); v(t.dangerous); v(t.near_deck); v(t.turning); v(t.hippy); v(t.takeoff_frames); v(t.spin_rate);
    v(t.applied_spin); v(t.transition_angle); v(t.accumulated_spin); v(t.half_turns); v(t.next_half_turns);
}
template <class V> void fields(V& v, ls::Entry& t) {
    v(t.previous_category); v(t.hippy); v(t.strength); v(t.board_position); v(t.com_position); v(t.com_velocity); v(t.board_velocity); v(t.up);
    v(t.hips_up); v(t.animation_right); v(t.reversed);
}
template <class V> void fields(V& v, ob::hippy_jump::Input& t) {
    v(t.desired_height); v(t.board_position); v(t.centre_of_mass_position); v(t.reference_up); v(t.current_velocity);
}
template <class V> void fields(V& v, wo::Requests& t) { v(t.reasons); v(t.values); v(t.count); v(t.cooldown); v(t.contact_frames); v(t.balance); v(t.mode); }
template <class V> void fields(V& v, wo::Mode& t) { v(t.check_squash); v(t.check_bad_landing); v(t.ground_xz); v(t.bad_landing_scale); }
template <class V> void fields(V& v, fk::ExternalTarget& t) { v(t.world_position); v(t.animation_position); v(t.normal); v(t.normal_set); v(t.normal_blend); }
template <class V> void fields(V& v, ob::controller::GroundResult& t) {
    v(t.physical_frame); v(t.animation_frame); v(t.surface_frame); v(t.velocity); v(t.position); v(t.angular_velocity); v(t.alternate); v(t.sliding);
}
template <class V> void fields(V& v, ob::OffBoardFields& t) {
    v(t.scalar_32); v(t.vector_64); v(t.scalar_92); v(t.vector_96); v(t.word_144); v(t.scalar_148); v(t.scalar_152); v(t.scalar_156);
    v(t.vector_160); v(t.vector_176); v(t.vector_192); v(t.vector_208); v(t.vector_224); v(t.vector_240); v(t.flags_306_307); v(t.flag_315);
    v(t.flag_316); v(t.hippy_hurdling_317); v(t.flag_318); v(t.flag_320); v(t.flag_328); v(t.trajectory_valid_331);
}
template <class V> void fields(V& v, ob::GroundFields& t) { v(t.landing_half_turns_312); v(t.hippy_jumping_322); v(t.hippy_takeoff_323); }
template <class V> void fields(V& v, ob::landing_deck_game::Sources& t) {
    v(t.processed); v(t.position_592); v(t.velocity_608); v(t.actor_query_2952); v(t.flags_2488); v(t.vector_928_y);
}
template <class V> void fields(V& v, bg::SkeletonInput& t) { v(t.frame_208); v(t.trajectory_position_272); v(t.body_target_416); v(t.lift_436); v(t.board_forward_96); }
template <class V> void fields(V& v, lg::Wobble& t) { v(t.near_deck); v(t.mirrored); }
template <class V> void fields(V& v, ob::air_feet::Sources& t) {
    v(t.lines); v(t.root); v(t.inverse_root); v(t.pose_15_16_19_20); v(t.position_592); v(t.velocity_608); v(t.flags_2476); v(t.flags_2480);
    v(t.flags_2484); v(t.state_2508);
}
template <class V> void fields(V& v, bg::UpdateSources& t) {
    v(t.flags_2472); v(t.flags_2476); v(t.flags_2488); v(t.animation_end_com); v(t.biped_start_angle); v(t.up_544); v(t.position_592);
    v(t.collision_extra_errors); v(t.context); v(t.launch); v(t.height); v(t.effective_frame); v(t.gravity); v(t.board_deck); v(t.feet);
}
template <class V> void fields(V& v, bg::EnterSources& t) {
    v(t.entry); v(t.state_2504); v(t.state_2508); v(t.launch); v(t.gravity); v(t.context); v(t.velocity_608); v(t.previous_frame_192);
}
template <class V> void fields(V& v, lg::EnterSources& t) {
    v(t.category_2516); v(t.flags_2468); v(t.flags_2476); v(t.flags_2480); v(t.jump_strength); v(t.board_deck); v(t.position_592);
    v(t.velocity_608); v(t.board_velocity_400); v(t.up_544); v(t.hips); v(t.animation_right_192);
}
template <class V> void fields(V& v, lg::AdvanceSources& t) {
    v(t.landing); v(t.toolkit_effective_forward); v(t.animation_forward_224); v(t.state_timer_2664); v(t.physical_body_spin); v(t.flags_2468);
    v(t.flags_2476); v(t.flags_2484);
}
template <class V> void fields(V& v, lg::FinishSources& t) { v(t.physical_toe_y); v(t.animation_to_world); v(t.animation_com_10960); v(t.unadjusted_board); }
template <class V> void fields(V& v, ob::ground_air::LaunchInput& t) { v(t.processed); v(t.elapsed_2664); v(t.skeleton_point_10960); }
template <class V> void fields(V& v, bw::Bounds& t) { v(t.min); v(t.max); }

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
    template <class T>
        requires requires(Writer& wr, T& t) { fields(wr, t); }
    void operator()(const T& t) { fields(*this, const_cast<T&>(t)); }
};

std::uint32_t fnv(std::string_view s) {
    std::uint32_t h = 0x811c9dc5u;
    for (const char c : s) {
        h ^= static_cast<std::uint8_t>(c);
        h *= 0x01000193u;
    }
    return h;
}
// Result<T>: 0 then the value, or 1 then fnv32(message).
template <class F> void result(Writer& w, F&& f) {
    try {
        if constexpr (std::is_void_v<decltype(f())>) {
            f();
            w(0u);
        } else {
            auto value = f();
            w(0u);
            w(value);
        }
    } catch (const std::logic_error&) {
        throw; // a Rust panic: never part of the reference behavior the harness records
    } catch (const std::exception& e) {
        w(1u);
        w(fnv(e.what()));
    }
}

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
std::uint32_t fnv_words(const std::vector<std::uint32_t>& words) {
    std::uint32_t h = 0x811c9dc5u;
    for (const std::uint32_t w : words)
        for (int b = 0; b < 4; ++b) {
            h ^= (w >> (8 * b)) & 0xFFu;
            h *= 0x01000193u;
        }
    return h;
}

// ---------------------------------------------------------------- owner subsets (harness put functions)
ob::controller::State new_controller() { return ob::controller::State(std::array<std::optional<ob::controller::ClipMetric>, 3>{}); }
// ctl_in: inputs set on a fresh State::new([None; 3]).
void ctl_in(Reader& r, ob::controller::State& c) {
    r(c.frame_output.frame);
    r(c.motion.frame_0);
    r(c.contact.active);
    r(c.motion.speed_704);
    r(c.intent.steering);
    r(c.motion.angular_velocity_688);
    r(c.correction_target_592);
    r(c.motion.correction_576);
    r(c.cadence);
}
void ctl_out(Writer& w, const ob::controller::State& c) {
    w(c.frame_output.frame);
    w(c.motion.frame_0);
    w(c.motion.published_frame_64);
    w(c.contact.active);
    w(c.motion.speed_704);
    w(c.motion.velocity_480);
    w(c.intent.steering);
    w(c.motion.angular_velocity_688);
    w(c.correction_target_592);
    w(c.motion.correction_576);
    w(c.motion.correction_enabled_711);
    w(c.cadence);
    w(c.position_368);
    w(c.surface.spring_normal);
    w(c.surface.spring_delta);
}
void ik_read(Reader& r, fk::FootIkState& ik) {
    ik.feet_enabled = r.u() != 0u;
    for (auto& limb : ik.limbs) {
        limb.mode = static_cast<fk::Mode>(r.u());
        r(limb.board_blend);
        r(limb.external_blend);
        r(limb.target_blend);
        r(limb.external_target_set);
        r(limb.local_target_set);
    }
    for (auto& t : ik.external_targets) r(t);
}
void ik_write(Writer& w, const fk::FootIkState& ik) {
    w(ik.feet_enabled);
    for (const auto& limb : ik.limbs) {
        w(static_cast<std::uint32_t>(limb.mode));
        w(limb.board_blend);
        w(limb.external_blend);
        w(limb.target_blend);
        w(limb.external_target_set);
        w(limb.local_target_set);
    }
    for (const auto& t : ik.external_targets) w(t);
}
void roots_read(Reader& r, RootFrames& roots) {
    r(roots.initialize_heading);
    r(roots.animation_to_world);
    r(roots.world_to_animation);
}
void roots_write(Writer& w, const RootFrames& roots) {
    w(roots.initialize_heading);
    w(roots.animation_to_world);
    w(roots.world_to_animation);
}
wo::Frame frame_obs(Reader& r) {
    wo::Frame f;
    r(f.pose_error);
    r(f.maximum_pose_error);
    r(f.regions_force);
    return f;
}

// ---------------------------------------------------------------- stock settings
struct Stock {
    PointGraph<8> turn;
    ob::air_launch::Settings launch;
    ob::air_selector_game::Settings selector;
    rc::post::Settings checks;
    ld::Settings landing;
    lg::Runtime runtime;
    static Stock load(const skate3::anim::StockCollections& data) {
        Stock s;
        s.turn = ob::settings::curves::load<8>(data, "physics_biped", "TurnVsSpeed").first;
        s.launch.jump_speed_scalar = data.real("physics_biped", "default", "JumpSpeedScalar");
        s.launch.jump_height = data.real("physics_biped", "default", "JumpHeight");
        s.selector = ob::air_selector_game::Settings::load(data);
        s.checks = bg::load_checks(data);
        s.landing = ob::landing_deck_game::Owner::load(data).settings;
        s.runtime = lg::Runtime::load(data);
        return s;
    }
};

// ---------------------------------------------------------------- replay state
struct Seq {
    bool active{};
    const bw::BoardWorld* world{};
    std::optional<ob::contact_toolkit::StaticScene> scene;
    std::optional<ob::air_selector_game::AirSelector> selector;
    bg::BipedAir air;
    ob::landing_deck_game::Owner landing;
    lg::Runtime runtime;
    ob::air_feet::ManagerState feet;
    fk::FootIkState ik;
    std::optional<ob::controller::State> controller;
    ob::ground_entry::State ground;
    RootFrames roots;
    wo::Requests requests;
    bg::SkeletonInput skeleton;
    ld::UpdateOutput landing_output;
    lg::AdvanceSources advance;
};
struct Replay {
    std::filesystem::path university;
    std::optional<Stock> stock;
    std::optional<std::vector<bw::WorldTriangle>> university_triangles;
    std::optional<bw::QueryMetadata> university_metadata;
    std::map<std::uint32_t, std::unique_ptr<bw::BoardWorld>> worlds;
    Seq seq;
    struct Building {
        std::uint32_t index{}, kind{}, triangles{}, meshes{}, edges{}, island_flags{};
        std::vector<bw::WorldTriangle> inline_triangles;
        std::vector<std::uint16_t> inline_surfaces;
        bw::QueryMetadata metadata;
        bool available{};
    };
    std::optional<Building> building;
    std::array<std::size_t, 8> coverage{};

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
};

void dump_selector(Writer& w, const ob::air_selector_game::AirSelector& s) {
    w(s.core);
    w(s.completed_launch);
    w(s.completed_requery);
}
void dump_landing_owner(Writer& w, const ob::landing_deck_game::Owner& o) {
    w(o.manager);
    w(o.completion);
}
void dump_air(Writer& w, const Seq& s) {
    w(s.air.state);
    dump_selector(w, *s.selector);
    dump_landing_owner(w, s.landing);
    w(s.feet);
    ik_write(w, s.ik);
    ctl_out(w, *s.controller);
    w(s.requests);
}
void dump_update(Writer& w, const Seq& s) {
    w(s.air.state);
    dump_selector(w, *s.selector);
    w(s.feet);
    ik_write(w, s.ik);
    w(s.requests);
}
void dump_finish(Writer& w, const Seq& s) {
    w(s.air.state);
    ctl_out(w, *s.controller);
    dump_landing_owner(w, s.landing);
}
void dump_post(Writer& w, const Seq& s) {
    dump_landing_owner(w, s.landing);
    w(s.requests);
}
void dump_landing(Writer& w, const Seq& s) {
    w(s.runtime.state);
    dump_landing_owner(w, s.landing);
    ik_write(w, s.ik);
    w(s.requests);
}

// ---------------------------------------------------------------- world records (as offboard_contacts_vs_rust)
void world_record(Replay& R, const std::string& tag, Line& L) {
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
            Reader again{r.w, 2};
            Line check{again, L.totals, L.tag, L.number};
            check.expect(w);
            L.bad += check.bad;
            if (L.first.empty()) L.first = check.first;
        }
        R.building = std::move(b);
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
    } else {
        Replay::Building& b = *R.building;
        if (tag == "M") {
            bw::QueryMesh m;
            const std::size_t k = b.metadata.meshes.size();
            const bool retail = b.kind == 0 && b.available;
            if (retail) {
                const bw::QueryMesh& c = R.university_metadata->meshes.at(k);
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
                w(c.triangle_range.start);
                w(c.triangle_range.end);
                w(c.local_bounds.min);
                w(c.local_bounds.max);
                w(static_cast<std::uint32_t>(c.pool));
                w(c.matching_group);
                w(c.rejection_flags);
                w(c.geometry);
                w(fnv_words(hash_words));
                L.expect(w);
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
                    h(fnv_words(hash_words));
                    L.expect(h);
                } else {
                    r.u();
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
        if (b.metadata.meshes.size() == b.meshes && b.metadata.static_edges.size() == b.edges &&
            (b.kind == 0 || b.inline_triangles.size() == b.triangles)) {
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
}

// ---------------------------------------------------------------- unit records
void unit_record(Replay& R, const std::string& tag, Line& L) {
    Reader& r = L.r;
    const Stock& st = *R.stock;
    Writer w;
    if (tag == "S") {
        w(st.launch);
        w(st.turn.x);
        w(st.turn.y);
        w(st.selector.query);
        w(st.selector.blend.x);
        w(st.selector.blend.y);
        w(st.selector.deck_center_to_truck);
        w(st.checks);
        w(st.landing);
        w(st.runtime.settings);
        w(st.runtime.root_settings.root_y_offset);
        w(st.runtime.root_settings.capsule_radius);
        w(st.runtime.root_settings.capsule_length);
    } else if (tag == "LP") {
        auto packet = r.get<ob::air_launch::Packet>();
        auto c = new_controller();
        ctl_in(r, c);
        const auto settings = r.get<ob::air_launch::Settings>();
        const auto p = r.get<ob::air_launch::Processed>();
        const bool current = r.u() != 0u;
        w(static_cast<std::uint32_t>(ob::air_launch::mode(p, current)));
        result(w, [&] { ob::air_launch::produce(packet, c, st.turn, settings, p, current); });
        w(packet);
    } else if (tag == "RS") {
        const std::uint32_t op = r.u();
        auto s = r.get<rc::State>();
        switch (op) {
        case 0: s.reset(); break;
        case 1: s.begin_enter(r.get<rc::EnterInput>()); break;
        case 2: s.finish_enter(r.get<rc::EnterInput>()); break;
        case 3: w(s.begin_update()); break;
        case 4: s.update_times(); break;
        case 5: {
            auto c = new_controller();
            ctl_in(r, c);
            const float phase = r.f();
            s.update_cadence(c, phase);
            ctl_out(w, c);
            break;
        }
        case 6: w(s.output()); break;
        case 7: {
            const auto h = r.get<rc::height::HeightInput>();
            w(rc::height::projected_height(h.bone15, h.bone19, s.result.position_272, h.up_544));
            s.correct_height(h);
            break;
        }
        case 8: {
            const auto input = r.get<rc::post::PostInput>();
            const auto settings = r.get<rc::post::Settings>();
            const wo::Frame frame = frame_obs(r);
            const auto mode = r.get<wo::Mode>();
            const auto root_velocity = r.get<Vector>();
            auto q = r.get<wo::Requests>();
            s.post_physics(input, settings, frame, mode, root_velocity, q);
            w(q);
            break;
        }
        case 9: {
            const auto errors = r.get<std::array<Vector, 2>>();
            const auto up = r.get<Vector>();
            const bool allowed = r.u() != 0u;
            w(s.collision_response(errors, up, allowed));
            break;
        }
        case 10: {
            const auto packet = r.get<ob::air_launch::Packet>();
            const auto normal = r.get<Vector>();
            const auto position = r.get<Vector>();
            const auto up = r.get<Vector>();
            const float foot = r.f();
            w(s.restart_packet(packet, normal, position, up, foot));
            break;
        }
        case 11: {
            const auto f = r.get<Frame>();
            const auto normal = r.get<Vector>();
            s.finish_restart(f, normal);
            break;
        }
        case 12: s.correct_restarted_sample(); break;
        case 13: w(s.animation_adjustment(r.get<Vector>())); break;
        case 14: {
            const float angle = r.f();
            const std::uint32_t flags = r.u();
            s.orient_sample(angle, flags);
            break;
        }
        case 15: w(rc::State::landing_assist_limit(r.f())); break;
        case 16: s.finish_landing_latch(); break;
        case 17: {
            auto c = new_controller();
            ctl_in(r, c);
            const auto p = r.get<ob::air_launch::Processed>();
            result(w, [&] { return s.launch_packet(p, c, st.turn, st.launch); });
            break;
        }
        default: {
            auto sel = r.get<rc::sampling::SelectorState>();
            s.exit(sel);
            w(sel);
            break;
        }
        }
        w(s);
    } else if (tag == "SM") {
        const std::uint32_t op = r.u();
        auto s = r.get<rc::sampling::SelectorState>();
        switch (op) {
        case 0: {
            const std::int32_t frame = static_cast<std::int32_t>(r.u());
            const float timestep = r.f();
            auto o = r.get<rc::TrajectoryResult>();
            s.sample(frame, timestep, st.selector.blend, o);
            w(o);
            break;
        }
        case 1: {
            const auto c = r.get<rc::selection::Candidate>();
            auto p = r.get<tj::Prediction>();
            const auto offset = r.get<Vector>();
            w(s.commit(c, p, offset));
            w(p);
            break;
        }
        case 2: s = rc::sampling::SelectorState::reset_sampling(r.f()); break;
        case 3: {
            const auto a = r.get<Vector>();
            const auto b = r.get<Vector>();
            const auto c = r.get<Vector>();
            s.seed_fallback(a, b, c);
            break;
        }
        default: {
            const auto scores = r.get<std::vector<float>>();
            w(rc::selection::selected_index(scores));
            break;
        }
        }
        w(s);
    } else if (tag == "AS") {
        const std::uint32_t op = r.u();
        auto s = r.get<cs::Selector>();
        switch (op) {
        case 0: s = cs::Selector(r.get<ob::air_launch::Packet>()); break;
        case 1: s.reset(); break;
        case 2: s.exit(); break;
        case 3: {
            const auto p = r.get<ob::air_launch::Packet>();
            const auto g = r.get<Vector>();
            const auto q = r.get<cs::Settings>();
            result(w, [&] { return s.begin_launch(p, g, q); });
            break;
        }
        case 4: {
            const std::int32_t frame = static_cast<std::int32_t>(r.u());
            auto o = r.get<rc::TrajectoryResult>();
            s.sample(frame, ob::air_selector::DT, st.selector.blend, o);
            w(o);
            break;
        }
        case 5: {
            const std::uint32_t a = r.u(), b = r.u();
            const float radius = r.f();
            result(w, [&] { return s.begin_requery(a, b, radius); });
            break;
        }
        case 6: {
            const std::int32_t frame = static_cast<std::int32_t>(r.u());
            const auto animation = r.get<Vector>();
            const auto axes = r.get<Frame>();
            const float radius = r.f();
            s.adjust_animation(frame, animation, axes, radius);
            break;
        }
        case 7: {
            const auto results = r.get<std::vector<tj::QueryResult>>();
            result(w, [&] { s.observe_launch(results); });
            break;
        }
        case 8: {
            const auto ctx = r.get<cs::Context>();
            const auto first = r.get<rc::selection::Candidate>();
            const auto ledge = r.get<std::optional<cs::ledge::Adjustment>>();
            result(w, [&] { return s.select_launch(ctx, first, ledge); });
            break;
        }
        case 9: {
            const auto p = r.get<tj::Prediction>();
            result(w, [&] { s.complete_requery(p); });
            break;
        }
        default: {
            const auto t = r.get<tj::Trajectory>();
            const float radius = r.f();
            const auto q = cs::request(t, radius);
            w(q);
            result(w, [&] { cs::validate_request(q); });
            break;
        }
        }
        w(s);
    } else if (tag == "LG") {
        const std::uint32_t op = r.u();
        switch (op) {
        case 0: {
            const auto c = r.get<rc::selection::Candidate>();
            const auto p = r.get<tj::Prediction>();
            const auto ctx = r.get<cs::Context>();
            w(cs::ledge::search(c, p, ctx));
            break;
        }
        case 1: {
            const auto edges = r.get<std::vector<gq::Edge>>();
            const auto reference = r.get<Vector>();
            w(cs::ledge::filter_edges(edges, reference));
            break;
        }
        case 2: {
            const auto t = r.get<tj::Trajectory>();
            const auto point = r.get<Vector>();
            const auto normal = r.get<Vector>();
            w(cs::ledge::plane_time(t, point, normal));
            break;
        }
        case 3: {
            const auto c = r.get<rc::selection::Candidate>();
            const auto p = r.get<tj::Prediction>();
            const auto ctx = r.get<cs::Context>();
            const float radius = r.f();
            const auto edges = r.get<std::vector<gq::Edge>>();
            const auto chosen = cs::ledge::choose(c, p, ctx, radius, edges);
            if (chosen) ++R.coverage[0];
            w(chosen);
            break;
        }
        case 4: {
            const auto a = r.get<cs::ledge::Adjustment>();
            const float h = r.f();
            w(cs::ledge::lines(a, h));
            break;
        }
        case 5: {
            const auto a = r.get<cs::ledge::Adjustment>();
            auto c = r.get<rc::selection::Candidate>();
            a.apply(c);
            w(c);
            break;
        }
        default: {
            const std::vector<std::optional<gq::LineHit>> hits(r.u());
            result(w, [&] { cs::ledge::consume_lines(hits); });
            break;
        }
        }
    } else if (tag == "FT") {
        auto m = r.get<ob::air_feet::ManagerState>();
        const auto input = r.get<rc::feet::Input>();
        w(rc::feet::update(m, input));
        w(m);
    } else if (tag == "FI") {
        const auto src = r.get<ob::air_feet::Sources>();
        w(ob::air_feet::input(src));
        w(ob::ground_feet::feet_input(src));
    } else if (tag == "FA" || tag == "FG") {
        auto m = r.get<ob::air_feet::ManagerState>();
        fk::FootIkState ik;
        ik_read(r, ik);
        const auto src = r.get<ob::air_feet::Sources>();
        if (tag == "FA") ob::air_feet::update_air(m, ik, src);
        else ob::ground_feet::update(m, ob::ground_feet::feet_input(src), ik);
        w(m);
        ik_write(w, ik);
    } else if (tag == "FN") {
        auto t = r.get<fk::ExternalTarget>();
        rc::feet::set_normal(t, r.get<Vector>());
        w(t);
    } else if (tag == "FE") {
        auto m = r.get<ob::air_feet::ManagerState>();
        fk::FootIkState ik;
        ik_read(r, ik);
        const std::uint32_t prev = r.u(), cur = r.u();
        ob::air_feet::enter(m, ik, prev, cur);
        w(m);
        ik_write(w, ik);
        L.expect(w);
        w = Writer{};
        auto fields_in = r.get<ob::OffBoardFields>();
        ob::air_feet::publish(m, fields_in);
        w(fields_in);
    } else if (tag == "LD") {
        const std::uint32_t op = r.u();
        auto m = r.get<ld::Manager>();
        switch (op) {
        case 0: m.reset(); break;
        case 1: m.correct_trajectory(r.get<Vector>()); break;
        case 2: w(m.fill()); break;
        case 3:
        case 4: {
            const auto settings = r.get<ld::Settings>();
            const auto p = r.get<ld::Input>();
            if (op == 3) {
                const auto position = r.get<Vector>();
                const auto velocity = r.get<Vector>();
                const float max = r.f();
                w(m.assist(ld::AssistInput{p, position, velocity, max}, settings));
            } else {
                w(m.update(p, settings));
            }
            break;
        }
        case 5: {
            const auto p = r.get<ld::Input>();
            const float time = r.f();
            const auto root = r.get<Frame>();
            const auto com = r.get<Vector>();
            const auto mapped = r.get<Vector>();
            w(m.calculate_accurate_ik_offset(ld::IkInput{p, time, root, com, mapped}));
            break;
        }
        case 6: m.query_submitted(); break;
        default: {
            const auto hit = r.get<std::optional<tj::QueryResult>>();
            const auto input = r.get<ld::SyncInput>();
            const bool fail = r.u() != 0u;
            const auto replacement = r.get<Vector>();
            bool called = false;
            Writer res;
            result(res, [&] {
                m.sync(hit, input, [&](const ld::Manager&) {
                    called = true;
                    if (fail) throw std::runtime_error("hippy provider failed");
                    return replacement;
                });
            });
            w(called);
            for (std::size_t k = 0; k < res.w.size(); ++k) w.word(res.w[k], res.real[k]);
            break;
        }
        }
        w(m);
    } else if (tag == "HJ") {
        w(ob::hippy_jump::calculate(r.get<ob::hippy_jump::Input>()));
    } else if (tag == "LS") {
        const std::uint32_t op = r.u();
        auto s = r.get<ls::State>();
        switch (op) {
        case 0: {
            auto m = r.get<ld::Manager>();
            s.enter(m, r.get<ls::Entry>());
            w(m);
            break;
        }
        case 1: {
            const auto bf = r.get<Vector>();
            const auto af = r.get<Vector>();
            const float t = r.f(), vy = r.f(), spin = r.f();
            s.align(st.runtime.settings, bf, af, t, vy, spin);
            break;
        }
        case 2: s.advance_spin(r.get<ld::UpdateOutput>()); break;
        case 3: {
            const float a = r.f(), b = r.f(), c = r.f();
            const auto toe = r.get<std::array<float, 2>>();
            const std::uint32_t wheels = r.u();
            w(ls::State::accurate_time(a, b, c, toe, wheels));
            break;
        }
        case 4: s.finish(st.runtime.settings, r.f()); break;
        default:
            w(s.landing_half_turns());
            w(s.requests_board_flip());
            break;
        }
        w(s);
    } else if (tag == "SK") {
        const std::uint32_t op = r.u();
        switch (op) {
        case 0: {
            RootFrames roots;
            roots_read(r, roots);
            const auto frame = r.get<Frame>();
            const auto position = r.get<Vector>();
            const auto local = r.get<Vector>();
            const auto mapped = r.get<Frame>();
            const std::uint32_t f2476 = r.u();
            std::uint32_t f2468 = r.u();
            w(ob::skeleton_biped_air::prepare(roots, frame, position, local, mapped, f2476, f2468));
            roots_write(w, roots);
            w(f2468);
            break;
        }
        case 1: {
            const auto old = r.get<Frame>();
            const auto com = r.get<Vector>();
            const std::uint32_t flags = r.u();
            const float ground = r.f();
            ob::skeleton_landing_on_board::Settings settings;
            settings.root_y_offset = r.f();
            settings.capsule_radius = r.f();
            settings.capsule_length = r.f();
            w(ob::skeleton_landing_on_board::skate_root(old, com, flags, ground, settings));
            break;
        }
        case 2: {
            RootFrames roots;
            roots_read(r, roots);
            const auto com = r.get<Vector>();
            const auto local = r.get<Vector>();
            const float spin = r.f();
            const auto revert = r.get<std::optional<std::uint32_t>>();
            const bool reversed = r.u() != 0u;
            ob::skeleton_landing_on_board::update_root(roots, com, local, spin, revert, reversed);
            roots_write(w, roots);
            break;
        }
        default: {
            const auto w2a = r.get<Frame>();
            const auto actual = r.get<Frame>();
            const auto mapped = r.get<Frame>();
            const auto ik = r.get<Vector>();
            const float vy = r.f();
            const std::uint32_t flags = r.u();
            const float time = r.f();
            PointGraph<8> blend;
            r(blend.x);
            r(blend.y);
            w(ob::skeleton_landing_on_board::pose_adjustment(w2a, actual, mapped, ik, vy, flags, time, blend));
            break;
        }
        }
    } else if (tag == "GA") {
        ob::ground_entry::State ground;
        r(ground.flags_144_to_150);
        const auto res = r.get<std::optional<ob::controller::GroundResult>>();
        ob::ContactPrefix contact;
        r(contact.flags_176);
        auto c = new_controller();
        ctl_in(r, c);
        const auto input = r.get<ob::ground_air::LaunchInput>();
        result(w, [&] { return ob::ground_air::prepare_air(ground, res, contact, c, st.turn, st.launch, input); });
        w(ground.flags_144_to_150);
    } else if (tag == "PB") {
        const auto s = r.get<rc::State>();
        auto f = r.get<ob::OffBoardFields>();
        bg::publish(s.output(), f);
        w(f);
    } else {
        throw std::runtime_error("unknown unit tag " + tag);
    }
    L.expect(w);
}

// ---------------------------------------------------------------- owner sequences
void sequence_record(Replay& R, const std::string& tag, Line& L) {
    Reader& r = L.r;
    const Stock& st = *R.stock;
    Seq& s = R.seq;
    Writer w;
    if (tag == "QS") {
        const std::uint32_t world = r.u();
        s = Seq{};
        s.active = R.worlds.count(world) != 0;
        s.world = s.active ? R.worlds.at(world).get() : nullptr;
        if (s.active) s.scene.emplace(*s.world);
        s.selector.emplace(st.selector);
        s.air.checks = st.checks;
        s.landing.settings = st.landing;
        s.runtime.settings = st.runtime.settings;
        s.runtime.root_settings = st.runtime.root_settings;
        s.controller = new_controller();
        ctl_in(r, *s.controller);
        r(s.feet);
        roots_read(r, s.roots);
    } else if (tag == "QR") {
        s.requests = wo::Requests{};
    } else if (tag == "QL") {
        r(s.ground.flags_144_to_150);
        const auto res = r.get<ob::controller::GroundResult>();
        ob::ContactPrefix contact;
        r(contact.flags_176);
        const auto input = r.get<ob::ground_air::LaunchInput>();
        const auto gravity = r.get<Vector3>();
        const auto context = r.get<cs::Context>();
        result(w, [&] {
            auto packet = ob::ground_air::prepare_air(s.ground, res, contact, *s.controller, st.turn, st.launch, input);
            if (packet) ob::ground_air::submit_air(*s.selector, *s.world, *packet, gravity, context);
            return packet;
        });
        w(s.ground.flags_144_to_150);
        dump_selector(w, *s.selector);
    } else if (tag == "QC") {
        const auto context = r.get<cs::Context>();
        result(w, [&] { bg::consume_selector(*s.selector, *s.world, context); });
        dump_selector(w, *s.selector);
    } else if (tag == "QE") {
        const auto src = r.get<bg::EnterSources>();
        result(w, [&] { bg::enter(s.air, s.landing, s.feet, s.ik, *s.selector, *s.world, *s.controller, st.turn, st.launch, src); });
        dump_air(w, s);
    } else if (tag == "QU") {
        const auto src = r.get<bg::UpdateSources>();
        result(w, [&] {
            s.skeleton = bg::update_begin(s.air, *s.selector, s.feet, s.ik, *s.world, *s.controller, st.turn, st.launch, s.requests, src);
            return s.skeleton;
        });
        dump_update(w, s);
        if (s.air.state.result.valid_404) ++R.coverage[1];
        if (s.selector->core.ledge_selected_8496) ++R.coverage[2];
    } else if (tag == "QK") {
        const auto pose0 = r.get<Frame>();
        const auto local = r.get<Vector>();
        const auto drive0 = r.get<Frame>();
        const std::uint32_t f2476 = r.u();
        std::uint32_t f2468 = r.u();
        const auto placement = bg::skeleton_air_prepare(s.roots, s.skeleton, pose0, local, drive0, f2476, f2468);
        w(placement.skate_root);
        w(placement.target);
        roots_write(w, s.roots);
        w(f2468);
    } else if (tag == "QF") {
        const auto landing = r.get<ob::landing_deck_game::Sources>();
        const float cadence_end = r.f();
        const float timer = r.f();
        result(w, [&] { bg::update_finish(s.air, *s.controller, s.landing, *s.scene, landing, cadence_end, timer); });
        dump_finish(w, s);
    } else if (tag == "QP") {
        const auto landing = r.get<ob::landing_deck_game::Sources>();
        const auto post = r.get<rc::post::PostInput>();
        const wo::Frame frame = frame_obs(r);
        const auto mode = r.get<wo::Mode>();
        const auto root_velocity = r.get<Vector>();
        result(w, [&] { bg::post(s.air, s.landing, landing, post, frame, mode, root_velocity, s.requests); });
        dump_post(w, s);
    } else if (tag == "QO" || tag == "DO") {
        auto f = r.get<ob::OffBoardFields>();
        ob::GroundFields ground;
        if (tag == "DO") r(ground);
        auto v48 = r.get<ob::RawVector>();
        std::uint8_t f3482 = static_cast<std::uint8_t>(r.u());
        if (tag == "QO") {
            bg::fill(s.air, s.feet, s.landing, f, v48, f3482);
        } else {
            result(w, [&] { lg::fill(s.runtime, s.landing, f, ground, v48, f3482); });
        }
        w(f);
        if (tag == "DO") w(ground);
        w(v48);
        w(f3482);
    } else if (tag == "QX") {
        bg::exit(s.air, *s.selector);
        dump_air(w, s);
    } else if (tag == "DE") {
        const auto src = r.get<lg::EnterSources>();
        w(lg::enter(s.runtime, s.landing.manager, s.ik, src));
        dump_landing(w, s);
    } else if (tag == "DA") {
        s.advance = r.get<lg::AdvanceSources>();
        result(w, [&] {
            s.landing_output = lg::advance_begin(s.runtime, s.landing, *s.scene, s.advance);
            return s.landing_output;
        });
        dump_landing(w, s);
        if (s.landing.manager.hippy_hurdling_260) ++R.coverage[3];
        if (s.landing.manager.blocked_258) ++R.coverage[4];
    } else if (tag == "DK") {
        const auto physical_com = r.get<Vector>();
        const auto local = r.get<Vector>();
        const std::uint32_t f2476 = r.u(), f2480 = r.u();
        const float ground_y = r.f();
        const auto revert = r.get<std::optional<std::uint32_t>>();
        const auto drive0 = r.get<Frame>();
        std::uint32_t f2468 = r.u();
        const auto placement = lg::skeleton_prepare(s.runtime, s.roots, s.landing_output.position, physical_com, local, f2476, f2480, ground_y, revert,
                                                    drive0, f2468);
        w(placement.skate_root);
        w(placement.target);
        roots_write(w, s.roots);
        w(f2468);
    } else if (tag == "DF") {
        const auto fin = r.get<lg::FinishSources>();
        result(w, [&] { return lg::advance_finish(s.runtime, s.landing, s.ik, s.landing_output, s.advance, fin); });
        dump_landing(w, s);
        if (s.runtime.state.near_deck) ++R.coverage[5];
    } else if (tag == "DP") {
        const auto landing = r.get<ob::landing_deck_game::Sources>();
        result(w, [&] { lg::post(s.runtime, s.landing, landing, s.requests); });
        dump_landing(w, s);
    } else if (tag == "DX") {
        lg::exit(s.landing);
        dump_landing(w, s);
    } else {
        throw std::runtime_error("unknown sequence tag " + tag);
    }
    L.expect(w);
}

bool is_sequence_tag(const std::string& tag) { return tag.size() == 2 && (tag[0] == 'Q' || tag[0] == 'D'); }

int test_deck_catch() {
    const ld::Settings settings{0.9f, 1.f};
    ld::AssistInput jump;
    jump.processed.up_544[1] = 1.f;
    jump.processed.board_up_80[1] = 1.f;
    jump.processed.wheel_contacts_2556 = 4;
    jump.processed.board_position_112[0] = 1.7f;
    jump.position[1] = 1.f;
    jump.velocity[1] = 4.2f;
    jump.maximum_velocity_change = 3.5f;

    ld::Manager manager;
    if (!manager.assist(jump, settings) || !manager.fill().can_land_316) {
        std::puts("FAIL: test setup must reproduce the old sideways catch");
        return 1;
    }
    jump.require_deck_intercept = true;
    if (manager.assist(jump, settings) || manager.fill().can_land_316) {
        std::puts("FAIL: a stationary jump must not chase a deck to its side");
        return 1;
    }
    jump.velocity[0] = 2.5f;
    jump.processed.board_velocity_400[0] = 0.5f;
    if (!manager.assist(jump, settings) || !manager.fill().can_land_316) {
        std::puts("FAIL: a jump aimed at a moving deck must still catch");
        return 1;
    }
    jump.processed.board_up_80[1] = 0.f;
    if (manager.assist(jump, settings) || manager.fill().can_land_316) {
        std::puts("FAIL: a tipped deck must clear an earlier catch");
        return 1;
    }
    std::puts("PASS: automatic board catch follows the jump's projected landing");
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--deck-catch") return test_deck_catch();
    const auto start = std::chrono::steady_clock::now();
    if (argc < 2) {
        std::puts("SKIP: no trace argument");
        return 0;
    }
    const std::filesystem::path trace = argv[1];
    if (!std::filesystem::exists(trace)) {
        std::printf("SKIP: %s absent\n", trace.string().c_str());
        return 0;
    }
    if (argc < 3 || !std::filesystem::exists(argv[2])) {
        std::puts("SKIP: db.big absent (every record needs the stock settings)");
        return 0;
    }
    Replay R;
    if (argc >= 4) R.university = argv[3];
    std::optional<skate3::anim::StockCollections> data;
    try {
        data.emplace(skate3::anim::StockCollections::load(argv[2]));
        R.stock = Stock::load(*data);
    } catch (const std::exception& e) {
        std::printf("FAIL: stock settings: %s\n", e.what());
        return 1;
    }
    std::ifstream in(trace);
    std::map<std::string, Totals> totals;
    std::map<std::string, std::size_t> skipped;
    std::string line, tag;
    Words words;
    std::size_t number = 0;
    bool ended = false;
    try {
        while (std::getline(in, line)) {
            ++number;
            if (line.empty() || line[0] == '#') continue;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!parse_line(line, tag, words)) throw std::runtime_error("malformed trace line " + std::to_string(number));
            if (tag == "END") {
                ended = true;
                continue;
            }
            Reader r{words};
            Line L{r, totals[tag], tag, number};
            if (tag == "W" || tag == "T" || tag == "M" || tag == "E") {
                world_record(R, tag, L);
            } else if (is_sequence_tag(tag)) {
                if (tag == "QS") {
                    sequence_record(R, tag, L);
                    if (!R.seq.active) {
                        ++skipped[tag];
                        continue;
                    }
                } else {
                    if (!R.seq.active) {
                        ++skipped[tag];
                        continue;
                    }
                    sequence_record(R, tag, L);
                }
            } else {
                unit_record(R, tag, L);
            }
            L.finish();
        }
    } catch (const std::exception& e) {
        std::printf("FAIL: line %zu (%s): %s\n", number, tag.c_str(), e.what());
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
    for (const auto& [name, n] : skipped) std::printf("%-3s skipped %zu (world absent)\n", name.c_str(), n);
    std::printf("coverage: ledge choices %zu, valid Air samples %zu, ledge-selected Air ticks %zu, hippy hurdling %zu, landing blocked %zu, "
                "near deck %zu\n",
                R.coverage[0], R.coverage[1], R.coverage[2], R.coverage[3], R.coverage[4], R.coverage[5]);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("total: records %zu words %zu mismatched words %zu (lines %zu); f32 words differing only in NaN sign/payload %zu; %.1f s\n",
                lines, total_words, bad_words, bad_lines, nan_words, seconds);
    if (!ended) {
        std::puts("FAIL: trace has no END record (truncated)");
        return 1;
    }
    if (lines == 0) {
        std::puts("FAIL: empty trace");
        return 1;
    }
    return bad_words == 0 ? 0 : 1;
}
