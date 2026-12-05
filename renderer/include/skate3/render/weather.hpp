// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// ==== weather ==== (Graphics Overhaul > Sky & Fog: Weather, Weather Intensity; research/modding/WEATHER.md). HOST presentation only, not
// retail: nothing here is read by the simulation, scoring, replays or online play, and its randomness is its own (std::mt19937), never
// the game's.
//  - WeatherSystem::update (main thread, once a frame): how much falls (ramps on a change), the snow lying and the wet ground (build up
//    slower, go slower), the overcast; the lightning (a thunderstorm only): strikes at random, each a few return strokes, its flash on
//    the scene and the clouds, the bolt drawn while it is lit; and the thunder each strike makes, due distance / 343 m/s later.
//    It publishes render::HostWeatherFrame for the renderer and returns the thunder due this frame for the sound.
//  - weather_bolt: the bolt's shape (a jagged channel with branches, the same for one seed) as line segments.
#include "skate3/render/host_sky.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <random>
#include <utility>
#include <vector>

namespace skate3::render {

inline constexpr float weather_speed_of_sound = 343.f; // m/s: the thunder's delay, about 2.9 s a kilometre

// One thunder to start now: how far the strike was (m), where (unit vector from the listener, world), how loud (0..1 before the SFX
// slider) and which kind of recording suits it (true: a near, sharp crack; false: a far rumble).
struct WeatherThunder {
    float distance = 0.f;
    std::array<float, 3> direction{0.f, 0.f, 1.f};
    float loudness = 0.f;
    bool nearby = false;
    std::uint32_t pick = 0; // a random number for choosing among the recordings
};

class WeatherSystem {
public:
    explicit WeatherSystem(std::uint32_t seed = std::random_device{}()) : rng_(seed) {}

    // A new scene (a map loaded, a travel): what falls, lies and is wet starts at the weather's full amount, with no build-up to wait for.
    void scene_start() { settle_ = true; }

    // The next strike now (a test: --weather-strike), at `distance` metres in direction `azimuth` (radians about +y from +z).
    void force_strike(float distance, float azimuth) { forced_ = {distance, azimuth}; }

    // dt: the frame's presentation seconds; weather: the setting (HostLighting::weather); camera: the listener / viewer (world).
    // Returns the thunder due this frame.
    std::vector<WeatherThunder> update(double dt, const HostLighting::Weather& weather, const std::array<float, 3>& camera) {
        std::vector<WeatherThunder> due;
        const float step = static_cast<float>(std::clamp(dt, 0.0, 0.25));
        const int wanted = std::clamp(weather.kind, 0, 3);
        const float intensity = std::clamp(weather.intensity, 0.1f, 1.f);
        frame_.intensity = intensity;
        // What falls: a change of kind fades the old one out first (8 s), then the new one in (8 s).
        if (wanted != frame_.kind && frame_.amount > 0.f) {
            frame_.amount = std::max(0.f, frame_.amount - step / 8.f);
            if (frame_.amount == 0.f) frame_.kind = wanted;
        } else {
            if (frame_.amount == 0.f) frame_.kind = wanted;
            const float target = wanted ? 1.f : 0.f;
            frame_.amount = approach(frame_.amount, target, step / 8.f);
        }
        // Lying snow: a minute to cover at the heaviest, longer when light; melts in about 40 s. Wet ground: soaked in 20 s, dries in 90 s.
        const bool snowing = frame_.kind == 1, raining = frame_.kind >= 2;
        const float snow_target = snowing ? frame_.amount * (0.6f + 0.4f * intensity) : 0.f;
        const float wet_target = raining ? frame_.amount * (0.7f + 0.3f * intensity) : 0.f;
        frame_.snow = approach(frame_.snow, snow_target, frame_.snow < snow_target ? step * (0.4f + 0.6f * intensity) / 60.f : step / 40.f);
        wet_ = approach(wet_, wet_target, wet_ < wet_target ? step / 20.f : step / 90.f);
        if (settle_) { // a new scene: everything at its target at once
            settle_ = false;
            frame_.kind = wanted;
            frame_.amount = wanted ? 1.f : 0.f;
            frame_.snow = wanted == 1 ? 0.6f + 0.4f * intensity : 0.f;
            wet_ = wanted >= 2 ? 0.7f + 0.3f * intensity : 0.f;
        }
        frame_.time = std::fmod(frame_.time + step, 1200.f); // the drops' clock (kept small for the shader's precision)
        // ---- lightning
        const bool storm = frame_.kind == 3 && frame_.amount > 0.5f;
        if (storm || forced_) {
            next_strike_ -= step;
            if (forced_ || next_strike_ <= 0.f) {
                strike(camera, intensity);
                const float mean = 22.f - 15.f * intensity; // seconds between strikes on average: 21 light .. 7 heavy
                next_strike_ = std::max(2.5f, -std::log(std::max(uniform(), 1e-4f)) * mean);
            }
        } else next_strike_ = std::min(next_strike_, 4.f + 6.f * uniform()); // the first strike soon after the storm comes
        flash_now_ = 0.f;
        frame_.bolt = false;
        for (auto& s : strikes_) {
            s.age += step;
            float light = 0.f;
            for (const auto& stroke : s.strokes) { // each return stroke: a sharp rise, a 0.07..0.12 s fall, a faint afterglow
                const float t = s.age - stroke.at;
                if (t < 0.f) continue;
                light += stroke.strength * (t < 0.012f ? t / 0.012f : std::exp(-(t - 0.012f) / stroke.decay));
            }
            const float flash = light * s.brightness;
            if (flash > flash_now_) {
                flash_now_ = flash;
                frame_.flash_dir = s.direction;
            }
            if (s.visible && light > 0.04f && (!frame_.bolt || light * s.brightness > frame_.bolt_light)) {
                frame_.bolt = true;
                frame_.bolt_foot = s.foot;
                frame_.bolt_top = s.top;
                frame_.bolt_seed = s.seed;
                frame_.bolt_light = std::min(1.f, light);
            }
            if (!s.thunder_played && s.age >= s.thunder_at) {
                s.thunder_played = true;
                due.push_back(s.thunder);
            }
        }
        std::erase_if(strikes_, [](const Strike& s) { return s.thunder_played && s.age > s.thunder_at + 1.f && s.age > 2.f; });
        frame_.flash = std::min(flash_now_, 1.6f);
        return due;
    }

