#pragma once
// HOST input: the in-game controller settings page's model: RPCS3's pad settings dialog (research/RPCS3_INPUT_CONFIG.md
// section 6) as short pages of rows, so the retail options movie can show it (Game Settings > Control Settings > Controller
// Settings). LB / RB pick the player (RPCS3's Player 1..7 tabs; the game has 4 pads), left / right change a value, A opens a
// page / runs an action / binds a button by pressing an input on the player's device ("[ Waiting 5 ]"), Y adds an
// alternative binding (RPCS3's ',' list), X clears a binding, B goes back. Changes apply on Save, which writes the RPCS3
// config file (input_configs\global\<profile>.yml) and makes it active. Drawing and pad routing belong to the frontend host.
#include "skate3/input/pad_config.hpp"
#include "skate3/input/pad_manager.hpp"

#include <optional>
#include <string>
#include <vector>

namespace skate3::input::pad {

class SettingsPage {
public:
    enum class Widget : std::uint8_t { page, value, action, info }; // page / action: A; value: left / right; info: shown only
    struct Row {
        std::string label, value, description;
        Widget widget = Widget::info;
        bool enabled = true;
    };
    enum class Result : std::uint8_t { stay, refresh, rebuild, close }; // refresh: values changed; rebuild: other rows

    explicit SettingsPage(Manager& pads) : pads_(pads) {}
    void open();
    bool is_open() const { return open_; }
    std::string title() const;
    const std::vector<Row>& rows() const { return rows_; }
    void highlight(int row) { selection_ = row; }
    int selection() const { return selection_; }

    Result select(int row);            // A
    Result change(int row, int dir);   // left / right
    Result clear(int row);             // X: unbind
    Result alternative(int row);       // Y: bind an alternative
    Result switch_player(int dir);     // LB / RB
    Result back();                     // B
    Result update(double seconds);     // the binding capture
    bool capturing() const { return capture_.has_value(); }
    std::string status() const { return status_; }
    void clear_status() { if (!capture_) status_.clear(); }

    const InputConfig& editing() const { return draft_; }
    int player() const { return player_; }
    bool dirty() const;

private:
    enum class Page : std::uint8_t { main, buttons, face, dpad, shoulders, stick_directions, special, sticks, triggers, leds, mouse };
    enum class Kind : std::uint8_t { page, binding, number, toggle, handler, device, profile, mouse_mode, battery, save, defaults };
    struct Item {
        Kind kind = Kind::page;
        std::string key;   // cfg_pad key for binding / number / toggle
        std::string label;
        Page target = Page::main;
    };
    struct Capture {
        std::string key;
        bool alternative = false;
        double remaining = 5.0;
        bool armed = false;
        std::vector<std::string> held;
        int shown = 6;
    };
    void build();
    std::string value_of(const Item& item) const;
    std::string description_of(const Item& item) const;
    PlayerConfig& current() { return draft_.players[static_cast<std::size_t>(player_)]; }
    const PlayerConfig& current() const { return draft_.players[static_cast<std::size_t>(player_)]; }
    Handler native_handler() const;
    void set_handler(Handler handler);
    void load_profile_choice();
    std::vector<std::string> device_choices() const;
    InputConfig automatic_draft() const;
    Result start_capture(const Item& item, bool alternative);
    void finish_capture();

    Manager& pads_;
    bool open_ = false;
    InputConfig draft_{}, applied_{};
    std::vector<std::string> profile_choices_; // "Automatic", "<profile>", "<title id> (game)", "New Profile"
    std::size_t profile_choice_ = 0;
    int player_ = 0;
    int selection_ = 0;
    bool discard_armed_ = false;
    std::vector<Page> stack_{Page::main};
    std::vector<Item> items_;
    std::vector<Row> rows_;
    std::string status_;
    std::optional<Capture> capture_;
};

// Shows a button mapping string the way RPCS3's dialog does: ',' -> ", " and '&' -> " + "; "" -> "-".
std::string display_binding(std::string_view mapping);

} // namespace skate3::input::pad
