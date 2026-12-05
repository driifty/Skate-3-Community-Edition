// SPDX-License-Identifier: GPL-3.0-only
// ==== weather ==== (weather_sounds.hpp) the thunder and rain recordings from the Weather pack's mod/sounds (weather_pack.hpp; the pack
// is built from assets/audio/weather, CC0, licence in docs/licenses), decoded with stb_vorbis (third_party/stb_vorbis, public domain /
// MIT) and brought to 48 kHz. thunder_near_*.ogg: close cracks; thunder_far_*.ogg: rumbles; rain_loop.ogg: the rain. Without the pack
// the weather is silent.
#include "weather_sounds.hpp"

#include <skate3/io/long_path.hpp>

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include <map>
#include <mutex>
#include <string>

#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#include "../../third_party/stb_vorbis/stb_vorbis.c"
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace skate3::weather_sounds {
namespace {
constexpr std::uintmax_t kMaxFile = 32u << 20; // a recording is a few hundred KB

std::shared_ptr<const Clip> decode(const std::filesystem::path& file) {
    std::error_code ec;
    if (!skate3::io::is_regular_file(file, ec)) return nullptr;
    const auto size = skate3::io::file_size(file, ec);
    if (ec || size == 0 || size > kMaxFile) { std::cout << "WEATHER sound " << file.filename().string() << " skipped (size)\n"; return nullptr; }
    skate3::io::ifstream in(file, std::ios::binary);
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (bytes.empty()) return nullptr;
    int channels = 0, rate = 0;
    short* samples = nullptr;
    const int frames = stb_vorbis_decode_memory(bytes.data(), static_cast<int>(bytes.size()), &channels, &rate, &samples);
    if (frames <= 0 || channels <= 0 || rate <= 0 || !samples) {
        std::cout << "WEATHER sound " << file.filename().string() << " could not be decoded\n";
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

Clips load(const std::filesystem::path& folder) {
    if (folder.empty()) return {};
    static std::mutex mutex;
    static std::map<std::filesystem::path, Clips> decoded; // once a process for each folder (the recordings are small)
    std::scoped_lock lock(mutex);
    if (auto it = decoded.find(folder); it != decoded.end()) return it->second;
    Clips c;
    for (int i = 1; i <= 16; ++i) {
        if (auto clip = decode(folder / ("thunder_near_" + std::to_string(i) + ".ogg"))) c.thunder_near.push_back(std::move(clip));
        if (auto clip = decode(folder / ("thunder_far_" + std::to_string(i) + ".ogg"))) c.thunder_far.push_back(std::move(clip));
    }
    c.rain = decode(folder / "rain_loop.ogg");
    std::cout << "WEATHER sound: " << c.thunder_near.size() << " near and " << c.thunder_far.size() << " far thunder recordings, rain loop "
              << (c.rain ? "yes" : "no") << '\n';
    return decoded.emplace(folder, std::move(c)).first->second;
}

} // namespace skate3::weather_sounds
