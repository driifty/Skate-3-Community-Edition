// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// ==== weather ==== the thunder and rain recordings built into the game (research/modding/WEATHER.md "Sounds"): CC0 files under
// assets/audio/weather (licence in docs/licenses), decoded once to 48 kHz float. thunder_near: sharp, close cracks; thunder_far: rolling
// rumbles; rain: a loop. Empty when the build carries none.
#include <cstddef>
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
Clips load(); // decodes them (once a scene; ~50 ms)

} // namespace skate3::weather_sounds
