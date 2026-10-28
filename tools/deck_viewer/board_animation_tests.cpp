// board_animation.hpp vs the Rust reference (skate-core physics/board_animation.rs):
// replays research/private/board-animation-ref-stage/trace.txt (random targets,
// deck frames and curves; capture 82C04368, blend 82C041C0, target velocity
// 82C04270) and requires every word to match. Skips (exit 0) without the trace.
#include "board_animation.hpp"
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace ref = skate3::viewer::reference;
namespace {
std::uint32_t word(float v) { return std::bit_cast<std::uint32_t>(v); }
std::vector<std::uint32_t> read_hex(std::istringstream& in, std::size_t n) {
    std::vector<std::uint32_t> out(n);
    for (auto& w : out) { std::string s; in >> s; w = static_cast<std::uint32_t>(std::stoul(s, nullptr, 16)); }
    return out;
}
ref::Frame frame_of(const std::vector<std::uint32_t>& w) {
    ref::Frame f{};
    for (std::size_t c = 0; c < 4; ++c) for (std::size_t l = 0; l < 4; ++l) f[c][l] = std::bit_cast<float>(w[c * 4 + l]);
    return f;
}
ref::V4 v4_of(const std::vector<std::uint32_t>& w) {
    return {std::bit_cast<float>(w[0]), std::bit_cast<float>(w[1]), std::bit_cast<float>(w[2]), std::bit_cast<float>(w[3])};
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) { std::cerr << "usage: skate3_board_animation_tests TRACE\n"; return 2; }
    std::ifstream file(argv[1]);
    if (!file) { std::cout << "SKIP: no reference trace " << argv[1] << '\n'; return 0; }
    ref::BoardAnimationSettings settings;
    ref::BoardAnimation board;
    std::uint64_t words = 0, mismatches = 0, cases = 0, applies = 0;
    const auto check = [&](std::uint32_t expected, float actual, const std::string& what) {
        ++words;
        if (expected != word(actual)) {
            if (++mismatches <= 10) std::printf("MISMATCH %s: rust %08X cpp %08X\n", what.c_str(), expected, word(actual));
        }
    };
    std::string line;
    while (std::getline(file, line)) {
        std::istringstream in(line);
        std::string tag; in >> tag;
        if (tag == "C") {
            std::string id; in >> id;
            const auto w = read_hex(in, 32);
            for (std::size_t i = 0; i < 8; ++i) {
                settings.slow.x[i] = std::bit_cast<float>(w[i]); settings.slow.y[i] = std::bit_cast<float>(w[8 + i]);
                settings.fast.x[i] = std::bit_cast<float>(w[16 + i]); settings.fast.y[i] = std::bit_cast<float>(w[24 + i]);
            }
            board = ref::BoardAnimation{};
            ++cases;
        } else if (tag == "K") {
            const auto target = frame_of(read_hex(in, 16)), deck = frame_of(read_hex(in, 16));
            const auto expected = read_hex(in, 4);
            board.capture_physics_error(target, deck);
            for (std::size_t i = 0; i < 4; ++i) check(expected[i], board.rotation_error[i], "capture lane " + std::to_string(i));
        } else if (tag == "A") {
            const auto target = frame_of(read_hex(in, 16));
            int fast = 0; in >> fast;
            const auto result = read_hex(in, 16), error = read_hex(in, 4);
            int blending = 0; in >> blending;
            const auto actual = board.apply(target, fast != 0, settings);
            for (std::size_t i = 0; i < 16; ++i) check(result[i], actual[i / 4][i % 4], "apply word " + std::to_string(i));
            for (std::size_t i = 0; i < 4; ++i) check(error[i], board.rotation_error[i], "error lane " + std::to_string(i));
            ++words;
            if ((blending != 0) != board.blending && ++mismatches <= 10) std::printf("MISMATCH blending flag\n");
            ++applies;
        } else if (tag == "V") {
            const auto p = v4_of(read_hex(in, 4)), q = v4_of(read_hex(in, 4));
            const auto expected = read_hex(in, 4);
            const auto v = ref::target_velocity(p, q, std::bit_cast<float>(0x3C888889u));
            for (std::size_t i = 0; i < 4; ++i) check(expected[i], v[i], "velocity lane " + std::to_string(i));
        }
    }
    std::printf("board_animation vs Rust: %llu cases, %llu blend steps, %llu words, %llu mismatches\n",
                static_cast<unsigned long long>(cases), static_cast<unsigned long long>(applies),
                static_cast<unsigned long long>(words), static_cast<unsigned long long>(mismatches));
    return mismatches == 0 && cases > 0 ? 0 : 1;
}
