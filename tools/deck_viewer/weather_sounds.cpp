// SPDX-License-Identifier: GPL-3.0-only
// ==== weather ==== (weather_sounds.hpp) the thunder and rain recordings built into the game: assets/audio/weather/*.ogg (CC0, licence in
// docs/licenses) embedded by cmake/embed_files.cmake (SKATE3_WEATHER_SOUNDS), decoded with stb_vorbis (third_party/stb_vorbis, public
// domain / MIT) and brought to 48 kHz. thunder_near_*.ogg: close cracks; thunder_far_*.ogg: rumbles; rain_loop.ogg: the rain. A build
// without them carries none (the weather is silent).
#include "weather_sounds.hpp"

#include <iostream>
#include <span>
#include <string>
#include <string_view>

#if defined(SKATE3_WEATHER_SOUNDS)
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#include "../../third_party/stb_vorbis/stb_vorbis.c"
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
#include <cstdlib>

namespace skate3::weather_sounds {
std::span<const unsigned char> embedded_file(std::string_view path); // generated (embed_files.cmake)
namespace {
std::shared_ptr<const Clip> decode(std::string_view name) {
    const auto bytes = embedded_file(name);
    if (bytes.empty()) return nullptr;
    int channels = 0, rate = 0;
    short* samples = nullptr;
    const int frames = stb_vorbis_decode_memory(bytes.data(), static_cast<int>(bytes.size()), &channels, &rate, &samples);
    if (frames <= 0 || channels <= 0 || rate <= 0 || !samples) {
        std::cout << "WEATHER sound " << name << " could not be decoded\n";
        std::free(samples);
        return nullptr;
    }
    auto clip = std::make_shared<Clip>();
    clip->channels = channels >= 2 ? 2 : 1;
    const double step = static_cast<double>(rate) / 48000.0; // to 48 kHz (linear; the recordings are 48 kHz already)
    const std::size_t out_frames = static_cast<std::size_t>(static_cast<double>(frames) / step);
    clip->pcm.resize(out_frames * clip->channels);
    for (std::size_t i = 0; i < out_frames; ++i) {
        const double at = static_cast<double>(i) * step;
        const std::size_t a = static_cast<std::size_t>(at), b = std::min<std::size_t>(a + 1, static_cast<std::size_t>(frames) - 1);
        const float f = static_cast<float>(at - static_cast<double>(a));
        for (std::size_t c = 0; c < clip->channels; ++c) {
            const float sa = samples[a * static_cast<std::size_t>(channels) + c] / 32768.f, sb = samples[b * static_cast<std::size_t>(channels) + c] / 32768.f;
            clip->pcm[i * clip->channels + c] = sa + (sb - sa) * f;
        }
    }
    std::free(samples);
    return clip;
}
} // namespace

Clips load() {
    static const Clips decoded = [] {
        Clips c;
        for (int i = 1; i <= 16; ++i) {
            if (auto clip = decode("thunder_near_" + std::to_string(i) + ".ogg")) c.thunder_near.push_back(std::move(clip));
            if (auto clip = decode("thunder_far_" + std::to_string(i) + ".ogg")) c.thunder_far.push_back(std::move(clip));
        }
        c.rain = decode("rain_loop.ogg");
        std::cout << "WEATHER sound: " << c.thunder_near.size() << " near and " << c.thunder_far.size() << " far thunder recordings, rain loop "
                  << (c.rain ? "yes" : "no") << '\n';
        return c;
    }();
    return decoded; // decoded once a process (the recordings are small)
}

} // namespace skate3::weather_sounds
#else
namespace skate3::weather_sounds {
Clips load() { return {}; }
} // namespace skate3::weather_sounds
#endif
