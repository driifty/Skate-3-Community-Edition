// HOST input: the in-game controller settings page model. See include/skate3/input/pad_settings.hpp.
#include "skate3/input/pad_settings.hpp"

#include "skate3/input/pad_mapping.hpp"
#include "skate3/input/ps_pads.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>

namespace skate3::input::pad {
namespace {

const Field* field(std::string_view key) {
    for (const auto& f : pad_fields())
        if (f.key == key) return &f;
    return nullptr;
}
std::string* string_member(PadConfig& c, std::string_view key) {
    const Field* f = field(key);
    if (!f) return nullptr;
    const auto* m = std::get_if<std::string PadConfig::*>(&f->member);
    return m ? &(c.*(*m)) : nullptr;
}
std::uint32_t* number_member(PadConfig& c, std::string_view key) {
    const Field* f = field(key);
    if (!f) return nullptr;
    const auto* m = std::get_if<std::uint32_t PadConfig::*>(&f->member);
    return m ? &(c.*(*m)) : nullptr;
}
bool* bool_member(PadConfig& c, std::string_view key) {
    const Field* f = field(key);
    if (!f) return nullptr;
    const auto* m = std::get_if<bool PadConfig::*>(&f->member);
    return m ? &(c.*(*m)) : nullptr;
}

bool has_rumble(Handler h) { return h == Handler::ds3 || h == Handler::ds4 || h == Handler::dualsense || h == Handler::xinput || h == Handler::sdl; }
bool has_leds(Handler h) { return h == Handler::ds3 || h == Handler::ds4 || h == Handler::dualsense; }

// The range and step of a number row (the dialog's slider / spin box ranges) and how it is shown.
struct NumberSpec { std::uint32_t max, step; int style; }; // style 0 plain, 1 x/100 (multiplier), 2 percent
NumberSpec number_spec(std::string_view key, Handler h) {
    const std::uint32_t thumb = thumb_max(h), trigger = trigger_max(h);
    if (key.find("Deadzone") != std::string_view::npos && key.find("Stick") != std::string_view::npos)
        return {thumb, std::max<std::uint32_t>(1, thumb / 100), 0};
    if (key.find("Trigger Threshold") != std::string_view::npos) return {trigger, std::max<std::uint32_t>(1, trigger / 100), 0};
    if (key.find("Stick Multiplier") != std::string_view::npos) return {200, 5, 1};
    if (key.find("Squircling") != std::string_view::npos) return {20000, 500, 0};
    if (key == "Pressure Intensity Percent") return {100, 5, 2};
    if (key == "Pressure Intensity Deadzone") return {255, 5, 0};
    if (key.find("Vibration Motor Multiplier") != std::string_view::npos) return {200, 5, 2};
    if (key == "Vibration Threshold") return {255, 5, 0};
    if (key.starts_with("Color Value")) return {255, 5, 0};
    if (key == "LED battery indicator brightness") return {100, 5, 2};
    if (key.starts_with("Mouse Deadzone")) return {255, 5, 0};
    if (key.starts_with("Mouse Acceleration")) return {1000, 10, 1};
    if (key.find("Lerp Factor") != std::string_view::npos) return {100, 5, 1};
    return {255, 1, 0};
}

std::string format_number(std::uint32_t v, int style) {
    char text[32];
    if (style == 1) std::snprintf(text, sizeof text, "%.2f", v / 100.0);
    else if (style == 2) std::snprintf(text, sizeof text, "%u%%", v);
    else std::snprintf(text, sizeof text, "%u", v);
    return text;
}

std::string device_prefix_of(Handler h) {
    switch (h) {
    case Handler::ds3: return "DS3 Pad #";
    case Handler::ds4: return "DS4 Pad #";
    case Handler::dualsense: return "DualSense Pad #";
    case Handler::xinput: return "XInput Pad #";
    case Handler::mm: return "Joystick #";
    default: return {};
    }
}

constexpr std::array<Handler, 7> editable_handlers{Handler::null, Handler::keyboard, Handler::ds3, Handler::ds4, Handler::dualsense,
                                                   Handler::xinput, Handler::mm};

bool default_for_handler(const PlayerConfig& p) {
    PadConfig a = p.config, b = defaults_for(p.handler);
    a.vendor_id = b.vendor_id;
    a.product_id = b.product_id;
    return a == b && p.device == default_device(p.handler);
}

} // namespace

std::string display_binding(std::string_view mapping) {
    if (mapping.empty()) return "-";
    std::string out;
    for (const auto& combo : split_buttons(mapping)) {
        if (!out.empty()) out += ", ";
        for (std::size_t i = 0; i < combo.size(); ++i) out += (i ? " + " : "") + combo[i];
    }
    return out;
}

InputConfig SettingsPage::automatic_draft() const {
    // What automatic mode does now, written as an RPCS3 config: each slot's pad with its handler's defaults.
    InputConfig c;
    for (std::size_t p = 0; p < max_players; ++p) c.players[p].config = defaults_for(Handler::null);
    for (std::size_t slot = 0; slot < game_slots; ++slot) {
        const std::string source = pads_.slot_source(slot);
        auto& player = c.players[slot];
        Handler h = Handler::null;
        std::string device = "Null";
        if (source.starts_with("XInput slot ")) { h = Handler::xinput; device = "XInput Pad #" + std::to_string(std::atoi(source.c_str() + 12) + 1); }
        else if (source.starts_with("DS3 Pad #")) { h = Handler::ds3; device = source.substr(0, source.find(' ', 8)); }
        else if (source.starts_with("DS4 Pad #")) { h = Handler::ds4; device = source.substr(0, source.find(' ', 8)); }
        else if (source.starts_with("DualSense Pad #")) { h = Handler::dualsense; device = source.substr(0, source.find(' ', 14)); }
        player.handler = h;
        player.device = device;
        player.config = defaults_for(h);
        player.buddy_device = "";
    }
    return c;
}

void SettingsPage::open() {
    open_ = true;
    player_ = 0;
    selection_ = 0;
    stack_ = {Page::main};
    capture_.reset();
    discard_armed_ = false;
    status_.clear();
    // Config File choices: Automatic, the global profiles (Default first), the per-game config in use, New Profile.
    const auto& profile = pads_.profile();
    profile_choices_ = {"Automatic"};
    for (const auto& name : list_profiles(pads_.input_configs())) profile_choices_.push_back(name);
    std::string active = "Automatic";
    if (!pads_.automatic()) {
        active = profile.title_id.empty() ? profile.profile : profile.title_id + " (game)";
        if (std::find(profile_choices_.begin(), profile_choices_.end(), active) == profile_choices_.end()) profile_choices_.push_back(active);
    }
    profile_choices_.push_back("New Profile");
    profile_choice_ = static_cast<std::size_t>(std::find(profile_choices_.begin(), profile_choices_.end(), active) - profile_choices_.begin());
    draft_ = pads_.automatic() ? automatic_draft() : pads_.config();
    applied_ = draft_;
    build();
}

std::string SettingsPage::title() const {
    static constexpr const char* pages[] = {"Controller Settings", "Buttons", "Face Buttons", "D-Pad", "Shoulders", "Stick Directions",
                                            "Analog Limiter & Pressure", "Sticks", "Triggers & Vibration", "LEDs & Battery", "Mouse"};
    return std::string(pages[static_cast<std::size_t>(stack_.back())]) + " - Player " + std::to_string(player_ + 1);
}

bool SettingsPage::dirty() const { return write_input_config(draft_) != write_input_config(applied_); }

Handler SettingsPage::native_handler() const {
    const auto& p = current();
    return p.handler == Handler::sdl ? sdl_native_handler(p.device) : p.handler;
}

std::vector<std::string> SettingsPage::device_choices() const {
    const Handler h = current().handler;
    std::vector<std::string> out;
    if (h == Handler::null) return {"Null"};
    if (h == Handler::keyboard) return {"Keyboard"};
    if (const std::string prefix = device_prefix_of(h); !prefix.empty())
        for (int n = 1; n <= 4; ++n) out.push_back(prefix + std::to_string(n));
    if (std::find(out.begin(), out.end(), current().device) == out.end()) out.insert(out.begin(), current().device);
    return out;
}

void SettingsPage::set_handler(Handler handler) {
    // RPCS3 (PR #19289): the old handler's settings go into Saved Configurations, the new handler's come back from there or
    // start from its defaults.
    auto& p = current();
    if (handler == p.handler) return;
    if (p.handler != Handler::null) {
        yaml::Node& saved = p.saved_configurations ? *p.saved_configurations : p.saved_configurations.emplace();
        saved.is_map = true;
        if (!default_for_handler(p)) {
            yaml::Node& entry = saved.set(handler_name(p.handler));
            entry.items.clear();
            entry.set("Device") = yaml::Node::value(p.device);
            entry.set("Buddy Device") = yaml::Node::value(p.buddy_device);
            entry.set("Config") = pad_config_to_yaml(p.config);
        }
        if (saved.items.empty()) p.saved_configurations.reset();
    }
    p.handler = handler;
    p.unknown_handler.clear();
    p.config = defaults_for(handler);
    p.device = default_device(handler);
    if (p.saved_configurations)
        if (const auto* entry = p.saved_configurations->find(handler_name(handler))) {
            if (const auto* d = entry->find("Device")) p.device = d->scalar;
            if (const auto* c = entry->find("Config")) p.config = pad_config_from_yaml(handler, *c);
        }
}

void SettingsPage::build() {
    items_.clear();
    const Handler h = current().handler, native = native_handler();
    const auto add = [&](Kind kind, std::string key, std::string label, Page target = Page::main) { items_.push_back({kind, std::move(key), std::move(label), target}); };
    const auto bindings = [&](std::initializer_list<std::pair<const char*, const char*>> list) {
        for (const auto& [key, label] : list) add(Kind::binding, key, label);
    };
    switch (stack_.back()) {
    case Page::main:
        add(Kind::handler, {}, "Handler");
        add(Kind::device, {}, "Device");
        add(Kind::profile, {}, "Config File");
        add(Kind::page, {}, "Buttons", Page::buttons);
        add(Kind::page, {}, "Sticks", Page::sticks);
        add(Kind::page, {}, has_rumble(native) ? "Triggers & Vibration" : "Triggers", Page::triggers);
        if (h == Handler::keyboard) add(Kind::page, {}, "Mouse", Page::mouse);
        else add(Kind::page, {}, "LEDs & Battery", Page::leds);
        add(Kind::save, {}, "Save");
        add(Kind::defaults, {}, "Restore Defaults");
        break;
    case Page::buttons:
        add(Kind::page, {}, "Face Buttons", Page::face);
        add(Kind::page, {}, "D-Pad", Page::dpad);
        add(Kind::page, {}, "Shoulders", Page::shoulders);
        add(Kind::page, {}, "Stick Directions", Page::stick_directions);
        add(Kind::page, {}, "Analog Limiter & Pressure", Page::special);
        break;
    case Page::face: bindings({{"Cross", "Cross"}, {"Circle", "Circle"}, {"Square", "Square"}, {"Triangle", "Triangle"}, {"Start", "Start"},
                               {"Select", "Select"}, {"PS Button", "PS Button"}}); break;
    case Page::dpad: bindings({{"Up", "Up"}, {"Down", "Down"}, {"Left", "Left"}, {"Right", "Right"}}); break;
    case Page::shoulders: bindings({{"L1", "L1"}, {"L2", "L2"}, {"L3", "L3"}, {"R1", "R1"}, {"R2", "R2"}, {"R3", "R3"}}); break;
    case Page::stick_directions:
        bindings({{"Left Stick Up", "Left Stick Up"}, {"Left Stick Down", "Left Stick Down"}, {"Left Stick Left", "Left Stick Left"},
                  {"Left Stick Right", "Left Stick Right"}, {"Right Stick Up", "Right Stick Up"}, {"Right Stick Down", "Right Stick Down"},
                  {"Right Stick Left", "Right Stick Left"}, {"Right Stick Right", "Right Stick Right"}});
        break;
    case Page::special:
        add(Kind::binding, "Analog Limiter Button", "Analog Limiter");
        add(Kind::toggle, "Analog Limiter Toggle Mode", "Analog Limiter Toggle");
        if (native != Handler::ds3) {
            add(Kind::binding, "Pressure Intensity Button", "Pressure Sensitivity");
            add(Kind::number, "Pressure Intensity Percent", "Pressure Sensitivity Value");
            add(Kind::toggle, "Pressure Intensity Toggle Mode", "Pressure Sensitivity Toggle");
        }
        add(Kind::number, "Pressure Intensity Deadzone", "Pressure Sensitivity Deadzone");
        break;
    case Page::sticks:
        for (const char* key : {"Left Stick Deadzone", "Right Stick Deadzone", "Left Stick Anti-Deadzone", "Right Stick Anti-Deadzone",
                                "Left Stick Multiplier", "Right Stick Multiplier", "Left Pad Squircling Factor", "Right Pad Squircling Factor"})
            add(Kind::number, key, std::string(key) == "Left Pad Squircling Factor" ? "Left Stick Squircle" : std::string(key) == "Right Pad Squircling Factor" ? "Right Stick Squircle" : key);
        break;
    case Page::triggers:
        add(Kind::number, "Left Trigger Threshold", "L2 Threshold");
        add(Kind::number, "Right Trigger Threshold", "R2 Threshold");
        if (has_rumble(native)) {
            add(Kind::number, "Large Vibration Motor Multiplier", "Large Motor");
            add(Kind::number, "Small Vibration Motor Multiplier", "Small Motor");
            add(Kind::number, "Vibration Threshold", "Vibration Threshold");
            add(Kind::toggle, "Switch Vibration Motors", "Switch Motors");
        }
        break;
    case Page::leds:
        add(Kind::battery, {}, "Battery");
        if (native == Handler::ds4 || native == Handler::dualsense) {
            add(Kind::number, "Color Value R", "LED Red");
            add(Kind::number, "Color Value G", "LED Green");
            add(Kind::number, "Color Value B", "LED Blue");
            add(Kind::toggle, "Use LED as a battery indicator", "Battery Indicator");
            add(Kind::number, "LED battery indicator brightness", "Indicator Brightness");
        }
        if (has_leds(native)) add(Kind::toggle, "Blink LED when battery is below 20%", "Blink Below 20%");
        if (native == Handler::ds3 || native == Handler::dualsense) add(Kind::toggle, "Player LED enabled", "Player LED");
        break;
    case Page::mouse:
        add(Kind::mouse_mode, "Mouse Movement Mode", "Mouse Movement");
        for (const char* key : {"Mouse Deadzone X Axis", "Mouse Deadzone Y Axis", "Mouse Acceleration X Axis", "Mouse Acceleration Y Axis",
                                "Left Stick Lerp Factor", "Right Stick Lerp Factor"})
            add(Kind::number, key, key);
        break;
    }
    rows_.clear();
    for (const auto& item : items_) {
        Row row;
        row.label = item.label;
        row.value = value_of(item);
        row.description = description_of(item);
        switch (item.kind) {
        case Kind::page: row.widget = Widget::page; break;
        case Kind::save: case Kind::defaults: row.widget = Widget::action; break;
        case Kind::binding: row.widget = Widget::action; break;
        case Kind::battery: row.widget = Widget::info; break;
        default: row.widget = Widget::value; break;
        }
        if (item.kind == Kind::page) row.enabled = h != Handler::null && (item.target != Page::leds || has_leds(native));
        if (item.kind == Kind::binding) row.enabled = h != Handler::null;
        rows_.push_back(std::move(row));
    }
    if (selection_ >= static_cast<int>(rows_.size())) selection_ = 0;
}

std::string SettingsPage::value_of(const Item& item) const {
    auto& c = const_cast<PadConfig&>(current().config);
    switch (item.kind) {
    case Kind::handler: return current().unknown_handler.empty() ? std::string(handler_name(current().handler)) : current().unknown_handler;
    case Kind::device: return current().device;
    case Kind::profile: {
        if (profile_choice_ < profile_choices_.size()) return profile_choices_[profile_choice_];
        return "Automatic";
    }
    case Kind::binding:
        if (capture_ && capture_->key == item.key) return "[ Waiting " + std::to_string(static_cast<int>(capture_->remaining + 0.999)) + " ]";
        if (const auto* s = string_member(c, item.key)) return display_binding(*s);
        return "-";
    case Kind::number:
        if (const auto* n = number_member(c, item.key)) return format_number(*n, number_spec(item.key, native_handler()).style);
        return "-";
    case Kind::toggle:
        if (const auto* b = bool_member(c, item.key)) return *b ? "On" : "Off";
        return "-";
    case Kind::mouse_mode: return c.mouse_move_mode;
    case Kind::battery: {
        for (std::size_t slot = 0; slot < game_slots; ++slot)
            if (pads_.slot_source(slot).starts_with(current().device) && pads_.slot_battery(slot) >= 0)
                return std::to_string(pads_.slot_battery(slot)) + "%";
        return "-";
    }
    default: return "";
    }
}

std::string SettingsPage::description_of(const Item& item) const {
    switch (item.kind) {
    case Kind::handler: return "The pad type for this player (RPCS3's handlers). Null = no pad.";
    case Kind::device: return "Which pad of that type. PlayStation pads are numbered in the order they are found.";
    case Kind::profile: return "The RPCS3 config file in input_configs\\global. Automatic: Xbox pads as always, PlayStation pads with RPCS3's defaults.";
    case Kind::binding: return "A: press the input(s) to use (hold several for a combo). Y: add an alternative. X: clear.";
    case Kind::save: return "Writes the config file (RPCS3 format) and uses it now.";
    case Kind::defaults: return "Puts this player's settings back to the handler's defaults.";
    case Kind::battery: return "The pad's battery level, when the pad reports it.";
    case Kind::number:
        if (item.key.find("Deadzone") != std::string::npos && item.key.find("Stick") != std::string::npos)
            return "In the pad's own units (0 - " + std::to_string(thumb_max(native_handler())) + "). Inside it the stick ramps up to the anti-deadzone.";
        if (item.key.find("Anti-Deadzone") != std::string::npos) return "The smallest stick output past the deadzone (RPCS3 default: 13%).";
        if (item.key.find("Squircling") != std::string::npos) return "Pushes the stick's diagonals out to the corners. 0 = off.";
        if (item.key.find("Multiplier") != std::string::npos) return "Scales the stick (applied while the Analog Limiter is active; always when it is unbound).";
        return "";
    default: return "";
    }
}

SettingsPage::Result SettingsPage::select(int row) {
    discard_armed_ = false;
    if (capture_ || row < 0 || row >= static_cast<int>(items_.size()) || !rows_[static_cast<std::size_t>(row)].enabled) return Result::stay;
    const Item item = items_[static_cast<std::size_t>(row)];
    switch (item.kind) {
    case Kind::page:
        stack_.push_back(item.target);
        selection_ = 0;
        build();
        return Result::rebuild;
    case Kind::binding: return start_capture(item, false);
    case Kind::defaults:
        current().config = defaults_for(current().handler);
        status_ = "Player " + std::to_string(player_ + 1) + ": defaults restored (not saved yet).";
        build();
        return Result::refresh;
    case Kind::save: {
        std::string error, name = profile_choice_ < profile_choices_.size() ? profile_choices_[profile_choice_] : std::string("Automatic");
        if (name == "Automatic" && write_input_config(draft_) == write_input_config(automatic_draft())) {
            pads_.use_automatic();
            status_ = "Automatic mode: nothing to save.";
            applied_ = draft_;
            return Result::refresh;
        }
        if (name == "Automatic" || name == "New Profile") {
            std::set<std::string> taken;
            for (const auto& p : profile_choices_) taken.insert(p);
            name = "Default";
            for (int n = 2; taken.contains(name); ++n) name = "Profile " + std::to_string(n);
        }
        if (name.ends_with(" (game)")) name = pads_.profile().profile;
        for (auto& p : draft_.players) {
            if (p.handler == Handler::null) continue;
            if (p.config.vendor_id == 0 && p.config.product_id == 0 && p.config.device_class_type == 0) { // the dialog's PS3 Controller product
                p.config.vendor_id = 1356;
                p.config.product_id = 616;
            }
        }
        if (!pads_.apply(draft_, true, name, &error)) {
            status_ = "Could not save: " + error;
            return Result::refresh;
        }
        applied_ = draft_;
        profile_choices_.erase(std::remove(profile_choices_.begin(), profile_choices_.end(), "New Profile"), profile_choices_.end());
        if (std::find(profile_choices_.begin(), profile_choices_.end(), name) == profile_choices_.end()) profile_choices_.push_back(name);
        profile_choice_ = static_cast<std::size_t>(std::find(profile_choices_.begin(), profile_choices_.end(), name) - profile_choices_.begin());
        profile_choices_.push_back("New Profile");
        status_ = "Saved " + pads_.profile().file.string();
        build();
        return Result::refresh;
    }
    default: return Result::stay;
    }
}

SettingsPage::Result SettingsPage::change(int row, int dir) {
    discard_armed_ = false;
    if (capture_ || row < 0 || row >= static_cast<int>(items_.size()) || !rows_[static_cast<std::size_t>(row)].enabled) return Result::stay;
    const Item item = items_[static_cast<std::size_t>(row)];
    auto& c = current().config;
    const auto cycle = [&](std::size_t size, std::size_t index) { return (index + size + static_cast<std::size_t>(dir > 0 ? 1 : size - 1)) % size; };
    switch (item.kind) {
    case Kind::handler: {
        std::vector<Handler> list(editable_handlers.begin(), editable_handlers.end());
        if (std::find(list.begin(), list.end(), current().handler) == list.end()) list.push_back(current().handler);
        const auto at = static_cast<std::size_t>(std::find(list.begin(), list.end(), current().handler) - list.begin());
        set_handler(list[cycle(list.size(), at)]);
        build();
        return Result::rebuild;
    }
    case Kind::device: {
        const auto list = device_choices();
        const auto at = static_cast<std::size_t>(std::find(list.begin(), list.end(), current().device) - list.begin());
        current().device = list[cycle(list.size(), at % list.size())];
        break;
    }
    case Kind::profile: {
        if (profile_choices_.empty()) return Result::stay;
        profile_choice_ = cycle(profile_choices_.size(), profile_choice_);
        load_profile_choice();
        build();
        return Result::rebuild;
    }
    case Kind::number: {
        auto* n = number_member(c, item.key);
        if (!n) return Result::stay;
        const auto spec = number_spec(item.key, native_handler());
        const std::int64_t v = static_cast<std::int64_t>(*n) + static_cast<std::int64_t>(dir) * spec.step;
        *n = static_cast<std::uint32_t>(std::clamp<std::int64_t>(v, 0, spec.max));
        break;
    }
    case Kind::toggle:
        if (auto* b = bool_member(c, item.key)) *b = !*b;
        break;
    case Kind::mouse_mode: c.mouse_move_mode = c.mouse_move_mode == "Relative" ? "Absolute" : "Relative"; break;
    default: return Result::stay;
    }
    build();
    return Result::refresh;
}

void SettingsPage::load_profile_choice() {
    const std::string& name = profile_choices_[profile_choice_];
    if (name == "Automatic") { draft_ = automatic_draft(); status_ = "Automatic: Xbox pads as always, PlayStation pads with RPCS3's defaults."; return; }
    if (name == "New Profile") { status_ = "Save creates a new config file from these settings."; return; }
    std::filesystem::path file = pads_.input_configs() / "global" / (name + ".yml");
    if (name.ends_with(" (game)") || (name == pads_.profile().profile && !std::filesystem::exists(file))) file = pads_.profile().file;
    std::ifstream in(file, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    std::string error;
    if (auto parsed = parse_input_config(text.str(), &error)) { draft_ = std::move(*parsed); status_ = "Loaded " + file.string(); }
    else status_ = "Could not read " + file.string() + ": " + error;
}

SettingsPage::Result SettingsPage::clear(int row) {
    discard_armed_ = false;
    if (capture_ || row < 0 || row >= static_cast<int>(items_.size()) || items_[static_cast<std::size_t>(row)].kind != Kind::binding) return Result::stay;
    if (auto* s = string_member(current().config, items_[static_cast<std::size_t>(row)].key)) s->clear();
    build();
    return Result::refresh;
}

SettingsPage::Result SettingsPage::alternative(int row) {
    discard_armed_ = false;
    if (capture_ || row < 0 || row >= static_cast<int>(items_.size()) || items_[static_cast<std::size_t>(row)].kind != Kind::binding) return Result::stay;
    return start_capture(items_[static_cast<std::size_t>(row)], true);
}

SettingsPage::Result SettingsPage::switch_player(int dir) {
    if (capture_) return Result::stay;
    player_ = (player_ + (dir > 0 ? 1 : 3)) % 4;
    stack_ = {Page::main};
    selection_ = 0;
    build();
    return Result::rebuild;
}

SettingsPage::Result SettingsPage::back() {
    if (capture_) return Result::stay;
    if (stack_.size() > 1) {
        stack_.pop_back();
        selection_ = 0;
        build();
        return Result::rebuild;
    }
    if (dirty() && !discard_armed_) {
        discard_armed_ = true;
        status_ = "Unsaved changes: B again to leave without saving, or Save.";
        return Result::refresh;
    }
    open_ = false;
    return Result::close;
}

SettingsPage::Result SettingsPage::start_capture(const Item& item, bool alt) {
    const Handler h = native_handler();
    if (current().handler == Handler::sdl) {
        status_ = "SDL configs are edited in RPCS3; switch the handler to the pad's own type to bind here.";
        return Result::refresh;
    }
    if (h == Handler::null || key_table(h).keys.empty()) {
        status_ = "Choose a handler and device first.";
        return Result::refresh;
    }
    capture_ = Capture{item.key, alt};
    status_ = "Press the input(s) on " + current().device + " (hold several for a combo).";
    build();
    return Result::refresh;
}

void SettingsPage::finish_capture() {
    if (!capture_) return;
    auto* s = string_member(current().config, capture_->key);
    if (s && !capture_->held.empty()) {
        auto combos = capture_->alternative ? split_buttons(*s) : std::vector<std::vector<std::string>>{};
        combos.push_back(capture_->held);
        *s = join_buttons(std::move(combos));
        status_ = capture_->key + ": " + display_binding(*s);
    }
    capture_.reset();
    build();
}

SettingsPage::Result SettingsPage::update(double seconds) {
    if (!capture_) return Result::stay;
    const Handler h = native_handler();
    const auto& table = key_table(h);
    const auto values = pads_.raw_values(h, current().device);
    capture_->remaining -= seconds;
    if (capture_->remaining <= 0.0) {
        status_ = "No input: binding unchanged.";
        capture_.reset();
        build();
        return Result::refresh;
    }
    std::vector<std::string> pressed;
    for (std::size_t i = 1; i < table.keys.size() && i < values.size(); ++i) {
        const auto& key = table.keys[i];
        std::uint32_t threshold = 0;
        if (key.kind == KeyKind::left_stick || key.kind == KeyKind::right_stick) threshold = table.thumb_max / 2;
        else if (key.kind == KeyKind::left_trigger || key.kind == KeyKind::right_trigger) threshold = table.trigger_max / 2;
        else if (h == Handler::mm && key.native >= mm_key::axis && key.native < mm_key::pov) threshold = 127;
        if (h == Handler::keyboard && key.native >= keyboard_unsupported) continue;
        if (values[i] > threshold) pressed.emplace_back(key.name);
    }
    if (!capture_->armed) {
        if (pressed.empty()) capture_->armed = true; // wait until the A press that started the capture is released
    } else if (!pressed.empty()) {
        for (auto& name : pressed)
            if (std::find(capture_->held.begin(), capture_->held.end(), name) == capture_->held.end()) capture_->held.push_back(name);
    } else if (!capture_->held.empty()) {
        finish_capture();
        return Result::refresh;
    }
    const int shown = static_cast<int>(capture_->remaining + 0.999);
    if (shown != capture_->shown) {
        capture_->shown = shown;
        build();
        return Result::refresh;
    }
    return Result::stay;
}

} // namespace skate3::input::pad
