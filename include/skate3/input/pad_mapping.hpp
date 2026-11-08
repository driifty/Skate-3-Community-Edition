#pragma once
// HOST input: RPCS3's pad mapping, reimplemented (research/RPCS3_INPUT_CONFIG.md section 5): a handler's raw input values
// -> the emulated PS3 pad (cellPad: buttons with pressure, sticks 0..255) through a player's config (combos, trigger
// thresholds, stick deadzone / anti-deadzone / multipliers / squircling, pressure intensity, analog limiter, keyboard
// lerp), then the PS3 pad -> the Xbox 360 pad word this port's game code reads, by position (Cross = A, Circle = B,
// Square = X, Triangle = Y, L1 / R1 = LB / RB, L2 / R2 = the triggers, L3 / R3 = the stick clicks, Start, Select = Back,
// PS = Guide). Portable: no device access.
#include "skate3/input/pad_config.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::input::pad {

// The Xbox 360 pad word (XINPUT_GAMEPAD's layout and bits, without windows.h).
struct XboxPad {
    std::uint16_t buttons = 0;
    std::uint8_t left_trigger = 0, right_trigger = 0;
    std::int16_t left_x = 0, left_y = 0, right_x = 0, right_y = 0;
    bool operator==(const XboxPad&) const = default;
};
namespace xbox {
inline constexpr std::uint16_t dpad_up = 0x0001, dpad_down = 0x0002, dpad_left = 0x0004, dpad_right = 0x0008, start = 0x0010,
                               back = 0x0020, left_thumb = 0x0040, right_thumb = 0x0080, left_shoulder = 0x0100,
                               right_shoulder = 0x0200, guide = 0x0400, a = 0x1000, b = 0x2000, x = 0x4000, y = 0x8000;
}

enum class Ps3Button : std::uint8_t { start, select, ps, square, cross, circle, triangle, left, down, right, up, r1, r2, r3, l1, l2, l3, count };
inline constexpr std::size_t ps3_button_count = static_cast<std::size_t>(Ps3Button::count);

// The emulated PS3 pad as RPCS3 hands it to the game: per-button pressed flag and value (the pressure 0..255) and the
// sticks 0..255 (128 centre, X 0 = left, Y 0 = up).
struct Ps3Pad {
    std::uint32_t pressed = 0; // bit = Ps3Button
    std::array<std::uint8_t, ps3_button_count> buttons{};
    std::uint8_t lx = 128, ly = 128, rx = 128, ry = 128;
    std::uint8_t& operator[](Ps3Button b) { return buttons[static_cast<std::size_t>(b)]; }
    std::uint8_t operator[](Ps3Button b) const { return buttons[static_cast<std::size_t>(b)]; }
    bool operator==(const Ps3Pad&) const = default;
};
XboxPad to_xbox(const Ps3Pad& pad);

// KeyDef::native for the XInput table (XInputKeyCodes order) and the MMJoystick table.
namespace xinput_key {
enum : std::uint32_t { none, a, b, x, y, left, right, up, down, lb, rb, ls, rs, start, back, guide, lt, rt, lt_pos, lt_neg, rt_pos, rt_neg,
                       lsx_neg, lsx_pos, lsy_neg, lsy_pos, rsx_neg, rsx_pos, rsy_neg, rsy_pos };
}
namespace mm_key {
inline constexpr std::uint32_t button = 0;     // + 0..31 = "Button 1".."Button 32"
inline constexpr std::uint32_t axis = 100;     // + axis * 2 (+1 = negative half): X, Y, Z, R, U, V
inline constexpr std::uint32_t pov = 200;      // + 0 up, 1 right, 2 down, 3 left
}
inline constexpr std::uint32_t keyboard_unsupported = 0x10000; // mouse movement / wheel names (no source in this port)

// A handler's inputs: RPCS3's button_list names and what each input is (sticks and triggers get deadzones / thresholds).
enum class KeyKind : std::uint8_t { button, left_trigger, right_trigger, left_stick, right_stick };
struct KeyDef {
    std::string_view name;
    KeyKind kind = KeyKind::button;
    std::uint32_t native = 0; // handler data: the ps::Key, XInput enum, keyboard virtual-key or MMJoystick input code
};
struct KeyTable {
    Handler handler = Handler::null;
    std::vector<KeyDef> keys;             // index 0 = "" (none); the raw value array is indexed like this
    std::uint32_t thumb_max = 255, trigger_max = 255, trigger_min = 0;
    bool kinds_from_config = false;       // MMJoystick: an input is a trigger / stick axis when the config binds it there
};
// The tables of the natively driven handlers (DS3, DS4, DualSense, XInput, MMJoystick, Keyboard); others get an empty one.
const KeyTable& key_table(Handler handler);
int find_key(const KeyTable& table, std::string_view name); // -1 when the handler has no such input