    // What the renderer draws.
    HostWeatherFrame frame() const {
        HostWeatherFrame f = frame_;
        f.wet = wet_;
        return f;
    }

private:
    struct Stroke { float at, strength, decay; };
    struct Strike {
        float age = 0.f;
        std::vector<Stroke> strokes;
        float brightness = 0.f;
        std::array<float, 3> direction{}, foot{};
        float top = 0.f;
        std::uint32_t seed = 0;
        bool visible = true;
        float thunder_at = 0.f;
        bool thunder_played = false;
        WeatherThunder thunder;
    };
    static float approach(float value, float target, float rate) {
        return value < target ? std::min(target, value + rate) : std::max(target, value - rate);
    }
    float uniform() { return std::uniform_real_distribution<float>(0.f, 1.f)(rng_); }

    void strike(const std::array<float, 3>& camera, float intensity) {
        Strike s;
        float distance, azimuth;
        if (forced_) {
            distance = forced_->first;
            azimuth = forced_->second;
            forced_.reset();
        } else {
            // mostly far (0.8..6 km); one in ten close (250..800 m)
            distance = uniform() < 0.1f ? 250.f + 550.f * uniform() : 800.f + 5200.f * std::pow(uniform(), 1.4f);
            azimuth = 6.2831853f * uniform();
        }
        s.direction = {std::sin(azimuth), 0.f, std::cos(azimuth)};
        s.foot = {camera[0] + s.direction[0] * distance, camera[1] - 30.f, camera[2] + s.direction[2] * distance};
        s.top = 600.f + 500.f * uniform(); // the cloud base over the foot
        // the direction to the flash, a little up (the cloud lights over the bolt)
        const float up = std::atan2(0.6f * s.top, distance);
        s.direction = {std::sin(azimuth) * std::cos(up), std::sin(up), std::cos(azimuth) * std::cos(up)};
        s.seed = static_cast<std::uint32_t>(rng_());
        // a third of the strikes stay in the cloud (sheet lightning: the clouds light up, no bolt shows); near ones always show
        s.visible = distance < 1500.f || uniform() > 0.33f;
        const int strokes = 1 + static_cast<int>(uniform() * 3.99f);
        float at = 0.f;
        for (int i = 0; i < strokes; ++i) {
            s.strokes.push_back({at, i == 0 ? 1.f : 0.45f + 0.5f * uniform(), 0.07f + 0.05f * uniform()});
            at += 0.05f + 0.13f * uniform();
        }
        // the light on the scene: strong when near, a glow when far (at 1 km about half a near strike's)
        s.brightness = (0.5f + 0.3f * intensity) * std::clamp(2.2f / (1.f + std::pow(distance / 900.f, 1.3f)), 0.08f, 1.4f);
        s.thunder_at = distance / weather_speed_of_sound;
        s.thunder.distance = distance;
        s.thunder.direction = {std::sin(azimuth), 0.f, std::cos(azimuth)};
        s.thunder.loudness = std::clamp(1.25f / (1.f + distance / 900.f), 0.08f, 1.f);
        s.thunder.nearby = distance < 1500.f;
        s.thunder.pick = static_cast<std::uint32_t>(rng_());
        strikes_.push_back(std::move(s));
    }

