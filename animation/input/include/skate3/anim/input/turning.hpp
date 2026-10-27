#pragma once
// Steering conditioner, SetTurning remap and SetTurning node operation.
// Port of skate-core input/{turn_conditioner,turn_remap,set_turning}.rs.
// Provenance: RECOVERED per reference; settings come from the caller's
// decoded native layouts (no defaults supplied here).
#include "skate3/anim/input/native_math.hpp"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>

namespace skate3::anim::input {

// ---- turn_conditioner.rs: complete steering conditioner 82DEFF38 ----------
namespace turn_conditioner {
struct Settings {
    // Layout 688/704/720, conditioner 216/180/144.
    std::array<std::array<float, 4>, 3> filter_coefficients{};
    PointGraph<8> input_curve, quickness_curve, speed_curve;
    PointGraph<4> smoothing_curve;
    // Layout 768, 868, 872, 896, 900, 904, 908, 912, 924, 928, 932, 936, 940.
    std::array<float, 13> parameters{};
};
struct State {
    std::array<float, 8> history{};              // conditioner 112..140
    std::array<std::array<float, 9>, 3> filters{}; // 216, 180, 144
    // Steering-history portion of reset 82DEFAA0; cached coefficients survive.
    void reset_history();
};
struct Input {
    float body_160{}, body_176{}, bundle_36_field_160{}, bundle_32_field_264{};
    std::uint8_t animation_152{}, animation_156{};
};
// PhysOut_Animation 32/36/40/44/48/52/56/60 in native memory order.
using Output = std::array<float, 8>;
Output update(State& state, const Input& input, const Settings& settings);
} // namespace turn_conditioner

// ---- turn_remap.rs: complete SetTurning vector remap 82BB4248 -------------
struct TurnRemap {
    PointGraph<16> magnitude;
    PointGraph<16> angle;
    float angle_offset{};
    std::array<float, 4> apply(std::array<float, 2> input) const;
};
// Scalar lane of standalone cosine 82473930 (its power tree differs from SinCos).
float turn_remap_cosine(float angle);

// ---- set_turning.rs: SetTurning enter 82BB3810 / update 82BB3830 ----------
namespace set_turning {
// One retained native slide record (SpecificMotionGraph 3204..3220).
class SlideLatch {
public:
    SlideLatch() = default;
    explicit SlideLatch(const std::array<std::uint32_t, 5>& words) : words_(words) {}
    const std::array<std::uint32_t, 5>& words() const { return words_; }
    std::array<std::uint32_t, 5>& words() { return words_; }
    bool captured_fakie() const { return (words_[4] & 0x8000'0000u) != 0; }
    bool candidate_enabled() const { return (words_[4] & 0x4000'0000u) != 0; }
    void set_candidate_enabled(bool enabled);
    float elapsed(bool right) const;
    bool start(bool right) const;
    bool end(bool right) const;
    void set_start(bool right, bool value);
    void set_end(bool right, bool value);
    void advance_elapsed(bool right, float dt);
    // CreateSlide Begin 82BB2E88; start/end/grab/candidate flags kept.
    void begin_slide(bool fakie);
    // GrabSlide 82BBB848 maps the authored side through the captured stance.
    void grab(bool authored_right);
    // ShouldLeaveSlide 82BA7130 uses the captured, not current, stance.
    bool should_leave(bool authored_right) const;
    // Reset 82595450..78 clears only the defined bits.
    void reset();
    bool operator==(const SlideLatch&) const = default;

private:
    std::array<std::uint32_t, 5> words_{};
};

struct State {
    float elapsed{}, smoothed{};
    std::uint32_t mode{};
    // Native enter and allocator 82BB4138 use the same three initial values.
    void enter();
};
struct Settings {
    std::array<TurnRemap, 2> remaps; // native helper mode 0, mode 1
    PointGraph<8> speed_tuck, blend;
    float speed_threshold{}, maximum_delta{};
    float override_turn{}; // global collection slot 332, layout 1680
};
// Resolved physical output bundle+56 and bundle+4 inputs (offset names).
struct Physical {
    float field_32{}, field_36{}, field_52{}, field_56{}, field_60{}, body_168{};
};
struct Intents {
    std::optional<float> fakie_turn;
    std::optional<float> mode_0_slide; // key 830C067C
    std::optional<float> mode_1_slide; // key 830C05F4
};
enum class Attribute : std::uint8_t { Angle, Direction, Quickness, Speed, Holding, Turn, Slide };
// `stance` is (virtual+12, virtual+28); `dt` is the graph clock virtual+40.
void update(State& state, SlideLatch& latch, const Physical& physical, std::pair<bool, bool> stance, float dt,
            const Settings& settings, const Intents& intents, const std::function<void(Attribute, float)>& emit);
} // namespace set_turning

} // namespace skate3::anim::input
