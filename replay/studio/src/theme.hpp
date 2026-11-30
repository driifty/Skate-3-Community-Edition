// SPDX-License-Identifier: GPL-3.0-only
// ==== replay studio ==== the editor's colours and sizes (HOST). The launcher's look: near-black panels, the Community Edition orange.
#pragma once

#include "skate3/replay/studio/camera_rig.hpp"
#include "skate3/replay/studio/ui.hpp"

#include <cstdio>
#include <string>

namespace skate3::replay::studio::theme {

using ui::Colour;
inline constexpr Colour panel{.055f, .066f, .078f, .93f};
inline constexpr Colour panel_dark{.035f, .043f, .05f, .95f};
inline constexpr Colour lane{.085f, .1f, .115f, .9f};
inline constexpr Colour lane_alt{.07f, .083f, .096f, .9f};
inline constexpr Colour edge{.17f, .2f, .23f, 1.f};
inline constexpr Colour button{.14f, .165f, .18f, 1.f};
inline constexpr Colour button_hot{.2f, .235f, .255f, 1.f};
inline constexpr Colour button_down{.25f, .29f, .31f, 1.f};
inline constexpr Colour text{.93f, .94f, .95f, 1.f};
inline constexpr Colour text_dim{.6f, .64f, .68f, 1.f};
inline constexpr Colour text_faint{.4f, .44f, .48f, 1.f};
inline constexpr Colour accent{1.f, .455f, 0.f, 1.f};      // #ff7400
inline constexpr Colour accent_dark{.55f, .25f, 0.f, 1.f};
inline constexpr Colour accent_text{.063f, .075f, .082f, 1.f};
inline constexpr Colour playhead{1.f, .52f, .1f, 1.f};
inline constexpr Colour select{1.f, 1.f, 1.f, 1.f};
inline constexpr Colour warning{.94f, .55f, .4f, 1.f};
inline constexpr Colour good{.45f, .85f, .58f, 1.f};
// track colours
inline constexpr Colour camera_key{1.f, .6f, .2f, 1.f};
inline constexpr Colour shake_key{.75f, .55f, 1.f, 1.f};
inline constexpr Colour speed_key{.4f, .9f, .55f, 1.f};
inline constexpr Colour look_key{.35f, .72f, 1.f, 1.f};
inline constexpr Colour fx_clip{.18f, .62f, .66f, 1.f};
// a band per camera kind between camera keys
inline Colour mode_colour(CamMode m) {
    switch (m) {
    case CamMode::free: return {.95f, .75f, .3f, 1.f};
    case CamMode::orbit: return {.95f, .45f, .3f, 1.f};
    case CamMode::follow: return {.4f, .8f, .45f, 1.f};
    case CamMode::tripod: return {.45f, .65f, 1.f, 1.f};
    case CamMode::game: return {.6f, .6f, .65f, 1.f};
    case CamMode::head: return {.85f, .45f, .85f, 1.f};
    }
    return text_dim;
}

inline constexpr float text_size = 15.f, small_text = 12.5f, title_text = 18.f;
inline constexpr float row = 26.f, gap = 6.f, pad = 10.f;

// "1:02.40" (minutes, seconds, hundredths)
inline std::string clock(double seconds) {
    if (seconds < 0.0) seconds = 0.0;
    const auto total = static_cast<long long>(seconds * 100.0 + .5);
    char b[32];
    std::snprintf(b, sizeof b, "%lld:%02lld.%02lld", total / 6000, (total / 100) % 60, total % 100);
    return b;
}

} // namespace skate3::replay::studio::theme