    std::mt19937 rng_;
    HostWeatherFrame frame_;
    float wet_ = 0.f;
    float next_strike_ = 5.f;
    float flash_now_ = 0.f;
    bool settle_ = true;
    std::optional<std::pair<float, float>> forced_;
    std::vector<Strike> strikes_;
};

// ---- the bolt's shape: segments (a, b) with a width scale and a brightness, from the cloud base (top) down to the foot. One seed is one
// shape. The main channel is midpoint-displaced 7 times (128 segments), each displacement 0.45 of the last; 3..6 branches leave the upper
// two thirds and fork away downward, dimmer and thinner.
struct WeatherBoltSegment {
    std::array<float, 3> a{}, b{};
    float width = 1.f, light = 1.f;
};
inline std::vector<WeatherBoltSegment> weather_bolt(std::uint32_t seed, const std::array<float, 3>& foot, float top) {
    std::mt19937 rng(seed);
    const auto u = [&] { return std::uniform_real_distribution<float>(0.f, 1.f)(rng); };
    const auto s = [&] { return u() * 2.f - 1.f; };
    using P = std::array<float, 3>;
    std::vector<WeatherBoltSegment> out;
    const auto channel = [&](P from, P to, int levels, float roughness, float width, float light) {
        std::vector<P> points{from, to};
        float scale = roughness;
        for (int level = 0; level < levels; ++level) {
            std::vector<P> next;
            next.reserve(points.size() * 2);
            for (std::size_t i = 0; i + 1 < points.size(); ++i) {
                const P& a = points[i];
                const P& b = points[i + 1];
                const float len = std::sqrt((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1]) + (b[2] - a[2]) * (b[2] - a[2]));
                next.push_back(a);
                next.push_back({(a[0] + b[0]) * 0.5f + s() * len * scale, (a[1] + b[1]) * 0.5f + s() * len * scale * 0.35f,
                                (a[2] + b[2]) * 0.5f + s() * len * scale});
            }
            next.push_back(points.back());
            points = std::move(next);
            scale *= 0.9f;
        }
        for (std::size_t i = 0; i + 1 < points.size(); ++i) out.push_back({points[i], points[i + 1], width, light});
        return points;
    };
    const P start{foot[0] + s() * 0.25f * top, foot[1] + top, foot[2] + s() * 0.25f * top};
    const auto main_points = channel(start, foot, 7, 0.32f, 1.f, 1.f);
    const int branches = 3 + static_cast<int>(u() * 3.99f);
    for (int i = 0; i < branches; ++i) {
        const std::size_t at = static_cast<std::size_t>((0.08f + 0.6f * u()) * static_cast<float>(main_points.size() - 1));
        const P& from = main_points[at];
        const float remaining = from[1] - foot[1];
        const float length = remaining * (0.25f + 0.35f * u());
        const P to{from[0] + s() * length * 0.8f, from[1] - length * (0.6f + 0.3f * u()), from[2] + s() * length * 0.8f};
        const auto branch = channel(from, to, 5, 0.3f, 0.55f, 0.45f + 0.25f * u());
        if (u() < 0.5f) { // a fork off the branch
            const P& f = branch[branch.size() / 2];
            const float l2 = length * 0.4f;
            channel(f, {f[0] + s() * l2, f[1] - l2 * 0.8f, f[2] + s() * l2}, 4, 0.3f, 0.35f, 0.3f);
        }
    }
    return out;
}

} // namespace skate3::render
