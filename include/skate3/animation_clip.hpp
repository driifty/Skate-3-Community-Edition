#pragma once
#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

// TU3 Andale clip clock and timed attributes (research/OLLIE_PATH.md):
//   AddTime 82D25A00 (elapsed mode), attribute status 82D264C0,
//   GetAttributes 82D25E30, name encoder 823C3C78.
// Clock object offsets: +24 fps, +32 time, +36 previous time, +40 loops,
// +48 looping byte, +49 phase-controlled byte, +52 speed.
// Hand ports reviewed against the listings; FPU singles on the host. Nothing
// here is hardware-verified Xbox arithmetic.
namespace skate3::research {

using AttributeName = std::array<std::uint32_t, 5>;
// 823C3C78: five base-38 words, 6 characters each, case-folded, up to 30 bytes.
AttributeName encode_attribute_name(std::string_view);

struct ClipClock {
    float frames{}, fps{}, base_speed{1}, speed{1};
    float length{}, time{}, previous_time{};
    std::uint32_t loops_since_evaluation{};
    bool looping{}, phase_controlled{};
    // Clip record words; length = (frames - 1) / ((1 * base_speed) * fps).
    static ClipClock from_clip(float frames, float fps, float base_speed, std::uint32_t flags);
};
struct AdvanceResult {
    bool crossed_end{};
    float overshoot{-1.f};             // +4, unchanged when the end is not crossed
    float remaining_before_wrap{-1.f}; // +8 = length - time before wrapping
};
// 82D25A00 elapsed mode. Phase-controlled clips (+49) use 825902C0, which is
// not ported: they are refused. A looping clip with length <= 0 never
// terminates natively; that is refused instead of hanging.
AdvanceResult add_time(ClipClock&, float delta_seconds);
// 82D264C0: 6 untimed; 17 no overlap with (previous, time]; 9 overlap but the
// current time is outside [begin, end]; 5 inside. fcmpu/ble polarity: an
// unordered begin/time comparison counts as overlapping.
std::uint8_t attribute_status(const ClipClock&, float begin, float end);

struct ClipAttribute {
    AttributeName name{};
    std::uint8_t kind{};          // 0 scalar, 1 four lanes, 3 six lanes (2 = curve, not ported)
    float begin{-1.f}, end{-1.f}; // normalized to length; -1 = untimed
    std::vector<std::uint32_t> payload;
};
struct AnimationAttribute {
    AttributeName name{};
    std::uint8_t kind{}, status{};
    std::array<std::uint32_t, 6> payload{};
    float begin_time{-1.f}, end_time{-1.f};
};
// 82D25E30: untimed attributes are always produced with status 4; timed ones
// only when (mask & 0x1C & status) and (mask & 3 & status) are both non-zero.
std::vector<AnimationAttribute> clip_attributes(const ClipClock&, const std::vector<ClipAttribute>&, std::uint32_t mask);
}
