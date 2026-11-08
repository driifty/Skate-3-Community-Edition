#pragma once
// HOST input: the DualShock 3 / DualShock 4 / DualSense HID protocols (report layouts, buttons, battery, output reports),
// as RPCS3's DS3 / DS4 / DualSense pad handlers read them (research/RPCS3_PAD_HANDLERS.md). Pure functions on report bytes:
// no device access, so the unit tests feed them synthetic reports. Reimplemented from the documented protocol; no RPCS3
// code (GPL-2.0) is copied.
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace skate3::input::ps {

enum class Model : std::uint8_t { ds3, ds4, dualsense };

// Key codes shared by the three handlers; each handler names its own subset (button_names). Values are 0..255.
enum Key : std::uint8_t {
    none, triangle, circle, cross, square, left, right, up, down, r1, r2, r3, start, select, ps_button, touch_pad,
    touch_left, touch_right, touch_up, touch_down, l1, l2, l3, mic, fn_l, fn_r, paddle_lb, paddle_rb,
    ls_x_neg, ls_x_pos, ls_y_pos, ls_y_neg, rs_x_neg, rs_x_pos, rs_y_pos, rs_y_neg, key_count
};

struct State {
    std::array<std::uint16_t, key_count> values{};
    int battery_percent = -1; // -1 unknown
    bool cable = false;       // wired / charging
    bool edge = false;        // DualSense Edge (FN / back paddles present)
};

std::optional<Model> model_for(std::uint16_t vendor, std::uint16_t product);
std::span<const std::pair<std::uint16_t, std::uint16_t>> device_ids(Model model);
// RPCS3's button_list names for the handler (index 0 = "" = unbound), e.g. "Cross", "Options", "LS X-".
std::span<const std::pair<Key, std::string_view>> button_names(Model model);
// RPCS3's device name prefix: "DS3 Pad #", "DS4 Pad #", "DualSense Pad #".
std::string_view device_prefix(Model model);
// RPCS3's handler name as serialised in the input config files: "DualShock 3", "DualShock 4", "DualSense".
std::string_view handler_name(Model model);

enum class Parse { ignored, state, need_full_mode };
// One input report (byte 0 = report id). need_full_mode: a Bluetooth pad still sends its reduced report; read the feature
// report full_mode_feature(model) once to switch it to full reports.
Parse parse_input(Model model, bool bluetooth, std::span<const std::uint8_t> report, State& state);
std::uint8_t full_mode_feature(Model model); // DS4: 0x02, DualSense: 0x09
// DualShock 3: the 49-byte input block (byte 0 = report id 0x01 on the wire). On Windows the handler polls it as a feature
// report (DsHidMini SXS mode): pass the feature buffer from byte 1.
bool parse_ds3(std::span<const std::uint8_t> block, State& state);
// The DualShock 3 feature report ids tried in order on Windows.
inline constexpr std::array<std::uint8_t, 2> ds3_feature_ids{0xF2, 0x00};

struct Output {
    std::uint8_t small_motor = 0, large_motor = 0;
    std::uint8_t r = 0, g = 0, b = 0;
    std::uint8_t flash_on = 0, flash_off = 0; // DS4 lightbar blink (0..255, 255 ~ 2.5 s)
    std::uint8_t player_leds = 0;             // DualSense 5-bit pattern, DS3 LED mask (0x02 LED1 .. 0x10 LED4)
    bool update_lightbar = true, update_player_leds = true;
};
// An output report for the model (rumble + LEDs). bt_sequence advances for DualSense Bluetooth reports.
std::vector<std::uint8_t> output_report(Model model, bool bluetooth, const Output& output, std::uint8_t& bt_sequence);
// The DualSense first report after opening: lightbar setup "off" so the lightbar can be set (RPCS3 init_lightbar).
std::vector<std::uint8_t> dualsense_lightbar_setup(bool bluetooth, std::uint8_t& bt_sequence);
// RPCS3's player LED patterns (players 0..6).
std::uint8_t dualsense_player_leds(int player);
std::uint8_t ds3_player_leds(int player);

// CRC-32 (zlib polynomial) over a one-byte Bluetooth header (0xA1 input, 0xA2 output, 0xA3 feature) and the data.
std::uint32_t bt_crc32(std::uint8_t header, std::span<const std::uint8_t> data);

// A synthetic input report with the given state (sticks 0..255, Y down = 255): the virtual pad (--virtual-pad) and the
// tests. Fills buttons, sticks and triggers only.
struct Synthetic {
    std::uint8_t lx = 128, ly = 128, rx = 128, ry = 128, l2 = 0, r2 = 0;
    std::uint8_t hat = 8; // 0 up, clockwise, 8 none
    bool cross = false, circle = false, square = false, triangle = false, l1 = false, r1 = false, l3 = false, r3 = false;
    bool start = false, select = false, ps = false, touch = false;
    std::uint8_t battery_level = 8; bool cable = false;
};
std::vector<std::uint8_t> synthetic_report(Model model, bool bluetooth, const Synthetic& s);

} // namespace skate3::input::ps
