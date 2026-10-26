#pragma once
#include "skate3/physics_probe.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// TU3 candidate flick-it gesture recognition (research/GESTURES.md):
//   82696B18 PAT loader, 82697168 per-sample entry, 826974A8 node tick,
//   826972B8 best-node selection and strength, 826962D8 per-stick manager,
//   82696030 stick order (stick 1 first, Y negated), 82695A68 file binding.
// Node fields mirror the native 32-byte node word (active, complete, 4-bit
// cursor walking a reversed point ring, 10-bit elapsed, 6-bit misses, 4-bit
// point count). Nothing here is hardware-verified Xbox arithmetic.
namespace skate3::research {

struct GesturePattern {
    std::string name;
    std::vector<std::array<float, 2>> points; // PAT authoring order
    float tolerance_squared{};
};
// 82696B18 directives: global_tolerance_dist (squared), pattern, tolerance_dist
// (squared), coord. global_tolerance_time/speed, global_anticipation_delay and
// tolerance_time are parsed but not stored, as natively. Any other directive
// (polar/modified forms) is refused rather than approximated.
std::vector<GesturePattern> parse_gesture_patterns(std::string_view pat_text);

// Distances use VMX lanes (vsubfp, vmulfp, vaddfp); scoring and strength use
// FPU singles (fsubs/fmuls/fdivs/fmadds, fsel, fcmpu).
struct GestureOps {
    Binary32Ops vector;
    Binary32Ops scalar;
    float (*scalar_divide)(float, float);
};
GestureOps reference_gesture_candidate();
// DIAGNOSTIC ONLY: host arithmetic like the unchanged Rust reference.
GestureOps rust_policy_gesture_candidate();

struct GestureRecognition {
    std::size_t pattern{};
    float strength{}, distance{}, elapsed{};
};

class GestureRecognizer {
public:
    explicit GestureRecognizer(std::vector<GesturePattern>, GestureOps);
    const std::vector<GesturePattern>& patterns() const { return patterns_; }
    // 826962D8 held check: clears the held pattern once the sample leaves the
    // final authored point's tolerance ((x^2+y^2) - tol > 0, vector then fcmpu).
    std::optional<std::size_t> held(std::array<float, 2> sample);
    // One already-deadzoned sample. `maximum_misses` is recognizer config byte
    // +33 (retail left/right_stick: 10); `difficulty` selects the thresholds.
    std::optional<GestureRecognition> sample(std::array<float, 2>, std::uint8_t maximum_misses, std::uint32_t difficulty);

private:
    struct Node {
        bool active{}, complete{};
        unsigned cursor{};   // 4-bit ring index of the next point (ring[0] = last authored)
        unsigned elapsed{};  // 10 bits
        unsigned misses{};   // 6 bits
        float distance{};
    };
    std::array<float, 2> ring_point(std::size_t pattern, unsigned index) const;
    float distance_squared(std::array<float, 2> point, std::array<float, 2> sample) const;
    void tick(std::size_t index, std::array<float, 2> sample, std::uint8_t maximum_misses);
    std::vector<GesturePattern> patterns_;
    std::vector<Node> nodes_;
    GestureOps ops_;
    std::size_t history_{};
    bool refractory_{};
    std::optional<std::size_t> held_;
};

// 82696030/826962D8: both sticks per gameplay tick, stick 1 (right) first.
// Raw stick axes are in XInput orientation (+Y up); Y is negated and each
// component below `deadzone` (CRT 830B8DD0, splat .rdata 820641A8 = 0.1) is
// zeroed before recognition. Stick 1 = right is INFERRED from the bindings.
struct GestureEvent {
    unsigned stick{};
    std::string name;
    float strength{};
};
struct GestureStick {
    std::vector<GestureRecognizer> recognizers; // 82695A68 insertion order
    std::uint8_t maximum_misses{};
};
class GestureInput {
public:
    // Files in 82695A68 order: stick 1 skater, skater90, skaterN90, skater_air,
    // skater_fingerflip; stick 0 skaterls, skaterstep. All inputs explicit.
    GestureInput(std::array<std::vector<std::vector<GesturePattern>>, 2> files, std::array<std::uint8_t, 2> maximum_misses,
                 float deadzone, GestureOps);
    std::vector<GestureEvent> tick(std::array<std::array<float, 2>, 2> raw_axes, std::uint32_t difficulty);
    const GestureStick& stick(unsigned i) const { return sticks_[i]; }

private:
    std::array<GestureStick, 2> sticks_;
    float deadzone_;
    GestureOps ops_;
};
inline constexpr std::uint32_t gesture_deadzone_word = 0x3DCCCCCD; // 820641A8 via CRT 82F75F60
// DATA, not code: Attribulator recognizer left_stick/right_stick layout byte
// +0x21 (read as config byte +33 at 826975E0) in the retail db.big = 10.
inline constexpr std::uint8_t retail_recognizer_maximum_misses = 10;
}
