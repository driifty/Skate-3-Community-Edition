// state_selector.hpp (TU3 82D8ADE8) checks.
//   skate3_state_selector_tests                       the skate-core selector tests
//       (player/selector/tests.rs, selector/tests/offboard.rs, state.rs tests)
//   skate3_state_selector_tests --vs-rust TRACE       replay of the private Rust
//       StateSelector trace (research/private/state-selector-ref-stage); every
//       result, counter and flag must match. Exit 0 (SKIP) when TRACE is absent.
//   skate3_state_selector_tests --stock DB_BIG LISTING the stock thresholds read
//       through StockCollections against the reference collections listing.
#include "state_selector.hpp"
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace skate3::viewer::reference;
using State = PhysicalStateId;

namespace {

unsigned checks{};
void require(bool ok, const std::string& what) {
    ++checks;
    if (!ok) throw std::runtime_error(what);
}
std::string name(State s) { return std::to_string(state_value(s)); }
void expect(State actual, State expected, const std::string& what) {
    require(actual == expected, what + ": got " + name(actual) + ", expected " + name(expected));
}

// ---- player/selector/tests.rs ----
TwoStageThresholds unit_thresholds() { return {1.f, 1.f, 1.f}; }
StateSelectionInput input(std::uint32_t category) {
    StateSelectionInput in;
    in.processed.grind_type_1248 = 6;
    in.processed.category_2512 = category;
    in.skeleton = {1u, 0.f, 1.f};
    in.skitching_off_ground = unit_thresholds();
    in.normal_off_ground = unit_thresholds();
    return in;
}

void selector_tests() {
    { // teleport_request_has_priority_and_fallthrough_sets_the_native_request_byte
        StateSelector s;
        auto frame = input(100);
        frame.processed.flags_2472 = 0x40000u;
        expect(s.calculate(State::PhysicsGround, frame), State::Teleporting, "teleport request");
        frame.processed.flags_2472 = 0;
        frame.processed.category_2512 = 200;
        s.air_frames = 300;
        expect(s.calculate(State::PhysicsAir, frame), State::PhysicsAir, "air frame overflow keeps state");
        require(s.request_teleport, "air frame overflow sets request_teleport");
    }
    { // all_six_grind_types_use_the_exact_native_state_mapping
        const State expected[] = {State::GrindFiftyFifty, State::GrindBoardslide, State::GrindTipslide,
                                  State::GrindFiveO,      State::GrindBackslash,  State::GrindDarkslide};
        for (std::uint32_t type = 0; type < 6; ++type) {
            StateSelector s;
            auto frame = input(100);
            frame.processed.grind_candidate_1488 = true;
            frame.processed.grind_type_1248 = type;
            expect(s.calculate(State::PhysicsGround, frame), expected[type], "grind type " + std::to_string(type));
        }
    }
    { // nonspecific_uses_exact_two_three_and_collision_counter_thresholds
        StateSelector free;
        const auto frame = input(700);
        expect(free.calculate(State::Nonspecific, frame), State::Nonspecific, "collision-free 1");
        expect(free.calculate(State::Nonspecific, frame), State::Nonspecific, "collision-free 2");
        expect(free.calculate(State::Nonspecific, frame), State::PhysicsAir, "collision-free 3");

        StateSelector two_wheels;
        auto wheels = input(700);
        wheels.skateboard_contact_count_869 = 2;
        for (int i = 0; i < 2; ++i) expect(two_wheels.calculate(State::Nonspecific, wheels), State::Nonspecific, "two wheels hold");
        expect(two_wheels.calculate(State::Nonspecific, wheels), State::PhysicsGround, "two wheels exit");

        StateSelector collision;
        auto colliding = input(700);
        colliding.processed.flags_2468 = 0x10000u;
        for (int i = 0; i < 60; ++i) expect(collision.calculate(State::Nonspecific, colliding), State::Nonspecific, "collision hold");
        expect(collision.calculate(State::Nonspecific, colliding), State::PhysicsGround, "collision exit after 61");
    }
    { // nonspecific_short_collision_threshold_comes_from_flags_2484_bit_21
        StateSelector s;
        auto frame = input(700);
        frame.processed.flags_2468 = 0x10000u;
        frame.processed.flags_2484 = 0x200000u;
        for (int i = 0; i < 30; ++i) expect(s.calculate(State::Nonspecific, frame), State::Nonspecific, "short collision hold");
        expect(s.calculate(State::Nonspecific, frame), State::PhysicsGround, "short collision exit after 31");
    }
    { // ground_to_landing_on_deck_takes_the_native_noop_call_branch
        StateSelector s;
        auto frame = input(100);
        frame.processed.flags_2480 = 0x1000u;
        expect(s.calculate(State::PhysicsGround, frame), State::LandingOnDeck, "hippy jump without both feet on deck");
    }
    { // revert_normal_exit_sets_the_recovered_state_changer_byte
        StateSelector s;
        expect(s.calculate(State::RevertGround, input(100)), State::PhysicsGround, "revert normal exit");
        require(s.revert_exited_normally, "revert normal exit sets revert_exited_normally");
    }
    { // known_air_transition_order_matches_the_tu3_tree
        StateSelector s;
        auto frame = input(200);
        frame.processed.flags_2480 = 0x2000000u;
        expect(s.calculate(State::KnownAir, frame), State::FootPlant, "known air footplant");
        frame.processed.flags_2480 = 0;
        frame.processed.flags_2476 = 0x80u;
        frame.processed.trajectory_collision_time_2772 = 0.04f;
        expect(s.calculate(State::KnownAir, frame), State::WipeoutGround, "known air dismount before landing");
    }
    { // physics_air_collision_resolves_before_the_grind_candidate_path
        StateSelector s;
        s.post_grind_jump_counter = 11;
        auto frame = input(200);
        frame.processed.state_timer_2664 = 0.1f;
        frame.processed.flags_2468 = 0x10000u;
        frame.processed.grind_candidate_1488 = true;
        frame.processed.grind_type_1248 = 0;
        expect(s.calculate(State::PhysicsAir, frame), State::PhysicsGround, "air collision before grind");
    }
    { // skitch_exit_countdown_is_loaded_to_ten_then_saturates
        StateSelector s;
        auto frame = input(100);
        frame.processed.flags_2476 = 0x200000u;
        expect(s.calculate(State::Skitching, frame), State::Skitching, "skitching holds");
        require(s.skitch_exit_countdown == 10, "skitch countdown loaded to 10");
        frame.processed.flags_2476 = 0;
        (void)s.calculate(State::PhysicsGround, frame);
        require(s.skitch_exit_countdown == 9, "skitch countdown decrements");
    }
    { // check_for_grind_rejects_both_native_flags
        for (const std::uint32_t rejected : {0x20000u, 0x4000000u}) {
            StateSelector s;
            auto frame = input(100);
            frame.processed.grind_candidate_1488 = true;
            frame.processed.grind_type_1248 = 0;
            frame.processed.flags_2480 = rejected;
            expect(s.calculate(State::PhysicsGround, frame), State::PhysicsGround, "grind rejected");
        }
    }
    { // skeleton_animation_predicate_uses_mode_and_sign_cleared_lane
        require(is_skateboard_animated({2u, 0.f, 100.f}), "mode 2 is animated");
        require(is_skateboard_animated({0u, -2.f, 1.f}), "sign-cleared lane above threshold");
        require(!is_skateboard_animated({1u, -2.f, 1.f}), "mode 1 is physical");
        require(is_skateboard_animated({0u, std::numeric_limits<float>::quiet_NaN(), 1.f}), "NaN lane is not <= threshold");
    }
}

// ---- player/selector/tests/offboard.rs ----
StateSelectionInput offboard(std::uint32_t flags_2484, std::uint32_t flags_2476, std::uint32_t flags_2480) {
    StateSelectionInput in;
    in.processed.flags_2476 = flags_2476;
    in.processed.flags_2480 = flags_2480;
    in.processed.flags_2484 = flags_2484;
    in.processed.category_2512 = 500;
    in.processed.trajectory_collision_time_2772 = 1.f;
    in.skeleton = {0u, 0.f, 1.f};
    in.normal_off_ground = unit_thresholds();
    in.skitching_off_ground = unit_thresholds();
    return in;
}

void offboard_tests() {
    // biped_air_uses_published_air_flag_not_board_on_ground_animation_flag
    for (const std::uint32_t board_on_ground : {0u, 1u}) {
        StateSelector s;
        expect(s.calculate(State::BipedAir, offboard(0x10000u | board_on_ground, 0x80u, 0)), State::BipedAir, "biped air holds");
        expect(s.calculate(State::BipedAir, offboard(board_on_ground, 0x80u, 0)), State::BipedGround, "biped air lands");
    }
    { // air_to_ground_does_not_oscillate_while_published_air_flag_remains_set
        StateSelector s;
        const auto airborne = offboard(0x10000u, 0x8000u, 0);
        State state = State::BipedGround;
        for (int i = 0; i < 60; ++i) {
            state = s.calculate(state, airborne);
            expect(state, State::BipedAir, "no oscillation");
        }
        expect(s.calculate(state, offboard(0, 0x8000u, 0)), State::BipedGround, "lands when air flag clears");
    }
    { // actual_mount_and_land_on_board_requests_keep_their_native_precedence
        StateSelector s;
        expect(s.calculate(State::BipedAir, offboard(0x10000u, 0, 0)), State::PhysicsAir, "mount request");
        expect(s.calculate(State::BipedAir, offboard(0x10000u, 0x80u, 0x10u)), State::LandingOnDeck, "land on board request");
    }
    // airborne_dismount_reads_high_byte_gate_in_both_onboard_air_states
    for (const State current : {State::PhysicsAir, State::KnownAir}) {
        StateSelector s;
        for (const std::uint32_t board_on_ground : {0u, 1u}) {
            expect(s.calculate(current, offboard(board_on_ground, 0x80u, 0)), State::BipedAir, "dismount allowed");
            require(s.calculate(current, offboard(0x01000000u | board_on_ground, 0x80u, 0)) != State::BipedAir, "dismount blocked");
        }
    }
}

// ---- player/state.rs tests ----
void state_tests() {
    for (const State s : kPhysicalStates) {
        require(physical_state(state_value(s)) == s, "state round trip " + name(s));
        require(state_category(s) == state_value(s) / 100u * 100u, "state category " + name(s));
        require(is_grind_state(s) == (state_value(s) >= 400u && state_value(s) <= 405u), "grind range " + name(s));
    }
    require(!physical_state(0u) && !physical_state(203u), "unknown state ids are rejected");
}

// ---- Rust trace replay ----
std::vector<std::uint32_t> words_of(std::string_view line, std::size_t count, std::size_t line_number) {
    std::vector<std::uint32_t> out;
    std::size_t at = line.find(' ');
    while (at != std::string_view::npos && at < line.size()) {
        const std::size_t start = at + 1;
        std::size_t end = line.find(' ', start);
        if (end == std::string_view::npos) end = line.size();
        std::uint32_t w{};
        const auto parsed = std::from_chars(line.data() + start, line.data() + end, w, 16);
        if (parsed.ec != std::errc{} || parsed.ptr != line.data() + end)
            throw std::runtime_error("trace line " + std::to_string(line_number) + ": bad hex word");
        out.push_back(w);
        at = end;
    }
    if (out.size() != count)
        throw std::runtime_error("trace line " + std::to_string(line_number) + ": " + std::to_string(out.size()) + " words, expected " +
                                 std::to_string(count));
    return out;
}
float f32(std::uint32_t w) { return std::bit_cast<float>(w); }
std::uint32_t u32(float f) { return std::bit_cast<std::uint32_t>(f); }
State state_word(std::uint32_t w, std::size_t line_number) {
    const auto s = physical_state(w);
    if (!s) throw std::runtime_error("trace line " + std::to_string(line_number) + ": unknown state " + std::to_string(w));
    return *s;
}
StateSelector decode_selector(const std::uint32_t* w, std::size_t line_number) {
    StateSelector s;
    if (w[0] != 0u) s.current_state = state_word(w[0], line_number);
    std::int32_t* counters[] = {&s.nonspecific_collision_free_frames, &s.nonspecific_collision_frames, &s.something_colliding_frames,
                                &s.two_wheel_counter, &s.three_wheel_counter, &s.post_grind_jump_counter, &s.air_frames,
                                &s.teleport_countdown, &s.skitch_exit_countdown};
    for (std::size_t i = 0; i < 9; ++i) *counters[i] = static_cast<std::int32_t>(w[1 + i]);
    s.revert_exited_normally = w[10] != 0u;
    s.request_teleport = w[11] != 0u;
    return s;
}
std::array<std::uint32_t, 12> encode_selector(const StateSelector& s) {
    return {s.current_state ? state_value(*s.current_state) : 0u, static_cast<std::uint32_t>(s.nonspecific_collision_free_frames),
            static_cast<std::uint32_t>(s.nonspecific_collision_frames), static_cast<std::uint32_t>(s.something_colliding_frames),
            static_cast<std::uint32_t>(s.two_wheel_counter), static_cast<std::uint32_t>(s.three_wheel_counter),
            static_cast<std::uint32_t>(s.post_grind_jump_counter), static_cast<std::uint32_t>(s.air_frames),
            static_cast<std::uint32_t>(s.teleport_countdown), static_cast<std::uint32_t>(s.skitch_exit_countdown),
            s.revert_exited_normally ? 1u : 0u, s.request_teleport ? 1u : 0u};
}
StateSelectionInput decode_input(const std::vector<std::uint32_t>& w) {
    StateSelectionInput in;
    auto& p = in.processed;
    p.grind_type_1248 = w[0];
    p.grind_candidate_1488 = w[1] != 0u;
    p.field_1776 = static_cast<std::int32_t>(w[2]);
    p.flags_2468 = w[3];
    p.flags_2472 = w[4];
    p.flags_2476 = w[5];
    p.flags_2480 = w[6];
    p.flags_2484 = w[7];
    p.flags_2488 = w[8];
    p.category_2512 = w[9];
    p.wheel_contact_count_2556 = static_cast<std::int32_t>(w[10]);
    p.field_2572 = w[11];
    p.state_timer_2664 = f32(w[12]);
    p.field_2732 = f32(w[13]);
    p.field_2744 = f32(w[14]);
    p.trajectory_collision_time_2772 = f32(w[15]);
    p.grind_investigation_flags_1516 = w[16];
    if (w[17] > 0xFFu) throw std::runtime_error("trace: contact count is not a byte");
    in.skateboard_contact_count_869 = static_cast<std::uint8_t>(w[17]);
    in.board_body = {f32(w[18]), f32(w[19])};
    in.skeleton = {w[20], f32(w[21]), f32(w[22])};
    in.skitching_off_ground = {f32(w[23]), f32(w[24]), f32(w[25])};
    in.normal_off_ground = {f32(w[26]), f32(w[27]), f32(w[28])};
    return in;
}
const char* const kSelectorFields[12] = {"current_state", "nonspecific_collision_free_frames", "nonspecific_collision_frames",
                                         "something_colliding_frames", "two_wheel_counter", "three_wheel_counter",
                                         "post_grind_jump_counter", "air_frames", "teleport_countdown", "skitch_exit_countdown",
                                         "revert_exited_normally", "request_teleport"};

int replay(const std::filesystem::path& path) {
    if (!std::filesystem::exists(path)) {
        std::printf("SKIP state_selector_vs_rust: %s is absent (private Rust trace, research/private/state-selector-ref-stage)\n",
                    path.string().c_str());
        return 0;
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot open " + path.string());
    StateSelector selector;
    StateSelectionInput in;
    bool have_input = false, ended = false;
    std::uint64_t hash = 0xcbf29ce484222325ull, ticks = 0, sequences = 0, inputs = 0, mismatches = 0;
    std::uint64_t expected_ticks = 0, expected_hash = 0;
    std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint64_t> transitions;
    std::string line;
    std::size_t line_number = 0;
    while (std::getline(file, line)) {
        ++line_number;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (line[0] == 'S' && line[1] == ' ') {
            const auto w = words_of(line, 12, line_number);
            selector = decode_selector(w.data(), line_number);
            ++sequences;
        } else if (line[0] == 'I' && line[1] == ' ') {
            in = decode_input(words_of(line, 29, line_number));
            have_input = true;
            ++inputs;
        } else if (line[0] == 'T' && line[1] == ' ') {
            if (!have_input) throw std::runtime_error("trace line " + std::to_string(line_number) + ": tick before input");
            const auto w = words_of(line, 14, line_number);
            const State current = state_word(w[0], line_number);
            const State result = selector.calculate(current, in);
            std::array<std::uint32_t, 13> actual{};
            actual[0] = state_value(result);
            const auto fields = encode_selector(selector);
            for (std::size_t i = 0; i < 12; ++i) actual[1 + i] = fields[i];
            for (const std::uint32_t word : actual)
                for (int b = 0; b < 4; ++b) {
                    hash ^= (word >> (8 * b)) & 0xFFu;
                    hash *= 0x00000100000001b3ull;
                }
            bool same = true;
            for (std::size_t i = 0; i < 13; ++i) same = same && actual[i] == w[1 + i];
            if (!same) {
                if (++mismatches <= 10) {
                    std::printf("MISMATCH line %zu tick %llu current %u:", line_number, static_cast<unsigned long long>(ticks),
                                state_value(current));
                    if (actual[0] != w[1]) std::printf(" result %u (rust %u)", actual[0], w[1]);
                    for (std::size_t i = 0; i < 12; ++i)
                        if (actual[1 + i] != w[2 + i]) std::printf(" %s %08x (rust %08x)", kSelectorFields[i], actual[1 + i], w[2 + i]);
                    std::printf("\n");
                }
                // Continue from the reference's selector so one divergence is reported once.
                selector = decode_selector(w.data() + 2, line_number);
            }
            ++transitions[{state_value(current), actual[0]}];
            ++ticks;
        } else if (line.rfind("END ", 0) == 0) {
            const auto field = [&](std::string_view key, int base) {
                const auto at = line.find(key);
                if (at == std::string::npos) throw std::runtime_error("trace END line lacks " + std::string(key));
                std::uint64_t v{};
                const char* first = line.data() + at + key.size();
                std::from_chars(first, line.data() + line.size(), v, base);
                return v;
            };
            expected_ticks = field("ticks=", 10);
            expected_hash = field("hash=0x", 16);
            ended = true;
        } else {
            throw std::runtime_error("trace line " + std::to_string(line_number) + ": unknown record");
        }
    }
    if (!ended) throw std::runtime_error("trace has no END line (truncated?)");
    std::printf("STATE_SELECTOR_VS_RUST ticks %llu (rust %llu) sequences %llu inputs %llu transitions %zu mismatches %llu hash 0x%016llx (rust 0x%016llx)\n",
                static_cast<unsigned long long>(ticks), static_cast<unsigned long long>(expected_ticks),
                static_cast<unsigned long long>(sequences), static_cast<unsigned long long>(inputs), transitions.size(),
                static_cast<unsigned long long>(mismatches), static_cast<unsigned long long>(hash),
                static_cast<unsigned long long>(expected_hash));
    return mismatches == 0 && ticks == expected_ticks && hash == expected_hash && ticks > 0 ? 0 : 1;
}

// ---- stock thresholds against the reference collections listing ----
int stock(const std::filesystem::path& db_big, const std::filesystem::path& listing) {
    const auto collections = skate3::anim::StockCollections::load(db_big);
    const auto settings = StateSelectorSettings::load(collections);
    std::map<std::string, std::uint32_t> reference;
    std::ifstream file(listing, std::ios::binary);
    if (!file) throw std::runtime_error("cannot open " + listing.string());
    std::string line;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::vector<std::string> columns;
        std::size_t start = 0;
        for (std::size_t tab = 0; (tab = line.find('\t', start)) != std::string::npos; start = tab + 1) columns.push_back(line.substr(start, tab - start));
        columns.push_back(line.substr(start));
        if (columns.size() < 7 || columns[1] != "default" || columns[4] != "EA::Reflection::Float") continue;
        std::uint32_t w{};
        if (std::from_chars(columns[6].data(), columns[6].data() + columns[6].size(), w, 16).ec == std::errc{})
            reference[columns[0] + "/" + columns[3]] = w;
    }
    const std::pair<const char*, float> fields[] = {
        {"physics_airstates/NaturalAirMaxDist", settings.normal_off_ground.field_856_primary},
        {"physics_airstates/NaturalAirMinDist", settings.normal_off_ground.field_856_secondary},
        {"physics_airstates/NaturalAirTime", settings.normal_off_ground.field_7692},
        {"physics_state_skitching/NaturalAirMaxDist", settings.skitching_off_ground.field_856_primary},
        {"physics_state_skitching/NaturalAirMinDist", settings.skitching_off_ground.field_856_secondary},
        {"physics_state_skitching/NaturalAirTime", settings.skitching_off_ground.field_7692},
        {"physics_animation/MaxDeckZAxisYForAnimatedDeck", settings.animated_board_threshold}};
    for (const auto& [key, value] : fields) {
        const auto it = reference.find(key);
        require(it != reference.end(), std::string("listing lacks ") + key);
        require(it->second == u32(value), std::string("stock ") + key + " differs from the reference listing");
        std::printf("  %s = %.9g (%08x)\n", key, static_cast<double>(value), u32(value));
    }
    std::printf("STATE_SELECTOR_STOCK PASS %u checks\n", checks);
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 3 && std::string_view(argv[1]) == "--vs-rust") return replay(argv[2]);
        if (argc == 4 && std::string_view(argv[1]) == "--stock") return stock(argv[2], argv[3]);
        if (argc != 1) throw std::runtime_error("usage: [--vs-rust TRACE | --stock DB_BIG LISTING]");
        state_tests();
        selector_tests();
        offboard_tests();
        std::printf("STATE_SELECTOR PASS %u checks (skate-core selector tests.rs, tests/offboard.rs, state.rs)\n", checks);
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "STATE_SELECTOR_FAIL %s\n", e.what());
        return 1;
    }
}
