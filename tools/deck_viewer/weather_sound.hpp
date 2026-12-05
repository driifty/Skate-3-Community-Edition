// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// ==== weather ==== (research/modding/WEATHER.md) the thunder and the rain, through the game's audio engine (viewer/src/rwac, the port of
// Wispp's engine): one HOST source in the engine's mastering mix (AudioEngine::set_host_source, as the NIS speech and the ambience bed),
// so --audio-out wav: records it and the output device plays it with everything else. The recordings are CC0 sounds in the Weather
// pack (weather_pack.hpp, weather_sounds.hpp); none without it. HOST presentation, not retail: Skate 3 has no weather.
//  - thunder(t): one strike's thunder, now (render::WeatherSystem decides when: distance / 343 m/s after its flash), panned to its
//    side of the camera, quieter and duller the further it was (a one-pole low-pass, 9 kHz near .. 700 Hz at 6 km).
//  - update(frame): the rain's loop at the rain's amount and intensity (a thunderstorm a little heavier), faded in and out.
// Both at the player's SFX volume (Game Settings > Audio), which the host source does not otherwise get.
#include "skate3/render/weather.hpp"
#include "weather_sounds.hpp"
#include "../../viewer/src/rwac/audio_engine.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace skate3::viewer::weather_sound {

namespace rwac = skate3::viewer::audio::rwac;

class Player {
public:
    // sounds: the Weather pack's mod/sounds (weather_pack.hpp); empty: silent
    Player(bool enabled, const std::filesystem::path& sounds) {
        if (!enabled || !rwac::AudioEngine::enabled()) return;
        auto clips = skate3::weather_sounds::load(sounds);
        if (clips.thunder_near.empty() && clips.thunder_far.empty() && !clips.rain) {
            static bool said = false;
            if (!said) { said = true; std::cout << "WEATHER sound: no recordings (no Weather pack, or one without its sounds)\n"; }
            return;
        }
        state_ = std::make_shared<State>();
        state_->clips = std::move(clips);
        auto& e = rwac::AudioEngine::get();
        {
            auto guard = e.lock();
            e.set_host_source(kSource, [state = state_](std::span<float> frame) { state->mix(frame); });
        }
        e.start_output();
    }
    ~Player() {
        if (!state_) return;
        auto& e = rwac::AudioEngine::get();
        auto guard = e.lock();
        e.clear_host_source(kSource);
    }
    Player(const Player&) = delete;
    Player& operator=(const Player&) = delete;

    // right: the camera's right (world); sfx: the SFX volume 0..1.
    void thunder(const skate3::render::WeatherThunder& t, const std::array<float, 3>& right, float sfx) {
        if (!state_) return;
        const auto& set = t.nearby && !state_->clips.thunder_near.empty() ? state_->clips.thunder_near
                        : !state_->clips.thunder_far.empty() ? state_->clips.thunder_far : state_->clips.thunder_near;
        if (set.empty()) return;
        const auto& clip = set[t.pick % set.size()];
        const float side = std::clamp(t.direction[0] * right[0] + t.direction[1] * right[1] + t.direction[2] * right[2], -1.f, 1.f);
        const float angle = (side * 0.7f + 1.f) * 0.78539816f; // equal power, never fully to one side (thunder rolls round)
        Voice v;
        v.clip = clip;
        v.left = std::cos(angle);
        v.right = std::sin(angle);
        v.gain = std::min(1.4f, kThunderLevel * t.loudness) * std::clamp(sfx, 0.f, 1.f);
        const float cutoff = std::clamp(9000.f / (1.f + t.distance / 600.f), 700.f, 9000.f);
        v.lowpass = 1.f - std::exp(-6.2831853f * cutoff / 48000.f);
        auto& e = rwac::AudioEngine::get();
        auto guard = e.lock();
        if (state_->voices.size() >= 6) state_->voices.erase(state_->voices.begin()); // the oldest makes way
        state_->voices.push_back(std::move(v));
    }

    void update(const skate3::render::HostWeatherFrame& w, float sfx) {
        if (!state_) return;
        const float rain = w.kind >= 2 ? w.amount * (0.35f + 0.65f * w.intensity) * (w.kind == 3 ? 1.15f : 1.f) : 0.f;
        auto& e = rwac::AudioEngine::get();
        auto guard = e.lock();
        state_->rain_target = kRainLevel * rain * std::clamp(sfx, 0.f, 1.f);
    }

private:
    static constexpr std::uint32_t kSource = 0x57544852u; // 'WTHR' (not 'AMBI' 0x414D4249 or the NIS 0x4E495300 + k)
    // (set from --audio-out captures, research/modding/WEATHER.md "Sound": heavy rain about as loud as the game's own ambience, a near strike's
    // thunder well over it and peaking a few dB under full scale even panned to one side: the gain is capped at 1.4). The rain 3 dB up
    // since 2026-12-05 (user: "rain should be a little louder"): 0.1 -> 0.14.
    static constexpr float kThunderLevel = 2.2f, kRainLevel = 0.14f;
    struct Voice {
        std::shared_ptr<const skate3::weather_sounds::Clip> clip;
        std::size_t at = 0;
        float left = 0.7f, right = 0.7f, gain = 0.f, lowpass = 1.f;
        std::array<float, 2> filtered{};
    };
    struct State {
        skate3::weather_sounds::Clips clips;
        std::vector<Voice> voices;
        float rain_target = 0.f, rain_gain = 0.f;
        std::size_t rain_at = 0;
        // The output worker, under the engine lock (the game thread takes it to change anything here): FL FR C LFE SL SR frames.
        void mix(std::span<float> frame) {
            const std::size_t n = frame.size() / 6;
            for (auto& v : voices) {
                const auto& c = *v.clip;
                const std::size_t total = c.frames();
                for (std::size_t i = 0; i < n && v.at < total; ++i, ++v.at) {
                    const float l = c.sample(0, v.at), r = c.sample(1, v.at);
                    v.filtered[0] += (l - v.filtered[0]) * v.lowpass;
                    v.filtered[1] += (r - v.filtered[1]) * v.lowpass;
                    frame[i * 6 + 0] += v.filtered[0] * v.gain * v.left;
                    frame[i * 6 + 1] += v.filtered[1] * v.gain * v.right;
                }
            }
            std::erase_if(voices, [](const Voice& v) { return v.at >= v.clip->frames(); });
            if (clips.rain && (rain_gain > 1e-5f || rain_target > 0.f)) {
                const auto& c = *clips.rain;
                const std::size_t total = c.frames();
                if (!total) return;
                const float step = 1.f / (48000.f * 1.5f); // 1.5 s from silence to full and back
                for (std::size_t i = 0; i < n; ++i) {
                    rain_gain += std::clamp(rain_target - rain_gain, -step, step);
                    if (rain_at >= total) rain_at = 0;
                    frame[i * 6 + 0] += c.sample(0, rain_at) * rain_gain;
                    frame[i * 6 + 1] += c.sample(1, rain_at) * rain_gain;
                    ++rain_at;
                }
            }
        }
    };
    std::shared_ptr<State> state_;
};

} // namespace skate3::viewer::weather_sound
