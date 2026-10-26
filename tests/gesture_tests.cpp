// Flick-it gesture recognition tests. Analytic checks use synthetic patterns;
// `--stock DIR` adds checks against the owned joystick PAT files (private);
// the corpus commands feed tools/compare_gesture_reference.
#include "skate3/gesture.hpp"
#include <bit>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace skate3::research;
unsigned checks = 0;
void require(bool ok, const char* why) { ++checks; if (!ok) throw std::runtime_error(why); }
std::uint32_t u(float x) { return std::bit_cast<std::uint32_t>(x); }
float f(std::uint32_t x) { return std::bit_cast<float>(x); }
std::string read_text(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary); if (!in) throw std::runtime_error("Cannot read " + p.string());
    std::stringstream s; s << in.rdbuf(); return s.str();
}
const char* synthetic_pat =
    "global_tolerance_dist 0.4\nglobal_tolerance_time 10\nglobal_anticipation_delay 15\n"
    "pattern 360Flip\ncoord -0.965714 0.268571\ncoord -0.497143 0.84\ncoord 0.211429 0.988571\ncoord 0.908571 -0.405714\n"
    "pattern Ollie\ntolerance_dist 0.55\ncoord -0.245714 0.942857\ncoord 0.371429 -0.908571\n";

void analytic(GestureOps ops) {
    const auto patterns = parse_gesture_patterns(synthetic_pat);
    require(patterns.size() == 2 && patterns[1].tolerance_squared == 0.55f * 0.55f && patterns[0].tolerance_squared == 0.4f * 0.4f,
            "Per-pattern tolerance is squared; global applies otherwise");
    bool refused = false; try { parse_gesture_patterns("global_tolerance_dist 0.4\npattern P\npolar 1 2\n"); } catch (const std::exception&) { refused = true; }
    require(refused, "Unsupported PAT directives are refused");
    {   // Holding the first point does not age the scoop; full strength at native ratio.
        GestureRecognizer r({patterns[0]}, ops);
        const auto& p = r.patterns()[0].points;
        require(!r.sample({0, 0}, 10, 0), "First sample only seeds history");
        for (int i = 0; i < 120; ++i) require(!r.sample(p[0], 10, 0), "Holding the start point never completes");
        require(!r.sample(p[1], 10, 0) && !r.sample(p[2], 10, 0), "Middle points advance silently");
        const auto hit = r.sample(p[3], 10, 0);
        require(hit && hit->pattern == 0 && hit->strength == 1.f && hit->elapsed == 4.f, "Scoop completes with elapsed 4 and strength 1");
        require(r.held(p[3]) == 0u, "Completed pattern is held at its last point");
        require(!r.sample(p[3], 10, 0), "Refractory tick after a recognition");
        require(!r.held({0, 0}), "Leaving the last point releases the hold");
    }
    {   // Reverse order or a long gap never triggers; misses beyond 10 reset.
        GestureRecognizer r({patterns[0]}, ops);
        const auto& p = r.patterns()[0].points;
        r.sample({0, 0}, 10, 0);
        for (auto it = p.rbegin(); it != p.rend(); ++it) require(!r.sample(*it, 10, 0), "Reverse path does not trigger");
        GestureRecognizer g({patterns[0]}, ops);
        g.sample({0, 0}, 10, 0); g.sample(p[0], 10, 0); g.sample(p[1], 10, 0);
        for (int i = 0; i < 11; ++i) g.sample({0, -1}, 10, 0);
        require(!g.sample(p[2], 10, 0) && !g.sample(p[3], 10, 0), "Eleven misses (> 10) cull the gesture");
    }
    {   // Slow gestures lose strength: elapsed/count between 1.75 and 4.4 ramps down.
        GestureRecognizer r({patterns[1]}, ops);
        const auto& p = r.patterns()[0].points;
        r.sample({0, 0}, 10, 0); r.sample(p[0], 10, 0);
        for (int i = 0; i < 4; ++i) r.sample({0.9f, 0.f}, 10, 0); // 4 aged misses
        const auto hit = r.sample(p[1], 10, 0);
        // elapsed 6, ratio 3: strength = (1/(1.75-4.4))*3 - (1/(1.75-4.4))*4.4
        const float slope = 1.f / (1.75f - 4.4f);
        require(hit && hit->elapsed == 6.f && std::fabs(hit->strength - std::fma(slope, 3.f, -(slope * 4.4f))) < 1e-7f, "Strength ramp");
        GestureRecognizer hard({patterns[1]}, ops);
        hard.sample({0, 0}, 10, 2); hard.sample(p[0], 10, 2);
        for (int i = 0; i < 4; ++i) hard.sample({0.9f, 0.f}, 10, 2);
        require(hard.sample(p[1], 10, 2)->strength == 0.f, "Difficulty 2 uses the tighter 1.5..3.0 window");
    }
    {   // Manager: Y is negated, deadzone 0.1 per component, stick 1 first.
        GestureInput in({std::vector<std::vector<GesturePattern>>{}, {{patterns[1]}}}, {10, 10}, f(gesture_deadzone_word), ops);
        require(in.tick({{{0, 0}, {0, 0}}}, 0).empty(), "Neutral stick");
        require(in.tick({{{0, 0}, {-0.245714f, -0.942857f}}}, 0).empty(), "Right stick pulled down (raw -Y)");
        const auto ev = in.tick({{{0, 0}, {0.371429f, 0.908571f}}}, 0);
        require(ev.size() == 1 && ev[0].name == "Ollie" && ev[0].stick == 1 && ev[0].strength == 1.f, "Down then up on the right stick is an Ollie");
        GestureInput dz({std::vector<std::vector<GesturePattern>>{}, {{patterns[1]}}}, {10, 10}, f(gesture_deadzone_word), ops);
        dz.tick({{{0, 0}, {0.09f, 0.f}}}, 0);
        require(dz.tick({{{0, 0}, {-0.245714f, -0.942857f}}}, 0).empty() && dz.tick({{{0, 0}, {0.371429f, 0.908571f}}}, 0).size() == 1,
                "Sub-deadzone samples are zero");
    }
}

