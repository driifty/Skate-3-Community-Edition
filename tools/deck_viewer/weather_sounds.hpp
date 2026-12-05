// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// ==== weather ==== the thunder and rain recordings (research/modding/WEATHER.md "Sounds"): the Weather pack's mod/sounds (CC0 files from
// assets/audio/weather, licence in docs/licenses; the pack is a plain .sce mod, weather_pack.hpp), decoded once to 48 kHz float.
// thunder_near: sharp, close cracks; thunder_far: rolling rumbles; rain: a loop. Empty without the pack.
#include <cstddef>
#include <filesystem>
#include <memory>
#include <vector>

namespace skate3::weather_sounds {

struct Clip {
    std::vector<float> pcm; // interleaved, `channels` a frame, 48 kHz
    std::size_t channels = 1;
    std::size_t frames() const { return channels ? pcm.size() / channels : 0; }
    float sample(std::size_t channel, std::size_t frame) const { return pcm[frame * channels + (channel < channels ? channel : 0)]; }
};
struct Clips {
    std::vector<std::shared_ptr<const Clip>> thunder_near, thunder_far;
    std::shared_ptr<const Clip> rain;
};
// Decodes thunder_near_N.ogg, thunder_far_N.ogg (N = 1..16) and rain_loop.ogg from `folder` (the pack's mod/sounds; ~50 ms), once a
// process for each folder; nothing when `folder` is empty.
Clips load(const std::filesystem::path& folder);

} // namespace skate3::weather_sounds
