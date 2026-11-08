// HOST input: DualShock 3 / DualShock 4 / DualSense report handling. See include/skate3/input/ps_pads.hpp and
// research/RPCS3_PAD_HANDLERS.md (offsets: the pads' HID protocol as RPCS3's handlers and Linux hid-sony / hid-playstation
// read it).
#include "skate3/input/ps_pads.hpp"

#include <algorithm>

namespace skate3::input::ps {
namespace {

using Id = std::pair<std::uint16_t, std::uint16_t>;
constexpr Id id(std::uint16_t vendor, std::uint16_t product) { return Id{vendor, product}; }
constexpr std::array<Id, 1> ds3_ids{id(0x054C, 0x0268)};
constexpr std::array<Id, 4> ds4_ids{id(0x054C, 0x05C4), id(0x054C, 0x09CC), id(0x054C, 0x0BA0), id(0x0C12, 0x0E20)};
constexpr std::array<Id, 2> dualsense_ids{id(0x054C, 0x0CE6), id(0x054C, 0x0DF2)};

using Name = std::pair<Key, std::string_view>;
constexpr std::array<Name, 26> ds3_names{{
    {none, ""}, {triangle, "Triangle"}, {circle, "Circle"}, {cross, "Cross"}, {square, "Square"}, {left, "Left"}, {right, "Right"},
    {up, "Up"}, {down, "Down"}, {r1, "R1"}, {r2, "R2"}, {r3, "R3"}, {start, "Start"}, {select, "Select"}, {ps_button, "PS Button"},
    {l1, "L1"}, {l2, "L2"}, {l3, "L3"}, {ls_x_neg, "LS X-"}, {ls_x_pos, "LS X+"}, {ls_y_pos, "LS Y+"}, {ls_y_neg, "LS Y-"},
    {rs_x_neg, "RS X-"}, {rs_x_pos, "RS X+"}, {rs_y_pos, "RS Y+"}, {rs_y_neg, "RS Y-"}}};
constexpr std::array<Name, 31> ds4_names{{
    {none, ""}, {triangle, "Triangle"}, {circle, "Circle"}, {cross, "Cross"}, {square, "Square"}, {left, "Left"}, {right, "Right"},
    {up, "Up"}, {down, "Down"}, {r1, "R1"}, {r2, "R2"}, {r3, "R3"}, {start, "Options"}, {select, "Share"}, {ps_button, "PS Button"},
    {touch_pad, "Touch Pad"}, {touch_left, "Touch Left"}, {touch_right, "Touch Right"}, {touch_up, "Touch Up"}, {touch_down, "Touch Down"},
    {l1, "L1"}, {l2, "L2"}, {l3, "L3"}, {ls_x_neg, "LS X-"}, {ls_x_pos, "LS X+"}, {ls_y_pos, "LS Y+"}, {ls_y_neg, "LS Y-"},
    {rs_x_neg, "RS X-"}, {rs_x_pos, "RS X+"}, {rs_y_pos, "RS Y+"}, {rs_y_neg, "RS Y-"}}};
constexpr std::array<Name, 36> dualsense_names{{
    {none, ""}, {triangle, "Triangle"}, {circle, "Circle"}, {cross, "Cross"}, {square, "Square"}, {left, "Left"}, {right, "Right"},
    {up, "Up"}, {down, "Down"}, {r1, "R1"}, {r2, "R2"}, {r3, "R3"}, {start, "Options"}, {select, "Share"}, {ps_button, "PS Button"},
    {mic, "Mic"}, {touch_pad, "Touch Pad"}, {touch_left, "Touch Left"}, {touch_right, "Touch Right"}, {touch_up, "Touch Up"},
    {touch_down, "Touch Down"}, {l1, "L1"}, {l2, "L2"}, {l3, "L3"}, {ls_x_neg, "LS X-"}, {ls_x_pos, "LS X+"}, {ls_y_pos, "LS Y+"},
    {ls_y_neg, "LS Y-"}, {rs_x_neg, "RS X-"}, {rs_x_pos, "RS X+"}, {rs_y_pos, "RS Y+"}, {rs_y_neg, "RS Y-"}, {fn_l, "FN L"},
    {fn_r, "FN R"}, {paddle_lb, "LB"}, {paddle_rb, "RB"}}};

std::uint16_t le16(std::span<const std::uint8_t> b, std::size_t at) { return static_cast<std::uint16_t>(b[at] | (b[at + 1] << 8)); }
std::uint32_t le32(std::span<const std::uint8_t> b, std::size_t at) {
    return static_cast<std::uint32_t>(b[at]) | (static_cast<std::uint32_t>(b[at + 1]) << 8) | (static_cast<std::uint32_t>(b[at + 2]) << 16) |
           (static_cast<std::uint32_t>(b[at + 3]) << 24);
}
void put_le32(std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) b[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
}

// RPCS3's stick split: centre 127.5, each half-axis |v - 127.5| * 2 clamped to 0..255; raw Y grows downwards, so Y+ is up.
std::uint16_t half(float distance) { return static_cast<std::uint16_t>(std::clamp(distance * 2.f, 0.f, 255.f)); }
void stick(State& s, Key neg_x, Key pos_x, Key pos_y, Key neg_y, std::uint8_t x, std::uint8_t y) {
    s.values[neg_x] = half(127.5f - x);
    s.values[pos_x] = half(x - 127.5f);
    s.values[pos_y] = half(127.5f - y);
    s.values[neg_y] = half(y - 127.5f);
}

void hat(State& s, std::uint8_t value) {
    const std::uint8_t h = value & 0x0F;
    const bool u = h == 0 || h == 1 || h == 7, r = h >= 1 && h <= 3, d = h >= 3 && h <= 5, l = h >= 5 && h <= 7;
    s.values[up] = u ? 255 : 0;
    s.values[right] = r ? 255 : 0;
    s.values[down] = d ? 255 : 0;
    s.values[left] = l ? 255 : 0;
}

std::uint16_t bit(std::uint8_t byte, std::uint8_t mask) { return (byte & mask) ? 255 : 0; }

// The touchpad as a stick (RPCS3: the last active point, 0..255 from the pad's size, split around the centre).
void touch(State& s, std::span<const std::uint8_t> points, float width, float height) {
    for (std::size_t p = 0; p + 4 <= points.size(); p += 4) {
        if (points[p] & 0x80) continue; // inactive
        const int x = points[p + 1] | ((points[p + 2] & 0x0F) << 8), y = (points[p + 2] >> 4) | (points[p + 3] << 4);
        const auto tx = static_cast<std::uint8_t>(std::clamp(x / width * 255.f, 0.f, 255.f));
        const auto ty = static_cast<std::uint8_t>(std::clamp(y / height * 255.f, 0.f, 255.f));
        stick(s, touch_left, touch_right, touch_up, touch_down, tx, ty);
    }
}

// The face / shoulder block shared by DS4 and DualSense (b0 = hat + face nibble, b1 shoulders, b2 PS / touchpad / mic).
void buttons_ds4_like(State& s, std::uint8_t b0, std::uint8_t b1, std::uint8_t b2, bool dualsense) {
    hat(s, b0);
    s.values[square] = bit(b0, 0x10);
    s.values[cross] = bit(b0, 0x20);
    s.values[circle] = bit(b0, 0x40);
    s.values[triangle] = bit(b0, 0x80);
    s.values[l1] = bit(b1, 0x01);
    s.values[r1] = bit(b1, 0x02);
    s.values[select] = bit(b1, 0x10);
    s.values[start] = bit(b1, 0x20);
    s.values[l3] = bit(b1, 0x40);
    s.values[r3] = bit(b1, 0x80);
    s.values[ps_button] = bit(b2, 0x01);
    s.values[touch_pad] = bit(b2, 0x02);
    if (dualsense) {
        s.values[mic] = bit(b2, 0x04);
        if (s.edge) {
            s.values[fn_l] = bit(b2, 0x10);
            s.values[fn_r] = bit(b2, 0x20);
            s.values[paddle_lb] = bit(b2, 0x40);
            s.values[paddle_rb] = bit(b2, 0x80);
        }
    }
}

Parse parse_ds4(bool bluetooth, std::span<const std::uint8_t> r, State& s) {
    std::size_t o = 1; // offset of the common block's LX
    if (bluetooth) {
        if (r.size() >= 1 && r[0] == 0x01) return Parse::need_full_mode;
        if (r.size() < 78 || r[0] != 0x11) return Parse::ignored;
        if (bt_crc32(0xA1, r.first(74)) != le32(r, 74)) return Parse::ignored;
        o = 3;
    } else if (r.size() < 64 || r[0] != 0x01) {
        return Parse::ignored;
    }
    stick(s, ls_x_neg, ls_x_pos, ls_y_pos, ls_y_neg, r[o], r[o + 1]);
    stick(s, rs_x_neg, rs_x_pos, rs_y_pos, rs_y_neg, r[o + 2], r[o + 3]);
    buttons_ds4_like(s, r[o + 4], r[o + 5], r[o + 6], false);
    s.values[l2] = r[o + 7];
    s.values[r2] = r[o + 8];
    const std::uint8_t status = r[o + 29];
    s.cable = ((status >> 4) & 1) != 0;
    s.battery_percent = std::min((status & 0x0F) * 10, 100);
    touch(s, r.subspan(o + 34, 8), 1920.f, 942.f);
    return Parse::state;
}

Parse parse_dualsense(bool bluetooth, std::span<const std::uint8_t> r, State& s) {
    std::size_t o = 1;
    if (bluetooth) {
        if (r.size() >= 1 && r[0] == 0x01) return Parse::need_full_mode;
        if (r.size() < 78 || r[0] != 0x31) return Parse::ignored;
        if (bt_crc32(0xA1, r.first(74)) != le32(r, 74)) return Parse::ignored;
        o = 2;
    } else if (r.size() < 64 || r[0] != 0x01) {
        return Parse::ignored;
    }
    stick(s, ls_x_neg, ls_x_pos, ls_y_pos, ls_y_neg, r[o], r[o + 1]);
    stick(s, rs_x_neg, rs_x_pos, rs_y_pos, rs_y_neg, r[o + 2], r[o + 3]);
    s.values[l2] = r[o + 4];
    s.values[r2] = r[o + 5];
    buttons_ds4_like(s, r[o + 7], r[o + 8], r[o + 9], true);
    touch(s, r.subspan(o + 32, 8), 1920.f, 1080.f);
    const std::uint8_t status = r[o + 52], level = status & 0x0F, charge = status >> 4;
    int percent = std::min(level * 10 + 5, 100);
    s.cable = charge == 1 || charge == 2;
    if (charge == 2) percent = 100;
    else if (charge > 2) percent = 0;
    s.battery_percent = percent;
    return Parse::state;
}

} // namespace

std::optional<Model> model_for(std::uint16_t vendor, std::uint16_t product) {
    for (const Model m : {Model::ds3, Model::ds4, Model::dualsense})
        for (const auto& id : device_ids(m))
            if (id.first == vendor && id.second == product) return m;
    return std::nullopt;
}

std::span<const std::pair<std::uint16_t, std::uint16_t>> device_ids(Model model) {
    switch (model) {
    case Model::ds3: return ds3_ids;
    case Model::ds4: return ds4_ids;
    case Model::dualsense: return dualsense_ids;
    }
    return {};
}

std::span<const std::pair<Key, std::string_view>> button_names(Model model) {
    switch (model) {
    case Model::ds3: return ds3_names;
    case Model::ds4: return ds4_names;
    case Model::dualsense: return dualsense_names;
    }
    return {};
}

std::string_view device_prefix(Model model) {
    switch (model) {
    case Model::ds3: return "DS3 Pad #";
    case Model::ds4: return "DS4 Pad #";
    case Model::dualsense: return "DualSense Pad #";
    }
    return {};
}

std::string_view handler_name(Model model) {
    switch (model) {
    case Model::ds3: return "DualShock 3";
    case Model::ds4: return "DualShock 4";
    case Model::dualsense: return "DualSense";
    }
    return {};
}

std::uint8_t full_mode_feature(Model model) { return model == Model::dualsense ? 0x09 : 0x02; }

Parse parse_input(Model model, bool bluetooth, std::span<const std::uint8_t> report, State& state) {
    switch (model) {
    case Model::ds4: return parse_ds4(bluetooth, report, state);
    case Model::dualsense: return parse_dualsense(bluetooth, report, state);
    case Model::ds3:
        if (report.size() >= 49 && report[0] == 0x01 && report[1] != 0xFF) return parse_ds3(report, state) ? Parse::state : Parse::ignored;
        return Parse::ignored;
    }
    return Parse::ignored;
}

bool parse_ds3(std::span<const std::uint8_t> b, State& s) {
    if (b.size() < 49) return false;
    const std::uint8_t b0 = b[2], b1 = b[3], b2 = b[4];
    const auto pressure = [&](int index) { return b[14 + index]; };
    // Pressure-sensitive buttons report their pressure byte; the others 255 (RPCS3 ds3_pad_handler).
    const auto pressed = [&](bool down, int index) -> std::uint16_t { return down ? std::max<std::uint16_t>(pressure(index), 1) : 0; };
    s.values[select] = bit(b0, 0x01);
    s.values[l3] = bit(b0, 0x02);
    s.values[r3] = bit(b0, 0x04);
    s.values[start] = bit(b0, 0x08);
    s.values[up] = pressed(b0 & 0x10, 0);
    s.values[right] = pressed(b0 & 0x20, 1);
    s.values[down] = pressed(b0 & 0x40, 2);
    s.values[left] = pressed(b0 & 0x80, 3);
    s.values[l2] = pressure(4);
    s.values[r2] = pressure(5);
    s.values[l1] = pressed(b1 & 0x04, 6);
    s.values[r1] = pressed(b1 & 0x08, 7);
    s.values[triangle] = pressed(b1 & 0x10, 8);
    s.values[circle] = pressed(b1 & 0x20, 9);
    s.values[cross] = pressed(b1 & 0x40, 10);
    s.values[square] = pressed(b1 & 0x80, 11);
    s.values[ps_button] = bit(b2, 0x01);
    stick(s, ls_x_neg, ls_x_pos, ls_y_pos, ls_y_neg, b[6], b[7]);
    stick(s, rs_x_neg, rs_x_pos, rs_y_pos, rs_y_neg, b[8], b[9]);
    const std::uint8_t battery = b[30];
    static constexpr std::array<int, 6> levels{0, 1, 25, 50, 75, 100};
    if (battery >= 0xEE) {
        s.battery_percent = 100;
        s.cable = true;
    } else {
        s.battery_percent = battery < levels.size() ? levels[battery] : 0;
        s.cable = false;
    }
    return true;
}

std::uint32_t bt_crc32(std::uint8_t header, std::span<const std::uint8_t> data) {
    static const std::array<std::uint32_t, 256> table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    std::uint32_t crc = 0xFFFFFFFFu;
    crc = table[(crc ^ header) & 0xFF] ^ (crc >> 8);
    for (const std::uint8_t byte : data) crc = table[(crc ^ byte) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

std::uint8_t dualsense_player_leds(int player) {
    static constexpr std::array<std::uint8_t, 7> patterns{0b00100, 0b01010, 0b10101, 0b11011, 0b11111, 0b10111, 0b11101};
    return player >= 0 && player < 7 ? patterns[static_cast<std::size_t>(player)] : 0;
}

std::uint8_t ds3_player_leds(int player) {
    static constexpr std::array<std::uint8_t, 7> patterns{0x02, 0x04, 0x08, 0x10, 0x12, 0x14, 0x18};
    return player >= 0 && player < 7 ? patterns[static_cast<std::size_t>(player)] : 0;
}

std::vector<std::uint8_t> output_report(Model model, bool bluetooth, const Output& out, std::uint8_t& bt_sequence) {
    std::vector<std::uint8_t> r;
    if (model == Model::ds4) {
        if (bluetooth) {
            r.assign(78, 0);
            r[0] = 0x11;
            r[1] = 0xC4; // HID + CRC, 4 ms poll interval
            r[3] = 0x07; // rumble | lightbar | flash
            r[6] = out.small_motor;
            r[7] = out.large_motor;
            r[8] = out.r;
            r[9] = out.g;
            r[10] = out.b;
            r[11] = out.flash_on;
            r[12] = out.flash_off;
            put_le32(r, 74, bt_crc32(0xA2, std::span<const std::uint8_t>(r).first(74)));
        } else {
            r.assign(32, 0);
            r[0] = 0x05;
            r[1] = 0x07;
            r[4] = out.small_motor;
            r[5] = out.large_motor;
            r[6] = out.r;
            r[7] = out.g;
            r[8] = out.b;
            r[9] = out.flash_on;
            r[10] = out.flash_off;
        }
    } else if (model == Model::dualsense) {
        std::size_t o = 1;
        if (bluetooth) {
            r.assign(78, 0);
            r[0] = 0x31;
            r[1] = static_cast<std::uint8_t>((bt_sequence & 0x0F) << 4);
            bt_sequence = static_cast<std::uint8_t>((bt_sequence + 1) & 0x0F);
            r[2] = 0x10;
            o = 3;
        } else {
            r.assign(48, 0);
            r[0] = 0x02;
        }
        r[o + 0] = 0x03; // compatible vibration | haptics select
        r[o + 1] = static_cast<std::uint8_t>(0x02 | (out.update_lightbar ? 0x04 : 0) | (out.update_player_leds ? 0x10 : 0));
        r[o + 2] = out.small_motor;
        r[o + 3] = out.large_motor;
        r[o + 38] = 0x04; // improved rumble emulation
        r[o + 43] = out.player_leds;
        r[o + 44] = out.r;
        r[o + 45] = out.g;
        r[o + 46] = out.b;
        if (bluetooth) put_le32(r, 74, bt_crc32(0xA2, std::span<const std::uint8_t>(r).first(74)));
    } else {
        // DualShock 3 (sixaxis output report 0x01): rumble block, LED bitmap, four LED blocks (UNTESTED: no DS3 here).
        r.assign(36, 0);
        r[0] = 0x01;
        r[2] = 0xFF;
        r[3] = out.small_motor ? 1 : 0;
        r[4] = 0xFF;
        r[5] = out.large_motor;
        r[10] = out.player_leds;
        for (int led = 0; led < 4; ++led) {
            const std::size_t at = 11 + static_cast<std::size_t>(led) * 5;
            r[at] = 0xFF;
            r[at + 1] = 0x27;
            r[at + 2] = 0x10;
            r[at + 3] = 0x00;
            r[at + 4] = 0x32;
        }
    }
    return r;
}

std::vector<std::uint8_t> dualsense_lightbar_setup(bool bluetooth, std::uint8_t& bt_sequence) {
    std::vector<std::uint8_t> r;
    std::size_t o = 1;
    if (bluetooth) {
        r.assign(78, 0);
        r[0] = 0x31;
        r[1] = static_cast<std::uint8_t>((bt_sequence & 0x0F) << 4);
        bt_sequence = static_cast<std::uint8_t>((bt_sequence + 1) & 0x0F);
        r[2] = 0x10;
        o = 3;
    } else {
        r.assign(48, 0);
        r[0] = 0x02;
    }
    r[o + 38] = 0x02; // lightbar setup control enable
    r[o + 41] = 0x02; // light off (releases the firmware's own lightbar animation)
    if (bluetooth) put_le32(r, 74, bt_crc32(0xA2, std::span<const std::uint8_t>(r).first(74)));
    return r;
}

std::vector<std::uint8_t> synthetic_report(Model model, bool bluetooth, const Synthetic& s) {
    std::vector<std::uint8_t> r;
    const std::uint8_t face = static_cast<std::uint8_t>((s.hat & 0x0F) | (s.square ? 0x10 : 0) | (s.cross ? 0x20 : 0) | (s.circle ? 0x40 : 0) |
                                                        (s.triangle ? 0x80 : 0));
    const std::uint8_t shoulders = static_cast<std::uint8_t>((s.l1 ? 0x01 : 0) | (s.r1 ? 0x02 : 0) | (s.l2 ? 0x04 : 0) | (s.r2 ? 0x08 : 0) |
                                                             (s.select ? 0x10 : 0) | (s.start ? 0x20 : 0) | (s.l3 ? 0x40 : 0) | (s.r3 ? 0x80 : 0));
    const std::uint8_t misc = static_cast<std::uint8_t>((s.ps ? 0x01 : 0) | (s.touch ? 0x02 : 0));
    if (model == Model::ds4) {
        std::size_t o = 1;
        if (bluetooth) { r.assign(78, 0); r[0] = 0x11; o = 3; }
        else { r.assign(64, 0); r[0] = 0x01; }
        r[o] = s.lx; r[o + 1] = s.ly; r[o + 2] = s.rx; r[o + 3] = s.ry;
        r[o + 4] = face; r[o + 5] = shoulders; r[o + 6] = misc; r[o + 7] = s.l2; r[o + 8] = s.r2;
        r[o + 29] = static_cast<std::uint8_t>((s.battery_level & 0x0F) | (s.cable ? 0x10 : 0));
        r[o + 34] = 0x80; r[o + 38] = 0x80; // no touches
        if (bluetooth) put_le32(r, 74, bt_crc32(0xA1, std::span<const std::uint8_t>(r).first(74)));
    } else if (model == Model::dualsense) {
        std::size_t o = 1;
        if (bluetooth) { r.assign(78, 0); r[0] = 0x31; o = 2; }
        else { r.assign(64, 0); r[0] = 0x01; }
        r[o] = s.lx; r[o + 1] = s.ly; r[o + 2] = s.rx; r[o + 3] = s.ry; r[o + 4] = s.l2; r[o + 5] = s.r2;
        r[o + 7] = face; r[o + 8] = shoulders; r[o + 9] = misc;
        r[o + 32] = 0x80; r[o + 36] = 0x80;
        r[o + 52] = static_cast<std::uint8_t>((s.battery_level & 0x0F) | (s.cable ? 0x10 : 0));
        if (bluetooth) put_le32(r, 74, bt_crc32(0xA1, std::span<const std::uint8_t>(r).first(74)));
    } else {
        r.assign(49, 0);
        r[0] = 0x01;
        const std::uint8_t h = s.hat & 0x0F;
        const bool u = h == 0 || h == 1 || h == 7, rt = h >= 1 && h <= 3, d = h >= 3 && h <= 5, l = h >= 5 && h <= 7;
        r[2] = static_cast<std::uint8_t>((s.select ? 0x01 : 0) | (s.l3 ? 0x02 : 0) | (s.r3 ? 0x04 : 0) | (s.start ? 0x08 : 0) | (u ? 0x10 : 0) |
                                         (rt ? 0x20 : 0) | (d ? 0x40 : 0) | (l ? 0x80 : 0));
        r[3] = static_cast<std::uint8_t>((s.l2 ? 0x01 : 0) | (s.r2 ? 0x02 : 0) | (s.l1 ? 0x04 : 0) | (s.r1 ? 0x08 : 0) | (s.triangle ? 0x10 : 0) |
                                         (s.circle ? 0x20 : 0) | (s.cross ? 0x40 : 0) | (s.square ? 0x80 : 0));
        r[4] = misc & 0x01;
        r[6] = s.lx; r[7] = s.ly; r[8] = s.rx; r[9] = s.ry;
        const std::array<bool, 12> held{u, rt, d, l, s.l2 != 0, s.r2 != 0, s.l1, s.r1, s.triangle, s.circle, s.cross, s.square};
        for (std::size_t i = 0; i < held.size(); ++i) r[14 + i] = held[i] ? 255 : 0;
        r[18] = s.l2;
        r[19] = s.r2;
        r[30] = s.cable ? 0xEE : static_cast<std::uint8_t>(std::min<int>(s.battery_level / 2, 5));
    }
    return r;
}

} // namespace skate3::input::ps