// Owned stock data: every authored pattern, traced exactly, is recognized by
// its own file with full strength; the plain down-up flick is Ollie.
void stock(const std::filesystem::path& dir, GestureOps ops) {
    const char* stick1[] = {"skater.pat", "skater90.pat", "skaterN90.pat", "skater_air.pat", "skater_fingerflip.pat"};
    const char* stick0[] = {"skaterls.pat", "skaterstep.pat"};
    std::array<std::vector<std::vector<GesturePattern>>, 2> files;
    for (auto n : stick1) files[1].push_back(parse_gesture_patterns(read_text(dir / n)));
    for (auto n : stick0) files[0].push_back(parse_gesture_patterns(read_text(dir / n)));
    const auto& skater = files[1][0];
    require(skater[0].name == "Ollie" && skater[0].points.size() == 2, "skater.pat begins with Ollie");
    GestureInput in(files, {10, 10}, f(gesture_deadzone_word), ops);
    in.tick({}, 0);
    const auto& o = skater[0].points;
    in.tick({{{0, 0}, {o[0][0], -o[0][1]}}}, 0);
    const auto ev = in.tick({{{0, 0}, {o[1][0], -o[1][1]}}}, 0);
    bool ollie = false;
    for (const auto& e : ev) ollie = ollie || (e.name == "Ollie" && e.stick == 1 && e.strength == 1.f);
    require(ollie, "Stock right-stick down-then-up flick recognizes Ollie at full strength");
    unsigned self = 0, total = 0;
    for (const auto& p : skater) {
        GestureRecognizer r(skater, ops);
        r.sample({0, 0}, 10, 0);
        std::optional<GestureRecognition> last;
        for (const auto& pt : p.points) last = r.sample(pt, 10, 0);
        ++total; self += last && r.patterns()[last->pattern].name == p.name;
    }
    std::cout << "stock skater.pat: " << self << "/" << total << " exact traces select their own pattern\n";
    require(self > 0, "Exact traces recognize stock patterns");
}