// SDL configs drive the pad through the native handler of the same device: SDL's names become the native names (South ->
// Cross / A, ...) and the deadzones / thresholds are rescaled from SDL's 32767 units to the native handler's.
PadConfig translate_sdl_config(const PadConfig& sdl, Handler native);
// The native handler for an SDL device name ("PS5 Controller 1" -> DualSense, "PS4 Controller 1" -> DualShock 4,
// "PS3 Controller 1" -> DualShock 3, anything else -> XInput) and its RPCS3 device name.
Handler sdl_native_handler(std::string_view sdl_device);

// One player's mapping state (toggles, DS4 stick averaging, keyboard lerp).
class Mapper {
public:
    Mapper() = default;
    Mapper(Handler handler, const PadConfig& config, std::vector<std::string>* warnings = nullptr);
    // values[i] = the raw value of key_table(handler).keys[i] (buttons 0..255, sticks 0..thumb_max per half-axis, triggers
    // trigger_min..trigger_max). seconds = time since the previous update (keyboard lerp runs in RPCS3's 10 ms steps).
    Ps3Pad update(std::span<const std::uint16_t> values, double seconds = 1.0 / 60.0);
    Handler handler() const { return handler_; }
    const PadConfig& config() const { return config_; }
    bool analog_limiter_active() const { return limiter_active_; }
    bool pressure_intensity_active() const { return pressure_active_; }

private:
    using Combos = std::vector<std::vector<int>>;
    struct Translated { bool pressed = false; std::uint16_t value = 0; };
    Translated translate(int key, std::uint16_t raw, bool ignore_threshold) const;
    Translated evaluate(const Combos& combos, std::span<const std::uint16_t> values, bool ignore_threshold, bool pressure_modifiers) const;
    bool special(const Combos& combos, std::span<const std::uint16_t> values, bool toggle, bool& previous, bool& toggled, bool unbound) const;

    Handler handler_ = Handler::null;
    const KeyTable* table_ = nullptr;
    PadConfig config_{};
    std::vector<KeyKind> kinds_;
    std::array<Combos, ps3_button_count> buttons_{};
    std::array<Combos, 8> sticks_{}; // LX min (Left), LX max (Right), LY min (Down), LY max (Up), RX min, RX max, RY min, RY max
    Combos limiter_, pressure_;
    bool limiter_previous_ = false, limiter_toggled_ = false, limiter_active_ = true;
    bool pressure_previous_ = false, pressure_toggled_ = false, pressure_active_ = false;
    std::array<std::uint16_t, 4> previous_sticks_{128, 128, 128, 128};
    std::array<float, 4> keyboard_sticks_{128.f, 128.f, 128.f, 128.f};
    std::array<float, ps3_button_count> keyboard_buttons_{};
    double keyboard_time_ = 0.0;
};

// RPCS3's stick helpers (PadHandlerBase), exposed for the tests. Inputs and outputs in 0..255 unless noted.
std::uint16_t scaled_input(float raw, float minimum, float maximum, float deadzone = 0.f, float range = 255.f);
// (x, y) in -255..255 with Y up; deadzone / anti-deadzone in the handler's thumb units. Returns 0..255, Y up = 255.
std::pair<std::uint16_t, std::uint16_t> normalize_stick_deadzone(int x, int y, std::uint32_t deadzone, std::uint32_t anti_deadzone,
                                                                 std::uint32_t thumb_max);
std::pair<std::uint16_t, std::uint16_t> convert_to_squircle_point(std::uint16_t x, std::uint16_t y, std::uint32_t squircle_factor);
// The vibration RPCS3 sends a pad for the game's large / small motor values (threshold, multipliers, Switch Vibration Motors).
std::pair<std::uint8_t, std::uint8_t> vibration(const PadConfig& config, std::uint8_t large, std::uint8_t small);

} // namespace skate3::input::pad
