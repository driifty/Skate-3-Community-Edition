// HOST input: RPCS3 pad mapping. See include/skate3/input/pad_mapping.hpp and research/RPCS3_INPUT_CONFIG.md section 5
// (formulas RECOVERED from RPCS3 master 47599599 PadHandler.cpp / pad_thread.cpp, reimplemented).
#include "skate3/input/pad_mapping.hpp"

#include "skate3/input/ps_pads.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>

namespace skate3::input::pad {
namespace {

KeyKind ps_kind(ps::Key key) {
    switch (key) {
    case ps::l2: return KeyKind::left_trigger;
    case ps::r2: return KeyKind::right_trigger;
    case ps::ls_x_neg: case ps::ls_x_pos: case ps::ls_y_pos: case ps::ls_y_neg: return KeyKind::left_stick;
    case ps::rs_x_neg: case ps::rs_x_pos: case ps::rs_y_pos: case ps::rs_y_neg: return KeyKind::right_stick;
    default: return KeyKind::button;
    }
}

KeyTable ps_table(Handler handler, ps::Model model) {
    KeyTable t;
    t.handler = handler;
    for (const auto& [key, name] : ps::button_names(model)) t.keys.push_back({name, ps_kind(key), key});
    return t;
}

KeyTable xinput_table() {
    using namespace xinput_key;
    KeyTable t;
    t.handler = Handler::xinput;
    t.thumb_max = 32767;
    const KeyKind B = KeyKind::button, LT = KeyKind::left_trigger, RT = KeyKind::right_trigger, LS = KeyKind::left_stick, RS = KeyKind::right_stick;
    t.keys = {{"", B, none}, {"A", B, a}, {"B", B, b}, {"X", B, x}, {"Y", B, y}, {"Left", B, left}, {"Right", B, right}, {"Up", B, up},
              {"Down", B, down}, {"LB", B, lb}, {"RB", B, rb}, {"Back", B, back}, {"Start", B, start}, {"LS", B, ls}, {"RS", B, rs},
              {"Guide", B, guide}, {"LT", LT, lt}, {"RT", RT, rt}, {"LT+", LT, lt_pos}, {"LT-", LT, lt_neg}, {"RT+", RT, rt_pos},
              {"RT-", RT, rt_neg}, {"LS X-", LS, lsx_neg}, {"LS X+", LS, lsx_pos}, {"LS Y+", LS, lsy_pos}, {"LS Y-", LS, lsy_neg},
              {"RS X-", RS, rsx_neg}, {"RS X+", RS, rsx_pos}, {"RS Y+", RS, rsy_pos}, {"RS Y-", RS, rsy_neg}};
    return t;
}

KeyTable mm_table() {
    KeyTable t;
    t.handler = Handler::mm;
    t.kinds_from_config = true;
    static std::vector<std::string> names; // the KeyDef names point into this
    if (names.empty()) {
        for (int b = 1; b <= 32; ++b) names.push_back("Button " + std::to_string(b));
        for (const char* axis : {"X", "Y", "Z", "R", "U", "V"}) {
            names.push_back(std::string(axis) + "+");
            names.push_back(std::string(axis) + "-");
        }
        for (const char* pov : {"POV Up", "POV Right", "POV Down", "POV Left"}) names.emplace_back(pov);
    }
    t.keys.push_back({"", KeyKind::button, 0});
    for (std::uint32_t b = 0; b < 32; ++b) t.keys.push_back({names[b], KeyKind::button, mm_key::button + b});
    for (std::uint32_t a = 0; a < 12; ++a) t.keys.push_back({names[32 + a], KeyKind::button, mm_key::axis + a}); // a = axis * 2 + negative
    for (std::uint32_t p = 0; p < 4; ++p) t.keys.push_back({names[44 + p], KeyKind::button, mm_key::pov + p});
    return t;
}

// Qt's key names (QKeySequence NativeText on Windows, as RPCS3 writes them) -> Windows virtual-key codes; aliases accept
// the long spellings too.
KeyTable keyboard_table() {
    KeyTable t;
    t.handler = Handler::keyboard;
    static std::vector<std::pair<std::string, std::uint32_t>> named;
    if (named.empty()) {
        for (char c = 'A'; c <= 'Z'; ++c) named.emplace_back(std::string(1, c), static_cast<std::uint32_t>(c));
        for (char c = '0'; c <= '9'; ++c) named.emplace_back(std::string(1, c), static_cast<std::uint32_t>(c));
        for (int f = 1; f <= 24; ++f) named.emplace_back("F" + std::to_string(f), static_cast<std::uint32_t>(0x70 + f - 1));
        for (int n = 0; n <= 9; ++n) named.emplace_back("Num+" + std::to_string(n), static_cast<std::uint32_t>(0x60 + n));
        const std::pair<const char*, std::uint32_t> rest[] = {
            {"Left", 0x25}, {"Up", 0x26}, {"Right", 0x27}, {"Down", 0x28}, {"Space", 0x20}, {"Return", 0x0D}, {"Enter", 0x0D},
            {"Backspace", 0x08}, {"Tab", 0x09}, {"Esc", 0x1B}, {"Escape", 0x1B}, {"Ins", 0x2D}, {"Insert", 0x2D}, {"Del", 0x2E},
            {"Delete", 0x2E}, {"Home", 0x24}, {"End", 0x23}, {"PgUp", 0x21}, {"Page Up", 0x21}, {"PgDown", 0x22}, {"Page Down", 0x22},
            {"CapsLock", 0x14}, {"Caps Lock", 0x14}, {"NumLock", 0x90}, {"ScrollLock", 0x91}, {"Pause", 0x13}, {"Print", 0x2C},
            {"Shift", 0x10}, {"Ctrl", 0x11}, {"Alt", 0x12}, {"AltGr", 0xA5}, {"Meta", 0x5B}, {"Shift Left", 0xA0}, {"Shift Right", 0xA1},
            {"Ctrl Left", 0xA2}, {"Ctrl Right", 0xA3}, {"Alt Left", 0xA4}, {"Alt Right", 0xA5}, {"Meta Left", 0x5B}, {"Meta Right", 0x5C},
            {"Menu", 0x5D}, {"Num+*", 0x6A}, {"Num++", 0x6B}, {"Num+-", 0x6D}, {"Num+.", 0x6E}, {"Num+,", 0x6E}, {"Num+/", 0x6F},
            {"Num+Enter", 0x0D}, {"Num+Ins", 0x60}, {"Num+End", 0x61}, {"Num+Down", 0x62}, {"Num+PgDown", 0x63}, {"Num+Left", 0x64},
            {"Num+Clear", 0x65}, {"Num+Right", 0x66}, {"Num+Home", 0x67}, {"Num+Up", 0x68}, {"Num+PgUp", 0x69}, {"Num+Del", 0x6E},
            {";", 0xBA}, {"=", 0xBB}, {",", 0xBC}, {"-", 0xBD}, {".", 0xBE}, {"/", 0xBF}, {"`", 0xC0}, {"[", 0xDB}, {"\\", 0xDC},
            {"]", 0xDD}, {"'", 0xDE}, {"#", 0xDE},
            {"Mouse Left", 0x01}, {"Mouse Right", 0x02}, {"Mouse Middle", 0x04}, {"Mouse Back", 0x05}, {"Mouse Fwd", 0x06},
            {"Mouse MLeft", keyboard_unsupported}, {"Mouse MRight", keyboard_unsupported}, {"Mouse MUp", keyboard_unsupported},
            {"Mouse MDown", keyboard_unsupported}, {"Wheel Up", keyboard_unsupported}, {"Wheel Down", keyboard_unsupported},
            {"Wheel Left", keyboard_unsupported}, {"Wheel Right", keyboard_unsupported}};
        for (const auto& [name, vk] : rest) named.emplace_back(name, vk);
    }
    t.keys.push_back({"", KeyKind::button, 0});
    for (const auto& [name, vk] : named) t.keys.push_back({name, KeyKind::button, vk});
    return t;
}

std::uint16_t clamp255(float v) { return static_cast<std::uint16_t>(std::clamp(v, 0.f, 255.f)); }

std::uint16_t normalize_trigger(const KeyTable& t, std::uint16_t value, std::uint32_t threshold) {
    if (value <= threshold || threshold >= t.trigger_max) return 0;
    const float minimum = static_cast<float>(t.trigger_min > threshold ? t.trigger_min : threshold);
    return scaled_input(value, minimum, static_cast<float>(t.trigger_max));
}

std::uint16_t normalize_stick_input(const KeyTable& t, std::uint16_t raw, std::uint32_t threshold, std::uint32_t multiplier, bool ignore_threshold) {
    const std::int64_t scaled = static_cast<std::int64_t>(multiplier) * raw / 100;
    return scaled_input(static_cast<float>(scaled), 0.f, static_cast<float>(t.thumb_max), ignore_threshold ? 0.f : static_cast<float>(threshold));
}

// RPCS3's keyboard lerp: toward the target, rounding toward it so small factors never stall; factor >= 1 jumps.
float lerp_toward(float current, float target, float factor) {
    if (factor >= 1.f) return target;
    const float v = current + (target - current) * factor;
    return target > current ? std::min(target, std::ceil(v)) : std::max(target, std::floor(v));
}

const std::map<std::string, std::string, std::less<>>& sdl_names(Handler native) {
    static const std::map<std::string, std::string, std::less<>> ps4{
        {"South", "Cross"}, {"East", "Circle"}, {"West", "Square"}, {"North", "Triangle"}, {"Left", "Left"}, {"Right", "Right"},
        {"Up", "Up"}, {"Down", "Down"}, {"LB", "L1"}, {"RB", "R1"}, {"LT", "L2"}, {"RT", "R2"}, {"LS", "L3"}, {"RS", "R3"},
        {"Start", "Options"}, {"Back", "Share"}, {"Guide", "PS Button"}, {"Touchpad", "Touch Pad"}, {"Touch Left", "Touch Left"},
        {"Touch Right", "Touch Right"}, {"Touch Up", "Touch Up"}, {"Touch Down", "Touch Down"}};
    static const std::map<std::string, std::string, std::less<>> ps5 = [] {
        auto m = ps4;
        m["Misc 1"] = "Mic";
        m["L Paddle 1"] = "LB";
        m["R Paddle 1"] = "RB";
        return m;
    }();
    static const std::map<std::string, std::string, std::less<>> ps3{
        {"South", "Cross"}, {"East", "Circle"}, {"West", "Square"}, {"North", "Triangle"}, {"Left", "Left"}, {"Right", "Right"},
        {"Up", "Up"}, {"Down", "Down"}, {"LB", "L1"}, {"RB", "R1"}, {"LT", "L2"}, {"RT", "R2"}, {"LS", "L3"}, {"RS", "R3"},
        {"Start", "Start"}, {"Back", "Select"}, {"Guide", "PS Button"}};
    static const std::map<std::string, std::string, std::less<>> xbox{
        {"South", "A"}, {"East", "B"}, {"West", "X"}, {"North", "Y"}, {"Left", "Left"}, {"Right", "Right"}, {"Up", "Up"},
        {"Down", "Down"}, {"LB", "LB"}, {"RB", "RB"}, {"LT", "LT"}, {"RT", "RT"}, {"LS", "LS"}, {"RS", "RS"}, {"Start", "Start"},
        {"Back", "Back"}, {"Guide", "Guide"}};
    switch (native) {
    case Handler::dualsense: return ps5;
    case Handler::ds4: return ps4;
    case Handler::ds3: return ps3;
    default: return xbox;
    }
}

} // namespace

std::uint16_t scaled_input(float raw, float minimum, float maximum, float deadzone, float range) {
    if (deadzone > 0.f && deadzone > minimum) minimum = deadzone; // start smoothly at 0 past the deadzone
    if (maximum <= minimum) return 0;
    const float v = (std::clamp(raw, minimum, maximum) - minimum) / (maximum - minimum);
    return static_cast<std::uint16_t>(range * v);
}

std::pair<std::uint16_t, std::uint16_t> normalize_stick_deadzone(int in_x, int in_y, std::uint32_t deadzone, std::uint32_t anti_deadzone,
                                                                 std::uint32_t thumb) {
    float x = static_cast<float>(in_x) / 255.f, y = static_cast<float>(in_y) / 255.f;
    const float magnitude = std::min(std::sqrt(x * x + y * y), 1.f);
    if (magnitude > 0.f) {
        const float dz = static_cast<float>(deadzone) / static_cast<float>(thumb);
        const float adz = static_cast<float>(anti_deadzone) / static_cast<float>(thumb);
        float position;
        if (dz <= 0.f || magnitude > dz) position = std::lerp(adz, 1.f, (magnitude - dz) / (1.f - dz));
        else position = std::lerp(0.f, adz, magnitude / dz);
        const float scale = position / magnitude;
        x *= scale;
        y *= scale;
    }
    // An anti-deadzone above the handler's thumb maximum (a value from another handler's scale in the yml: the reader allows up to
    // 1000000) scales past 1: clamp before the cast (a negative float to an unsigned integer is undefined; 255 - ly would wrap).
    const auto axis = [](float v) { return static_cast<std::uint16_t>(std::clamp((v + 1.0) * (255.0 / 2.0), 0.0, 255.0)); };
    return {axis(x), axis(y)};
}

std::pair<std::uint16_t, std::uint16_t> convert_to_squircle_point(std::uint16_t in_x, std::uint16_t in_y, std::uint32_t factor) {
    const float x = (static_cast<float>(in_x) - 127.5f) / 127.5f, y = (static_cast<float>(in_y) - 127.5f) / 127.5f;
    const float angle = std::atan2(y, x);
    const float distance = std::min(1.f, std::sqrt(x * x + y * y));
    const float length = (1.f + std::pow(std::sin(2.f * angle), 2.f) / (static_cast<float>(factor) / 1000.f)) * distance;
    const auto out = [](float v) { return clamp255(std::round((v + 1.f) * 127.5f)); };
    return {out(length * std::cos(angle)), out(length * std::sin(angle))};
}

std::pair<std::uint8_t, std::uint8_t> vibration(const PadConfig& c, std::uint8_t large, std::uint8_t small) {
    const auto adjust = [&](std::uint8_t v, std::uint32_t multiplier) -> std::uint8_t {
        const std::uint32_t t = c.vibration_threshold;
        const float scaled = v <= t || t >= 255 ? 0.f : 255.f * static_cast<float>(v - t) / static_cast<float>(255 - t);
        return static_cast<std::uint8_t>(std::clamp(scaled * static_cast<float>(multiplier) / 100.f, 0.f, 255.f));
    };
    small = small ? 255 : 0; // the PS3's small motor is on / off
    if (c.switch_vibration_motors) std::swap(large, small);
    return {adjust(large, c.multiplier_vibration_motor_large), adjust(small, c.multiplier_vibration_motor_small)};
}

XboxPad to_xbox(const Ps3Pad& pad) {
    XboxPad out;
    const auto held = [&](Ps3Button b) { return (pad.pressed >> static_cast<unsigned>(b)) & 1u; };
    const std::pair<Ps3Button, std::uint16_t> bits[] = {
        {Ps3Button::up, xbox::dpad_up}, {Ps3Button::down, xbox::dpad_down}, {Ps3Button::left, xbox::dpad_left},
        {Ps3Button::right, xbox::dpad_right}, {Ps3Button::start, xbox::start}, {Ps3Button::select, xbox::back},
        {Ps3Button::l3, xbox::left_thumb}, {Ps3Button::r3, xbox::right_thumb}, {Ps3Button::l1, xbox::left_shoulder},
        {Ps3Button::r1, xbox::right_shoulder}, {Ps3Button::ps, xbox::guide}, {Ps3Button::cross, xbox::a},
        {Ps3Button::circle, xbox::b}, {Ps3Button::square, xbox::x}, {Ps3Button::triangle, xbox::y}};
    for (const auto& [b, bit] : bits)
        if (held(b)) out.buttons |= bit;
    out.left_trigger = held(Ps3Button::l2) ? pad[Ps3Button::l2] : 0;
    out.right_trigger = held(Ps3Button::r2) ? pad[Ps3Button::r2] : 0;
    // 0..255 -> -32768..32767; Y flips (the PS3's 0 is up, XInput's +Y is up). RPCS3's centred stick reads 127
    // ((0 + 255) / 2 truncated) and a keyboard's reads 128, so both are 0.
    const auto axis = [](int v) { return v >= 128 ? (v - 128) * 32767 / 127 : (v - 127) * 32768 / 127; };
    const auto y_axis = [&](int v) { return static_cast<std::int16_t>(std::clamp(-axis(v), -32768, 32767)); };
    out.left_x = static_cast<std::int16_t>(axis(pad.lx));
    out.left_y = y_axis(pad.ly);
    out.right_x = static_cast<std::int16_t>(axis(pad.rx));
    out.right_y = y_axis(pad.ry);
    return out;
}

const KeyTable& key_table(Handler handler) {
    static const KeyTable ds3 = ps_table(Handler::ds3, ps::Model::ds3), ds4 = ps_table(Handler::ds4, ps::Model::ds4),
                          dualsense = ps_table(Handler::dualsense, ps::Model::dualsense), xinput = xinput_table(), mm = mm_table(),
                          keyboard = keyboard_table(), empty{};
    switch (handler) {
    case Handler::ds3: return ds3;
    case Handler::ds4: return ds4;
    case Handler::dualsense: return dualsense;
    case Handler::xinput: return xinput;
    case Handler::mm: return mm;
    case Handler::keyboard: return keyboard;
    default: return empty;
    }
}

int find_key(const KeyTable& table, std::string_view name) {
    if (name.empty()) return -1;
    for (std::size_t i = 1; i < table.keys.size(); ++i)
        if (table.keys[i].name == name) return static_cast<int>(i);
    return -1;
}

Handler sdl_native_handler(std::string_view device) {
    std::string lower(device);
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (lower.find("ps5") != std::string::npos || lower.find("dualsense") != std::string::npos) return Handler::dualsense;
    if (lower.find("ps4") != std::string::npos || lower.find("dualshock 4") != std::string::npos) return Handler::ds4;
    if (lower.find("ps3") != std::string::npos || lower.find("dualshock 3") != std::string::npos) return Handler::ds3;
    return Handler::xinput;
}

PadConfig translate_sdl_config(const PadConfig& sdl, Handler native) {
    PadConfig out = sdl;
    const auto& names = sdl_names(native);
    for (const auto& field : pad_fields()) {
        if (!field.is_button) continue;
        auto* member = std::get_if<std::string PadConfig::*>(&field.member);
        if (!member) continue;
        auto combos = split_buttons(sdl.*(*member));
        std::vector<std::vector<std::string>> mapped;
        for (auto& combo : combos) {
            std::vector<std::string> names_out;
            bool complete = true;
            for (const auto& name : combo) {
                if (name.starts_with("LS ") || name.starts_with("RS ")) { names_out.push_back(name); continue; }
                const auto it = names.find(name);
                if (it == names.end()) { complete = false; break; }
                names_out.push_back(it->second);
            }
            if (complete && !names_out.empty()) mapped.push_back(std::move(names_out));
        }
        out.*(*member) = join_buttons(std::move(mapped));
    }
    const double stick = static_cast<double>(thumb_max(native)) / 32767.0, trigger = static_cast<double>(trigger_max(native)) / 32767.0;
    const auto scale = [](std::uint32_t v, double s) { return static_cast<std::uint32_t>(std::lround(v * s)); };
    out.lstickdeadzone = scale(sdl.lstickdeadzone, stick);
    out.rstickdeadzone = scale(sdl.rstickdeadzone, stick);
    out.lstick_anti_deadzone = scale(sdl.lstick_anti_deadzone, stick);
    out.rstick_anti_deadzone = scale(sdl.rstick_anti_deadzone, stick);
    out.ltriggerthreshold = scale(sdl.ltriggerthreshold, trigger);
    out.rtriggerthreshold = scale(sdl.rtriggerthreshold, trigger);
    return out;
}

Mapper::Mapper(Handler handler, const PadConfig& config, std::vector<std::string>* warnings)
    : handler_(handler), table_(&key_table(handler)), config_(config) {
    kinds_.resize(table_->keys.size());
    for (std::size_t i = 0; i < table_->keys.size(); ++i) kinds_[i] = table_->keys[i].kind;
    const auto compile = [&](const std::string& mapping, std::string_view what) {
        Combos combos;
        for (const auto& combo : split_buttons(mapping)) {
            std::vector<int> keys;
            for (const auto& name : combo) {
                const int key = find_key(*table_, name);
                if (key < 0) {
                    if (warnings) warnings->push_back(std::string(what) + ": \"" + name + "\" is not a " + std::string(handler_name(handler)) + " input");
                    keys.clear();
                    break;
                }
                if (table_->keys[static_cast<std::size_t>(key)].native == keyboard_unsupported && warnings)
                    warnings->push_back(std::string(what) + ": \"" + name + "\" (mouse movement / wheel) is not supported here");
                keys.push_back(key);
            }
            if (!keys.empty()) combos.push_back(std::move(keys));
        }
        return combos;
    };
    const std::pair<Ps3Button, const std::string*> buttons[] = {
        {Ps3Button::start, &config_.start}, {Ps3Button::select, &config_.select}, {Ps3Button::ps, &config_.ps},
        {Ps3Button::square, &config_.square}, {Ps3Button::cross, &config_.cross}, {Ps3Button::circle, &config_.circle},
        {Ps3Button::triangle, &config_.triangle}, {Ps3Button::left, &config_.left}, {Ps3Button::down, &config_.down},
        {Ps3Button::right, &config_.right}, {Ps3Button::up, &config_.up}, {Ps3Button::r1, &config_.r1}, {Ps3Button::r2, &config_.r2},
        {Ps3Button::r3, &config_.r3}, {Ps3Button::l1, &config_.l1}, {Ps3Button::l2, &config_.l2}, {Ps3Button::l3, &config_.l3}};
    static constexpr std::string_view button_keys[] = {"Start", "Select", "PS Button", "Square", "Cross", "Circle", "Triangle", "Left", "Down",
                                                       "Right", "Up", "R1", "R2", "R3", "L1", "L2", "L3"};
    for (const auto& [b, mapping] : buttons) buttons_[static_cast<std::size_t>(b)] = compile(*mapping, button_keys[static_cast<std::size_t>(b)]);
    const std::string* sticks[] = {&config_.ls_left, &config_.ls_right, &config_.ls_down, &config_.ls_up,
                                   &config_.rs_left, &config_.rs_right, &config_.rs_down, &config_.rs_up};
    static constexpr std::string_view stick_keys[] = {"Left Stick Left", "Left Stick Right", "Left Stick Down", "Left Stick Up",
                                                      "Right Stick Left", "Right Stick Right", "Right Stick Down", "Right Stick Up"};
    for (std::size_t i = 0; i < 8; ++i) sticks_[i] = compile(*sticks[i], stick_keys[i]);
    limiter_ = compile(config_.analog_limiter_button, "Analog Limiter Button");
    pressure_ = compile(config_.pressure_intensity_button, "Pressure Intensity Button");
    if (table_->kinds_from_config) {
        // MMJoystick: what the config binds to L2 / R2 is a trigger, to a stick direction a stick axis (RPCS3 asks the handler
        // with the bound codes).
        const auto mark = [&](const Combos& combos, KeyKind kind) {
            for (const auto& combo : combos)
                for (const int key : combo) kinds_[static_cast<std::size_t>(key)] = kind;
        };
        for (std::size_t i = 0; i < 4; ++i) mark(sticks_[i], KeyKind::left_stick);
        for (std::size_t i = 4; i < 8; ++i) mark(sticks_[i], KeyKind::right_stick);
        mark(buttons_[static_cast<std::size_t>(Ps3Button::l2)], KeyKind::left_trigger);
        mark(buttons_[static_cast<std::size_t>(Ps3Button::r2)], KeyKind::right_trigger);
    }
}

Mapper::Translated Mapper::translate(int key, std::uint16_t raw, bool ignore_threshold) const {
    const KeyTable& t = *table_;
    switch (kinds_[static_cast<std::size_t>(key)]) {
    case KeyKind::left_trigger: return {raw > config_.ltriggerthreshold, normalize_trigger(t, raw, config_.ltriggerthreshold)};
    case KeyKind::right_trigger: return {raw > config_.rtriggerthreshold, normalize_trigger(t, raw, config_.rtriggerthreshold)};
    case KeyKind::left_stick: {
        const std::uint32_t multiplier = limiter_active_ ? config_.lstickmultiplier : 100;
        return {raw > (ignore_threshold ? 0u : config_.lstickdeadzone), normalize_stick_input(t, raw, config_.lstickdeadzone, multiplier, ignore_threshold)};
    }
    case KeyKind::right_stick: {
        const std::uint32_t multiplier = limiter_active_ ? config_.rstickmultiplier : 100;
        return {raw > (ignore_threshold ? 0u : config_.rstickdeadzone), normalize_stick_input(t, raw, config_.rstickdeadzone, multiplier, ignore_threshold)};
    }
    case KeyKind::button: break;
    }
    return {raw > 0, raw};
}

Mapper::Translated Mapper::evaluate(const Combos& combos, std::span<const std::uint16_t> values, bool ignore_threshold, bool pressure_modifiers) const {
    Translated best;
    for (const auto& combo : combos) {
        bool all = true;
        std::uint16_t lowest = 0xFFFF;
        for (const int key : combo) {
            const std::uint16_t raw = static_cast<std::size_t>(key) < values.size() ? values[static_cast<std::size_t>(key)] : 0;
            Translated t = translate(key, raw, ignore_threshold);
            if (!t.pressed) { all = false; break; }
            if (pressure_modifiers) {
                const KeyKind kind = kinds_[static_cast<std::size_t>(key)];
                const bool trigger = kind == KeyKind::left_trigger || kind == KeyKind::right_trigger;
                if (pressure_active_) {
                    t.value = static_cast<std::uint16_t>(config_.pressure_intensity * 255 / 100);
                } else if (config_.pressure_intensity_deadzone > 0 && !trigger) {
                    const std::uint32_t d = config_.pressure_intensity_deadzone;
                    t.value = t.value <= d || d >= 255 ? 0 : static_cast<std::uint16_t>(255 * (t.value - d) / (255 - d));
                }
            }
            lowest = std::min(lowest, t.value);
        }
        if (!all || combo.empty()) continue;
        if (!best.pressed || lowest > best.value) best = {true, lowest};
    }
    return best;
}

bool Mapper::special(const Combos& combos, std::span<const std::uint16_t> values, bool toggle, bool& previous, bool& toggled, bool unbound) const {
    if (combos.empty()) return unbound;
    const bool pressed = evaluate(combos, values, false, false).pressed;
    if (!toggle) return pressed;
    if (pressed && !previous) toggled = !toggled;
    previous = pressed;
    return toggled;
}

Ps3Pad Mapper::update(std::span<const std::uint16_t> values, double seconds) {
    Ps3Pad pad;
    if (!table_ || table_->keys.empty()) return pad;
    // Analog limiter: active while held / toggled; an unbound limiter is always active (pad_types.cpp). Pressure intensity:
    // only while its button is held / toggled.
    limiter_active_ = special(limiter_, values, config_.analog_limiter_toggle_mode, limiter_previous_, limiter_toggled_, true);
    pressure_active_ = handler_ != Handler::ds3 &&
                       special(pressure_, values, config_.pressure_intensity_toggle_mode, pressure_previous_, pressure_toggled_, false);
    std::array<Translated, ps3_button_count> buttons{};
    for (std::size_t b = 0; b < ps3_button_count; ++b) buttons[b] = evaluate(buttons_[b], values, false, true);
    std::array<int, 4> sides{};
    for (std::size_t i = 0; i < 4; ++i) {
        const Translated low = evaluate(sticks_[2 * i], values, true, false), high = evaluate(sticks_[2 * i + 1], values, true, false);
        sides[i] = (high.pressed ? high.value : 0) - (low.pressed ? low.value : 0);
    }
    std::uint16_t lx, ly, rx, ry;
    if (handler_ == Handler::keyboard) {
        // Keyboard: sticks are 128 + max - min, eased by the lerp factors in RPCS3's 10 ms update steps; buttons and triggers
        // eased by the analog button / trigger lerp factors.
        keyboard_time_ += seconds;
        int steps = static_cast<int>(keyboard_time_ / 0.010);
        keyboard_time_ -= steps * 0.010;
        steps = std::clamp(steps, 0, 100);
        const float stick_factor[4] = {config_.l_stick_lerp_factor / 100.f, config_.l_stick_lerp_factor / 100.f, config_.r_stick_lerp_factor / 100.f,
                                       config_.r_stick_lerp_factor / 100.f};
        for (std::size_t i = 0; i < 4; ++i) {
            const float target = static_cast<float>(std::clamp(128 + sides[i], 0, 255));
            for (int s = 0; s < steps; ++s) keyboard_sticks_[i] = lerp_toward(keyboard_sticks_[i], target, stick_factor[i]);
        }
        for (std::size_t b = 0; b < ps3_button_count; ++b) {
            const bool trigger = b == static_cast<std::size_t>(Ps3Button::l2) || b == static_cast<std::size_t>(Ps3Button::r2);
            const float factor = (trigger ? config_.trigger_lerp_factor : config_.analog_lerp_factor) / 100.f;
            const float target = buttons[b].pressed ? buttons[b].value : 0.f;
            for (int s = 0; s < steps; ++s) keyboard_buttons_[b] = lerp_toward(keyboard_buttons_[b], target, factor);
            buttons[b].value = static_cast<std::uint16_t>(keyboard_buttons_[b]);
            buttons[b].pressed = buttons[b].pressed || buttons[b].value > 0;
        }
        lx = static_cast<std::uint16_t>(keyboard_sticks_[0]);
        ly = static_cast<std::uint16_t>(keyboard_sticks_[1]);
        rx = static_cast<std::uint16_t>(keyboard_sticks_[2]);
        ry = static_cast<std::uint16_t>(keyboard_sticks_[3]);
    } else {
        std::tie(lx, ly) = normalize_stick_deadzone(sides[0], sides[1], config_.lstickdeadzone, config_.lstick_anti_deadzone, table_->thumb_max);
        std::tie(rx, ry) = normalize_stick_deadzone(sides[2], sides[3], config_.rstickdeadzone, config_.rstick_anti_deadzone, table_->thumb_max);
    }
    if (config_.lpadsquircling != 0) std::tie(lx, ly) = convert_to_squircle_point(lx, ly, config_.lpadsquircling);
    if (config_.rpadsquircling != 0) std::tie(rx, ry) = convert_to_squircle_point(rx, ry, config_.rpadsquircling);
    ly = static_cast<std::uint16_t>(255 - ly);
    ry = static_cast<std::uint16_t>(255 - ry);
    std::array<std::uint16_t, 4> sticks{lx, ly, rx, ry};
    if (handler_ == Handler::ds4) {
        // RPCS3 averages DS4 sticks with the previous output to hide flicker, once per pad-thread pass (~1 ms): repeat the
        // pass for the time since the last update, so the smoothing lasts as long in time as RPCS3's.
        const int passes = std::clamp(static_cast<int>(std::lround(seconds * 1000.0)), 1, 64);
        for (std::size_t i = 0; i < 4; ++i) {
            std::uint16_t v = previous_sticks_[i];
            for (int p = 0; p < passes; ++p) v = static_cast<std::uint16_t>((sticks[i] + v) / 2);
            sticks[i] = v;
        }
    }
    previous_sticks_ = sticks;
    pad.lx = static_cast<std::uint8_t>(std::min<std::uint16_t>(sticks[0], 255));
    pad.ly = static_cast<std::uint8_t>(std::min<std::uint16_t>(sticks[1], 255));
    pad.rx = static_cast<std::uint8_t>(std::min<std::uint16_t>(sticks[2], 255));
    pad.ry = static_cast<std::uint8_t>(std::min<std::uint16_t>(sticks[3], 255));
    for (std::size_t b = 0; b < ps3_button_count; ++b) {
        if (!buttons[b].pressed) continue;
        pad.pressed |= 1u << b;
        pad.buttons[b] = static_cast<std::uint8_t>(std::min<std::uint16_t>(buttons[b].value, 255));
    }
    return pad;
}

} // namespace skate3::input::pad
