#pragma once
// HOST input: RPCS3's controller config files, reimplemented (research/RPCS3_INPUT_CONFIG.md; RPCS3 is GPL-2.0, nothing is
// copied). A config file holds "Player 1 Input" .. "Player 7 Input", each with Handler, Device, Config (the cfg_pad keys
// below, in RPCS3's order) and Buddy Device. Keys a file leaves out take the player's handler's defaults (RPCS3 loads the
// handler first and applies its init_config defaults before the file's values).
//
// Where the files live (the playtest keeps them in _internal\input_configs, RPCS3's own layout; the game never opens RPCS3's
// folder, the user copies files in):
//   input_configs\active_input_configurations.yml   "Active Configurations:" map: global -> profile, <title id> -> ...
//   input_configs\global\<profile>.yml               global profiles (Default.yml)
//   input_configs\<title id>\Default.yml             per-game config (Skate 3: BLUS30464, BLES00760)
#include "skate3/input/yaml_lite.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace skate3::input::pad {

enum class Handler : std::uint8_t { null, keyboard, ds3, ds4, dualsense, skateboard, move, xinput, mm, sdl, evdev };
inline constexpr std::array<Handler, 11> all_handlers{Handler::null, Handler::keyboard, Handler::ds3, Handler::ds4, Handler::dualsense,
                                                      Handler::skateboard, Handler::move, Handler::xinput, Handler::mm, Handler::sdl,
                                                      Handler::evdev};
// RPCS3's serialised names: "Null", "Keyboard", "DualShock 3", "DualShock 4", "DualSense", "Skateboard", "PS Move", "XInput",
// "MMJoystick", "SDL", "Evdev".
std::string_view handler_name(Handler handler);
std::optional<Handler> handler_from_name(std::string_view name);
// The handlers this port drives natively (DS3 / DS4 / DualSense over HID, XInput, MMJoystick, Keyboard; SDL configs are
// mapped onto the native handler of the same pad, see pad_mapping.hpp).
bool handler_supported(Handler handler);
// The handler's first device name ("DS4 Pad #1", "XInput Pad #1", "Keyboard", "Null"...).
std::string default_device(Handler handler);

struct MotionAxis {
    std::string axis;
    bool mirrored = false;
    std::int32_t shift = 0;
    bool operator==(const MotionAxis&) const = default;
};

// cfg_pad: every key of a player's "Config" node.
struct PadConfig {
    std::string ls_left, ls_down, ls_right, ls_up, rs_left, rs_down, rs_right, rs_up;
    std::string start, select, ps, square, cross, circle, triangle, left, down, right, up, r1, r2, r3, l1, l2, l3;
    std::string ir_nose, ir_tail, ir_left, ir_right, tilt_left, tilt_right;
    MotionAxis motion_sensor_x, motion_sensor_y, motion_sensor_z, motion_sensor_g;
    std::string orientation_reset_button;
    bool orientation_enabled = false;
    std::string pressure_intensity_button;
    std::uint32_t pressure_intensity = 50;
    bool pressure_intensity_toggle_mode = false;
    std::uint32_t pressure_intensity_deadzone = 0;
    std::string analog_limiter_button;
    bool analog_limiter_toggle_mode = false;
    std::uint32_t lstickmultiplier = 100, rstickmultiplier = 100;
    std::uint32_t lstickdeadzone = 0, rstickdeadzone = 0;
    std::uint32_t lstick_anti_deadzone = 0, rstick_anti_deadzone = 0;
    std::uint32_t ltriggerthreshold = 0, rtriggerthreshold = 0;
    std::uint32_t lpadsquircling = 4000, rpadsquircling = 4000;
    std::uint32_t color_r = 0, color_g = 0, color_b = 0;
    bool led_low_battery_blink = true, led_battery_indicator = false;
    std::uint32_t led_battery_indicator_brightness = 50;
    bool player_led_enabled = true;
    std::uint32_t multiplier_vibration_motor_large = 100, multiplier_vibration_motor_small = 100;
    bool switch_vibration_motors = false;
    std::uint32_t vibration_threshold = 63;
    std::string mouse_move_mode = "Relative";
    std::uint32_t mouse_deadzone_x = 60, mouse_deadzone_y = 60, mouse_acceleration_x = 200, mouse_acceleration_y = 250;
    std::uint32_t l_stick_lerp_factor = 100, r_stick_lerp_factor = 100, analog_lerp_factor = 100, trigger_lerp_factor = 100;
    std::uint32_t device_class_type = 0, vendor_id = 0, product_id = 0;
    bool operator==(const PadConfig&) const = default;
};

