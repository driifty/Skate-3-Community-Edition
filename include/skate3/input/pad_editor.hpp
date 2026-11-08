#pragma once
// HOST input: the controller config app's model (tools/controller_config, controller_config.bat): RPCS3's Gamepad Settings
// dialog (research/RPCS3_INPUT_CONFIG.md section 6) without the drawing. It edits one RPCS3 input config file (a global
// profile, or Skate 3's per-game config) for players 1..7, binds a button by pressing an input on the player's device, shows
// the input live, and saves the file. The game is a separate process: it reloads the file when it changes (pad_manager.hpp).
#include "skate3/input/pad_config.hpp"
#include "skate3/input/pad_manager.hpp"
#include "skate3/input/pad_mapping.hpp"

#include <algorithm>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace skate3::input::pad {

// Binding by pressing: the inputs pressed within 5 s become the binding (several held together = an '&' combo). Inputs that
// are already "pressed" when it starts are ignored until they are let go: XInput's "LT-" / "RT-" read fully pressed while
// the trigger rests, a worn stick can rest past half way, and the button that started the binding is still held.
class BindingCapture {
public:
    enum class Step : std::uint8_t { waiting, done, timed_out };
    BindingCapture(std::string key, bool alternative) : key(std::move(key)), alternative(alternative) {}
    Step update(const std::vector<std::string>& pressed, double seconds);
    std::string key;
    bool alternative = false;
    double remaining = 5.0;
    std::vector<std::string> held; // the combo so far (the result once done)

private:
    bool started_ = false;
    std::vector<std::string> resting_;
};

class Editor {
public:
    Editor(Manager& pads, std::filesystem::path input_configs);

    // Configuration Files: the global profiles (Default first) and the Skate 3 per-game configs that exist (BLUS30464...).
    const std::vector<std::string>& profiles() const { return profiles_; }
    const std::string& profile() const { return profile_; }
    bool is_title_config() const { return !title_id_.empty(); }
    const std::filesystem::path& file() const { return file_; }
    bool file_exists() const { return file_exists_; } // false: nothing saved yet, the game runs in automatic mode
    void select_profile(const std::string& name);      // loads it; unsaved changes are dropped (the app asks first)
    bool add_profile(const std::string& name, std::string* error = nullptr);  // RPCS3's Add New: an empty global\<name>.yml
    bool remove_profile(std::string* error = nullptr);                        // RPCS3's Remove (not Default / per-game)
    const std::string& game_status() const { return game_status_; }           // which file the game reads now

    // Player tabs (the game drives players 1-4).
    int player() const { return player_; }
    void set_player(int player);
    PlayerConfig& current() { return draft_.players[static_cast<std::size_t>(player_)]; }
    const PlayerConfig& current() const { return draft_.players[static_cast<std::size_t>(player_)]; }
    const PlayerConfig& draft_player(int player) const { return draft_.players[static_cast<std::size_t>(std::clamp(player, 0, static_cast<int>(max_players) - 1))]; }
    Handler native_handler() const; // an SDL player: the native handler of the same pad
    void set_handler(Handler handler);
    std::vector<std::string> device_choices() const;
    std::string device_detail(const std::string& device) const; // "connected, USB, battery 80%" / "not connected"
    void restore_defaults(); // the current player's settings = its handler's defaults (the device stays)

    bool dirty() const;
    bool save(std::string* error = nullptr);
    void revert(); // back to what the file holds (or the automatic layout)
    std::string status; // the last action's message (the app shows it in the description line)

    // Binding: press the input(s) on the player's device within 5 s (hold several for an '&' combo); `alternative` adds a
    // ',' alternative instead of replacing. Escape is never captured (the app cancels with it).
    bool start_capture(std::string key, bool alternative);
    void cancel_capture();
    bool capturing() const { return capture_.has_value(); }
    std::string capture_key() const { return capture_ ? capture_->key : std::string(); }
    int capture_seconds() const { return capture_ ? static_cast<int>(capture_->remaining + 0.999) : 0; }
    void clear_binding(std::string_view key);

    // Once per frame (after Manager::poll): the capture, the live preview, the device list and, with no file, the automatic
    // layout following the connected pads.
    void update(double seconds);
    void refresh() { slow_timer_ = 1e9; } // RPCS3's Refresh: list the devices again on the next update
    struct Live {
        bool connected = false;
        std::vector<std::uint16_t> values; // key_table(native_handler()) order
        std::vector<std::string> pressed;  // input names held now (sticks / triggers past half way)
        Ps3Pad raw;                        // the bindings with no deadzone, anti-deadzone, multiplier or squircling
        Ps3Pad emulated;                   // what the game gets (the RPCS3 maths)
        XboxPad game;                      // to_xbox(emulated)
    };
    const Live& live() const { return live_; }
    bool binding_active(std::string_view key) const; // a combo bound to this key is held now

private:
    void refresh_profiles();
    void load();
    InputConfig automatic_draft() const;
    std::vector<std::string> pressed_names(const std::vector<std::uint16_t>& values) const;

    Manager& pads_;
    std::filesystem::path dir_, file_, lone_file_; // lone_file_: a single *.yml dropped straight into input_configs
    std::vector<std::string> profiles_;
    std::string profile_, title_id_, active_key_, active_name_, game_status_;
    bool file_exists_ = false;
    InputConfig draft_{}, applied_{};
    int player_ = 0;
    std::optional<BindingCapture> capture_;
    std::vector<DeviceListing> devices_;
    double slow_timer_ = 1e9; // device list / game status / automatic layout, once a second
    Live live_;
    Mapper raw_mapper_, emulated_mapper_;
    bool mapped_ = false; // the mappers were built for this handler / device / config
    Handler mapped_handler_ = Handler::null;
    std::string mapped_device_;
    PadConfig mapped_config_{};
};

// A button key's mapping string in a config ("Cross" -> &config.cross); nullptr for other keys.
std::string* binding_member(PadConfig& config, std::string_view key);
// Shows a mapping the way RPCS3's dialog does: ',' -> ", " and '&' -> " + "; "" -> "-".
std::string display_binding(std::string_view mapping);

} // namespace skate3::input::pad