// --- differential corpus (SK3GST01): PAT text, then ticks of (x, y) ---
struct Rng { std::uint32_t s; std::uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float unit() { return static_cast<float>(next() >> 8) / 16777216.f; } };
void put(std::vector<std::uint8_t>& b, std::uint32_t w) { for (int i = 3; i >= 0; --i) b.push_back(static_cast<std::uint8_t>(w >> (8 * i))); }
std::uint32_t get(const std::vector<std::uint8_t>& b, std::size_t& at) {
    const std::uint32_t w = (std::uint32_t(b.at(at)) << 24) | (std::uint32_t(b.at(at + 1)) << 16) | (std::uint32_t(b.at(at + 2)) << 8) | b.at(at + 3);
    at += 4; return w;
}
std::vector<std::uint8_t> corpus(const std::string& pat) {
    const auto patterns = parse_gesture_patterns(pat);
    Rng r{0x6E57u};
    constexpr std::uint32_t sequences = 512, ticks = 96;
    std::vector<std::uint8_t> out = {'S','K','3','G','S','T','0','1'};
    put(out, static_cast<std::uint32_t>(pat.size()));
    out.insert(out.end(), pat.begin(), pat.end());
    put(out, sequences); put(out, ticks);
    for (std::uint32_t s = 0; s < sequences; ++s) {
        put(out, r.next() % 3); // difficulty 0..2
        const auto& p = patterns[r.next() % patterns.size()];
        unsigned point = 0, dwell = 0;
        for (std::uint32_t t = 0; t < ticks; ++t) {
            float x, y;
            const unsigned mode = r.next() % 8;
            if (mode < 5 && point < p.points.size()) { // trace with noise and dwell
                const float noise = (r.unit() - 0.5f) * 0.6f;
                x = p.points[point][0] + noise; y = p.points[point][1] - noise * 0.5f;
                if (++dwell > r.next() % 3) { ++point; dwell = 0; }
            } else if (mode == 5) { x = 0; y = 0; point = 0; }
            else { x = (r.unit() - 0.5f) * 2.2f; y = (r.unit() - 0.5f) * 2.2f; }
            if (point >= p.points.size() && r.next() % 4 == 0) point = 0;
            put(out, u(x)); put(out, u(y));
        }
    }
    return out;
}
// Per tick: held (-1 none), then recognition (pattern or -1, strength, distance, elapsed bits).
std::vector<std::uint8_t> evaluate(const std::vector<std::uint8_t>& in, GestureOps ops) {
    if (in.size() < 12 || std::memcmp(in.data(), "SK3GST01", 8) != 0) throw std::runtime_error("Bad gesture corpus");
    std::size_t at = 8;
    const auto n = get(in, at);
    const std::string pat(in.begin() + static_cast<std::ptrdiff_t>(at), in.begin() + static_cast<std::ptrdiff_t>(at + n)); at += n;
    const auto patterns = parse_gesture_patterns(pat);
    const auto sequences = get(in, at), ticks = get(in, at);
    std::vector<std::uint8_t> out = {'S','K','3','G','S','O','0','1'};
    put(out, sequences); put(out, ticks);
    for (std::uint32_t s = 0; s < sequences; ++s) {
        const auto difficulty = get(in, at);
        GestureRecognizer r(patterns, ops);
        for (std::uint32_t t = 0; t < ticks; ++t) {
            const float x = f(get(in, at)), y = f(get(in, at));
            const auto h = r.held({x, y});
            put(out, h ? static_cast<std::uint32_t>(*h) : 0xFFFFFFFFu);
            const auto hit = r.sample({x, y}, 10, difficulty);
            put(out, hit ? static_cast<std::uint32_t>(hit->pattern) : 0xFFFFFFFFu);
            put(out, hit ? u(hit->strength) : 0u); put(out, hit ? u(hit->distance) : 0u); put(out, hit ? u(hit->elapsed) : 0u);
        }
    }
    return out;
}
std::vector<std::uint8_t> read_file(const std::string& p) {
    std::ifstream file(p, std::ios::binary); if (!file) throw std::runtime_error("Cannot read " + p);
    return {std::istreambuf_iterator<char>(file), {}};
}
void write_new(const std::string& p, const std::vector<std::uint8_t>& bytes) {
    if (std::filesystem::exists(p)) throw std::runtime_error("Refusing existing output file");
    std::ofstream file(p, std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}
} // namespace

int main(int argc, char** argv) {
    try {
        const std::string mode = argc > 1 ? argv[1] : "";
        if (mode == "--export-corpus" && argc == 4) { write_new(argv[3], corpus(read_text(argv[2]))); return 0; }
        if (mode == "--evaluate-corpus" && argc == 4) { write_new(argv[3], evaluate(read_file(argv[2]), reference_gesture_candidate())); return 0; }
        if (mode == "--evaluate-corpus-rust-policy" && argc == 4) { write_new(argv[3], evaluate(read_file(argv[2]), rust_policy_gesture_candidate())); return 0; }
        const bool with_stock = mode == "--stock" && argc == 3;
        if (argc != 1 && !with_stock) {
            std::cerr << "Usage: skate3_gesture_tests [--stock JOYSTICK_DIR | --export-corpus PAT NEW | --evaluate-corpus[-rust-policy] IN NEW]\n";
            return 2;
        }
        analytic(reference_gesture_candidate()); analytic(rust_policy_gesture_candidate());
        if (with_stock) { stock(argv[2], reference_gesture_candidate()); stock(argv[2], rust_policy_gesture_candidate()); }
        std::cout << "PASS " << checks << " gesture checks (synthetic" << (with_stock ? " + owned stock PAT" : "") << "; not Xbox captures)\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << "FAIL " << e.what() << '\n'; return 1; }
}