// One cfg_pad key: its YAML name, the member it maps to and the allowed range (numbers) or values (enum strings).
struct Field {
    std::string_view key;
    std::variant<std::string PadConfig::*, std::uint32_t PadConfig::*, bool PadConfig::*, MotionAxis PadConfig::*> member;
    std::uint32_t min = 0, max = 0;
    bool is_button = false; // a button mapping string (the settings page binds these by pressing an input)
};
std::span<const Field> pad_fields(); // in RPCS3's serialisation order

// The handler's defaults (RPCS3 init_config): mappings, deadzones in the handler's units, LED colour...
PadConfig defaults_for(Handler handler);
// The handler's stick / trigger units (thumb_max, trigger_max): what deadzones and thresholds are measured in.
std::uint32_t thumb_max(Handler handler);
std::uint32_t trigger_max(Handler handler);

struct PlayerConfig {
    Handler handler = Handler::null;
    std::string device = "Null";
    PadConfig config{};
    std::string buddy_device = "Null";
    std::optional<yaml::Node> saved_configurations; // kept verbatim (RPCS3 PR #19289) and written back unchanged
    std::string unknown_handler;                     // a Handler string this build does not know (treated as Null)
};

inline constexpr std::size_t max_players = 7;

struct InputConfig {
    std::array<PlayerConfig, max_players> players{};
    std::vector<std::string> warnings; // filled by load: unknown keys, out-of-range values, unknown handler / button names
};

// Parses an RPCS3 input config file's text. nullopt + error on YAML errors; key-level problems become warnings and keep the
// defaults, as RPCS3 does (unknown keys are ignored when loading).
std::optional<InputConfig> parse_input_config(std::string_view text, std::string* error = nullptr);
// The whole tree, every key of every player (as RPCS3 writes it).
std::string write_input_config(const InputConfig& config);
// RPCS3's config for a missing or empty file: player 1 = Keyboard, the rest Null.
InputConfig empty_file_config();
// One "Config" node <-> PadConfig (keys the node leaves out take the handler's defaults). Warnings read "line N: ...".
PadConfig pad_config_from_yaml(Handler handler, const yaml::Node& config, std::vector<std::string>* warnings = nullptr);
yaml::Node pad_config_to_yaml(const PadConfig& config);

// Button mapping strings: combos separated by ',' (any one presses the button), buttons in a combo joined by '&' (all
// together). "" = unbound. RPCS3 writes each combo's names sorted and the combos sorted; readers accept any order.
std::vector<std::vector<std::string>> split_buttons(std::string_view mapping);
std::string join_buttons(std::vector<std::vector<std::string>> combos); // sorts like RPCS3

// Skate 3's PS3 title ids (per-game config folders).
inline constexpr std::array<std::string_view, 2> skate3_title_ids{"BLUS30464", "BLES00760"};

struct ResolvedProfile {
    std::filesystem::path file;  // empty: no file found (automatic mode)
    std::string profile;          // the global profile name, or the title id for a per-game config
    std::string title_id;         // set for a per-game config
    std::string how;              // why this file was picked (logged)
};
// RPCS3's pick order (pad_thread::Init / cfg_input::load), with `override_profile` playing its --input-config:
//   1. global\<override>.yml   2. <title id>\Default.yml   3. global\<active>.yml (active_input_configurations.yml)
//   4. global\Default.yml      5. (this port) a lone *.yml dropped straight into input_configs.
ResolvedProfile resolve_profile(const std::filesystem::path& input_configs, std::string_view override_profile = {});
// Profile names in global\ (Default first, then in name order), as the RPCS3 dialog lists them.
std::vector<std::string> list_profiles(const std::filesystem::path& input_configs);
// Writes `config` to `file` (creating folders) and sets Active Configurations[key] = profile in the active file.
bool save_profile(const std::filesystem::path& input_configs, const std::filesystem::path& file, const InputConfig& config,
                  std::string_view active_key, std::string_view profile, std::string* error = nullptr);

} // namespace skate3::input::pad
