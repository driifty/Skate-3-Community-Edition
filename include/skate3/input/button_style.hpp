#pragma once
// HOST input: which controller's button pictures the screen shows. The game's own art is the Xbox 360 pad's (A B X Y, LB
// RB, LT RT); with a PlayStation pad in the player's hands the prompts show that pad's buttons instead (the PS3 game's own
// button art, read from the player's PS3 game files: assets/ps3_buttons.hpp). The style follows the pad that was used
// last, so two players on different pads each see their own buttons on their turn. Pure: no device access.
#include "skate3/input/pad_config.hpp"
#include "skate3/input/pad_mapping.hpp"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>

namespace skate3::input::pad {

enum class ButtonStyle : std::uint8_t { xbox, playstation };
// config.ini button_prompts: follow the pad in use, or always one style.
enum class ButtonStyleSetting : std::uint8_t { automatic, xbox, playstation };

constexpr ButtonStyle style_of(Handler handler) {
    return handler == Handler::ds3 || handler == Handler::ds4 || handler == Handler::dualsense ? ButtonStyle::playstation : ButtonStyle::xbox;
}

constexpr std::string_view button_style_name(ButtonStyle style) { return style == ButtonStyle::playstation ? "playstation" : "xbox"; }

// "auto" / "automatic", "xbox" / "xb" / "360", "playstation" / "ps" / "ps3" (any case); anything else: nullopt.
inline std::optional<ButtonStyleSetting> button_style_setting(std::string_view text) {
    std::string lower;
    for (const char c : text)
        if (c != ' ' && c != '\t') lower += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    if (lower == "auto" || lower == "automatic") return ButtonStyleSetting::automatic;
    if (lower == "xbox" || lower == "xb" || lower == "360" || lower == "xbox360") return ButtonStyleSetting::xbox;
    if (lower == "playstation" || lower == "ps" || lower == "ps3" || lower == "sony") return ButtonStyleSetting::playstation;
    return std::nullopt;
}

class ButtonStyleDetector {
public:
    static constexpr std::size_t slots = 4;
    // One pad read: each game slot's pad word (nullopt = no pad there) and the handler that drives the slot. Returns the
    // style to show: that of the pad that last gave an input (a button going down, a trigger pulled, a stick pushed).
    // Before any input it is the first pad present; with no pad at all, the style shown last (Xbox at the start).
    ButtonStyle update(const std::array<std::optional<XboxPad>, slots>& pads, const std::array<Handler, slots>& handlers) {
        int newest = -1;
        for (std::size_t slot = 0; slot < slots; ++slot) {
            const std::uint32_t now = pads[slot] ? held(*pads[slot]) : 0;
            if (now & ~previous_[slot]) newest = static_cast<int>(slot); // an input that was not held on the read before
            previous_[slot] = now;
        }
        if (newest >= 0) followed_ = newest;
        if (followed_ >= 0 && !pads[static_cast<std::size_t>(followed_)]) followed_ = -1; // unplugged
        if (followed_ < 0)
            for (std::size_t slot = 0; slot < slots && followed_ < 0; ++slot)
                if (pads[slot]) followed_ = static_cast<int>(slot);
        if (followed_ >= 0) style_ = style_of(handlers[static_cast<std::size_t>(followed_)]);
        return style_;
    }
    ButtonStyle style() const { return style_; }
    int slot() const { return followed_; } // the slot whose pad is followed, -1 with no pad

    // What counts as "the player is using this pad": any button, a trigger past a third, a stick past half way.
    static std::uint32_t held(const XboxPad& pad) {
        std::uint32_t bits = pad.buttons;
        if (pad.left_trigger > 85) bits |= 1u << 16;
        if (pad.right_trigger > 85) bits |= 1u << 17;
        if (std::abs(static_cast<int>(pad.left_x)) > 16384 || std::abs(static_cast<int>(pad.left_y)) > 16384) bits |= 1u << 18;
        if (std::abs(static_cast<int>(pad.right_x)) > 16384 || std::abs(static_cast<int>(pad.right_y)) > 16384) bits |= 1u << 19;
        return bits;
    }

private:
    std::array<std::uint32_t, slots> previous_{};
    int followed_ = -1;
    ButtonStyle style_ = ButtonStyle::xbox;
};

// The style to show under a setting: the detector's, or the forced one.
constexpr ButtonStyle shown_style(ButtonStyleSetting setting, ButtonStyle detected) {
    return setting == ButtonStyleSetting::automatic ? detected : setting == ButtonStyleSetting::playstation ? ButtonStyle::playstation : ButtonStyle::xbox;
}

} // namespace skate3::input::pad
