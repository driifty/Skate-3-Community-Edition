// TU3 MovingObject motion behaviour and its graph leaves (moving_object.hpp). Every step below is RECOVERED from the
// TU3 listings named at each function (2026-11-06, feature_dis.py over tu3-mapped.bin); the order and the constants
// also match the Skate 2 port's Skate 3 mode (motion_moving_object.rs), which was used as the read-only cross-check.
// Arithmetic follows the host policy of skate3::anim::input (exact IEEE estimates, recovered refinements kept).
#include "skate3/anim/motion/moving_object.hpp"
#include "skate3/anim/motion_host.hpp"
#include <cmath>

namespace skate3::anim::motion::moving_object {

namespace {
using input::bits;
constexpr float pi = bits(0x40490FDBu);                       // 82060C44
constexpr float half_pi = bits(0x3FC90FDBu);                  // 822538BC (and the ClampAngle pool 83037014..)
constexpr float frames_per_second = bits(0x426FFFFFu);        // 822F860C
constexpr float angle_max_delta = bits(0x3D0EFA35u);          // kMOAngleMaxDelta, 2 degrees: 822F9010 / -822F900C
constexpr float strength_max_delta = bits(0x3C23D70Au);       // kMOStrengthMaxDelta, 820D71E8
constexpr float speed_crouch_max_delta = bits(0x3CF5C28Fu);   // kMOSpeedMaxDelta = kMOCrouchMaxDelta, 8208EA80
constexpr float inverse_raw_speed_max = bits(0x3ECCCCCDu);    // 1 / kMORawSpeedMax (2.5), 82181B90
constexpr float degrees_to_radians = bits(0x3C8EFA35u);       // 8206D110
constexpr float minimum_movement_squared = bits(0x38D1B717u); // 8209BE90
constexpr float minimum_sector_movement = bits(0x3DCCCCCDu);  // 820641A8

// The strength curve: class 0x97B0272A2A7E54F8, collection "default" (0xD7EDBD362D7D2152), both built by the ctor
// 82BB64B8 (64D4..64F8); Update evaluates the PointNegGraphData8 at layout +0xA0 (x +16, y +48) with 82481E10.
constexpr std::string_view settings_class = "0x97B0272A2A7E54F8";
constexpr std::string_view settings_collection = "0xD7EDBD362D7D2152";
constexpr std::string_view strength_field = "0xC3A15E5DE438066F";

bool is_push(std::uint32_t d) { return d >= PushLeft && d <= PushToPullRight; }
bool is_pull(std::uint32_t d) { return d >= PullLeft && d <= PullToPushRight; }
bool is_left(std::uint32_t d) { return d >= PushLeft && d <= PullToPushRight && (d & 1u) != 0; }  // 1, 3, .., 11
bool is_right(std::uint32_t d) { return d >= PushLeft && d <= PullToPushRight && (d & 1u) == 0; } // 2, 4, .., 12
bool is_transition(std::uint32_t d) {
    return (d >= PushLeftToRight && d <= PushToPullRight) || (d >= PullLeftToRight && d <= PullToPushRight);
}

// Two FSELs: the lower bound, then the upper.
float bound(float value, float lower, float upper) {
    const float selected = lower - value >= 0.f ? lower : value;
    return upper - selected >= 0.f ? selected : upper;
}

// Remaining seconds as frames, at least one (fsel 1 - f >= 0 ? 1 : f).
float frames(float remaining) {
    const float f = remaining * frames_per_second;
    return 1.f - f >= 0.f ? 1.f : f;
}

// Update 6B1C..6C78: the movement speed and the force's length along the movement (zero when it opposes it); both
// zero when the squared movement is at most 1e-4. The square roots are vrsqrtefp with two refinements, zero
// selecting zero (input::magnitude).
std::pair<float, float> speed_and_aligned_force(const Physical& p) {
    const float x = p.movement_x, z = p.movement_z;
    const float squared = (x * x) + (z * z);
    if (squared <= minimum_movement_squared) return {0.f, 0.f};
    const float speed = input::magnitude(squared);
    const float dot = (p.force_x * x) + (p.force_z * z);
    const float projection = dot / squared;
    const float projected_x = x * projection, projected_z = z * projection;
    const float aligned = !(dot < 0.f) ? input::magnitude((projected_x * projected_x) + (projected_z * projected_z)) : 0.f;
    return {speed, aligned};
}

// The direction's arc and its normalized "angle" coefficient; still keeps the previous coefficient.
std::pair<float, float> directional_angle(std::uint32_t direction, float full_angle, float previous) {
    if (is_push(direction)) {
        if (is_left(direction)) {
            const float angle = clamp_angle(full_angle, -half_pi, 0.f);
            return {angle, -angle / half_pi};
        }
        const float angle = clamp_angle(full_angle, 0.f, half_pi);
        return {angle, angle / half_pi};
    }
    if (is_pull(direction)) {
        if (is_left(direction)) {
            const float angle = clamp_angle(full_angle, pi, -half_pi);
            return {angle, angle_wrap(angle + pi) / half_pi};
        }
        const float angle = clamp_angle(full_angle, half_pi, pi);
        return {angle, angle_wrap(pi - angle) / half_pi};
    }
    return {full_angle, previous};
}

// SkaterAnim::FootForward (ISkaterAnim vt+32 = 82B97388): natural (+15188) and relative (+15196) stance both 0 or
// both 1.
bool foot_forward(const MotionAnimation& animation) {
    const auto natural = animation.natural_stance, relative = animation.relative_stance;
    return (natural == 0 && relative == 0) || (natural == 1 && relative == 1);
}

const Physical& physical_record(const MotionHost& host) {
    return require(host.gameplay_conditions, "MovingObject requires the physical output publication").moving_object_record;
}
} // namespace

void Coefficients::reset() {
    const std::uint8_t kept = flags & 0x7Fu;
    *this = Coefficients{};
    flags = kept;
}

Behaviour parse_behaviour(const graph::Attributes& a) {
    static constexpr std::string_view names[] = {
        "PUSHLEFT", "PUSHRIGHT", "PUSHLEFTToRIGHT", "PUSHRIGHTToLEFT", "PUSHToPULLLEFT", "PUSHToPULLRIGHT",
        "PULLLEFT", "PULLRIGHT", "PULLLEFTToRIGHT", "PULLRIGHTToLEFT", "PULLToPUSHLEFT", "PULLToPUSHRIGHT"};
    Behaviour b;
    const auto text = a.text("direction").value_or("");
    for (std::size_t i = 0; i < std::size(names); ++i)
        if (names[i] == text) b.direction = static_cast<std::uint32_t>(i + 1);
    b.blend_out_over_next_cycle = a.boolean_byte("BlendOutOverNextCycle", 0) != 0;
    return b;
}

Settings load_settings(const StockCollections& data) {
    const auto words = data.words<20>(settings_class, settings_collection, strength_field);
    Settings s;
    for (std::size_t i = 0; i < 8; ++i) {
        s.strength.x[i] = std::bit_cast<float>(words[4 + i]);
        s.strength.y[i] = std::bit_cast<float>(words[12 + i]);
    }
    return s;
}

float angle_wrap(float angle) {
    const float turns = angle * bits(0x3E22F983u); // 82139A60
    const float fraction = turns - std::floor(turns);
    const float centered = fraction > 0.5f ? fraction - 1.f : fraction;
    return centered * bits(0x40C90FDBu); // 82139A50
}

float clamp_angle(float angle, float start, float end) {
    // 82BB79D8: inside the (possibly wrapping) arc keeps the angle, else the circularly nearer end (a tie: the end).
    const bool inside = !(start >= end) ? (!(angle < start) && angle <= end) : (angle >= start || angle <= end);
    if (inside) return angle;
    const float to_start = std::fabs(angle_wrap(start - angle));
    const float to_end = std::fabs(angle_wrap(angle - end));
    return to_start >= to_end ? end : start;
}

float heading(float movement_x, float movement_z) {
    // atan2(-x, z): vrefp + one refinement, (-x) * 1/z, native atan 82473B98; z < 0 adds pi carrying the sign of -x,
    // z == 0 selects half pi carrying the sign of -x (82BA6100..61E0, the same graph in Update).
    const float numerator = -movement_x;
    const float reciprocal = input::reciprocal_estimate(movement_z);
    const float refined = std::fma(reciprocal, std::fma(-reciprocal, movement_z, 1.f), reciprocal);
    const float basic = input::native_atan(std::fma(numerator, refined, 0.f));
    const std::uint32_t sign = input::word(numerator) & 0x80000000u;
    const float angle = 0.f > movement_z ? bits(input::word(pi) | sign) + basic : basic;
    return movement_z == 0.f ? bits(input::word(half_pi) | sign) : angle;
}

bool in_sector(float movement_x, float movement_z, float start, float end) {
    const float length = input::magnitude(std::fma(movement_x, movement_x, movement_z * movement_z));
    const float angle = heading(movement_x, movement_z);
    if (length <= minimum_sector_movement) return false;
    if (!(start >= end)) return !(angle < start) && angle <= end;
    return angle >= start || !(angle > end);
}

bool angle_adjust_by_animation_end_less_than(const Coefficients& coefficients, float remaining_seconds,
                                             float max_delta_degrees) {
    const float per_frame = 1.f / frames(remaining_seconds);
    const float amount = per_frame * std::fabs(angle_wrap(coefficients.blend_target_angle - coefficients.last_full_angle));
    return amount < max_delta_degrees * degrees_to_radians;
}

void begin(MotionHost& host, Coefficients& instance, const Behaviour& behaviour) {
    instance = host.moving_object_coefficients; // vt+88, ten words
    instance.last_direction = instance.current_direction;
    instance.current_direction = behaviour.direction;
    instance.flags &= 0x7Fu;
    const bool forward = foot_forward(host.animation);
    const bool mirror = (is_right(behaviour.direction) && !forward) || (is_left(behaviour.direction) && forward);
    // SetMirrorNextAnim(mirror, mirror) (vt+40 = 82B98788): bit 22 mirror, bit 21 the second argument; add_bind_pose
    // consumes both on the next Play.
    auto& flags = require(host.animation.skater_animation_flags, "MovingObject requires SkaterAnim flags");
    flags = (flags & ~0x00600000u) | (static_cast<std::uint32_t>(mirror) << 22) | (static_cast<std::uint32_t>(mirror) << 21);
}

void update(MotionHost& host, Coefficients& instance, const Behaviour& behaviour) {
    const auto& settings = require(host.settings.moving_object, "MovingObject requires its strength curve settings");
    const Physical& p = physical_record(host);
    const auto [raw_speed, aligned_force] = speed_and_aligned_force(p);
    const float strength = bound(settings.strength.evaluate(aligned_force), instance.last_strength - strength_max_delta,
                                 instance.last_strength + strength_max_delta);
    instance.last_strength = strength;
    const float speed_target = bound(raw_speed * inverse_raw_speed_max, 0.f, 1.f);
    const float smoothed_crouch = bound(p.crouch, instance.last_crouch - speed_crouch_max_delta,
                                        instance.last_crouch + speed_crouch_max_delta);
    instance.last_crouch = smoothed_crouch;
    const float speed =
        bound(speed_target, instance.last_speed - speed_crouch_max_delta, instance.last_speed + speed_crouch_max_delta);
    // A push <-> pull change flips the base angle once (flag bit 7); the flip is local to this update.
    float last_angle = instance.last_full_angle;
    if (((is_pull(instance.last_direction) && is_push(instance.current_direction)) ||
         (is_push(instance.last_direction) && is_pull(instance.current_direction))) &&
        (instance.flags & 0x80u) == 0) {
        instance.flags |= 0x80u;
        last_angle = angle_wrap(last_angle + pi);
    }
    const std::uint32_t direction = behaviour.direction;
    float step;
    if (is_transition(direction)) {
        // The current tree's length (vt+20) and time (vt+24): spread the turn to the blend target over the frames
        // left in this cycle, plus the next one when BlendOutOverNextCycle.
        const float time = host.animation.current_time();
        const float length = host.animation.current_length();
        const float remaining = (length - time) + (behaviour.blend_out_over_next_cycle ? length : 0.f);
        instance.blend_target_angle = is_pull(direction) ? pi : 0.f;
        step = angle_wrap(instance.blend_target_angle - last_angle) / frames(remaining);
    } else {
        step = bound(angle_wrap(heading(p.movement_x, p.movement_z) - last_angle), -angle_max_delta, angle_max_delta);
    }
    const auto [angle, coefficient] = directional_angle(direction, angle_wrap(last_angle + step), instance.last_angle);
    instance.last_full_angle = angle;
    instance.last_angle = coefficient;
    instance.last_speed = speed;
    // Animatable vt+80 (normalized false, sequence -1), in native order (77C4..7860).
    const std::pair<std::string_view, float> attributes[] = {
        {"angle", coefficient}, {"strength", strength}, {"crouch", smoothed_crouch}, {"Crouch", p.crouch}, {"Speed", speed}};
    for (const auto& [name, value] : attributes) host.animation.set_attribute(SettableAttribute{encode_name(name), value, false, -1});
    host.moving_object_coefficients = instance; // SetMovingObjectsCoefficients, vt+92 = 82B971D8
}

} // namespace skate3::anim::motion::moving_object
