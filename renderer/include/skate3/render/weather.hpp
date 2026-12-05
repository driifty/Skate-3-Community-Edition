// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// ==== weather ==== (the Weather mod, Game Settings > Mods > Weather; research/modding/WEATHER.md). HOST presentation only, not retail:
// nothing here is read by the simulation, scoring, replays or online play, and its randomness is its own (std::mt19937), never the
// game's.
//  - WeatherSystem::update (main thread, once a frame): how much falls (ramps on a change), the snow lying and the wet ground (build up
//    slower, go slower), the overcast and a sunny day's light, and the clouds' look moving to the new weather's; the lightning (a
//    thunderstorm only): strikes at random, each a few return strokes, its flash on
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

    // The player's board this frame (main.cpp: the physics lab's wheels, read only; valid false: none), before update: the renderer marks
    // their tracks in lying snow, and update throws spray off them on wet ground.
    void board(const HostWeatherWheels& wheels) { frame_.wheels = wheels; }
    // The player's feet this frame (main.cpp: off the board, read only), before update: update sees each foot plant and leaves a
    // footprint (frame().footprints) for the renderer to press into lying snow.
    void feet(const HostWeatherFeet& feet) { frame_.feet = feet; }

    // dt: the frame's presentation seconds; weather: the setting (HostLighting::weather); camera: the listener / viewer (world).
    // Returns the thunder due this frame.
    std::vector<WeatherThunder> update(double dt, const HostLighting::Weather& weather, const std::array<float, 3>& camera) {
        std::vector<WeatherThunder> due;
        if (weather.off) { // the Weather mod or the Graphics Overhaul is off: nothing falls, lies, is wet or flashes, from this frame on (no frame cost)
            const float time = frame_.time;
            frame_ = HostWeatherFrame{};
            frame_.time = time;
            wet_ = 0.f;
            strikes_.clear();
            drops_.clear();
            spray_.fill(0.f);
            foot_ = {};
            ground_.reset();
            forced_.reset();
            settle_ = true; // (switched on again: the setting's full amount at once)
            return due;
        }
        const float step = static_cast<float>(std::clamp(dt, 0.0, 0.25));
        const int setting = std::clamp(weather.kind, 0, weather_kinds - 1);
        // what falls: snow, rain or a storm's rain; clear, cloudy and sunny skies drop nothing
        const int wanted = setting >= weather_kind_snow && setting <= weather_kind_storm ? setting : weather_kind_clear;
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
        // The sky: the overcast comes and goes in 8 s (as the fall does), a sunny day's light too; the clouds' look moves to the new
        // weather's (a few seconds), taken at once while no cloud shows.
        const bool covered = setting != weather_kind_clear && setting != weather_kind_sunny;
        if (covered) blend_look(sky_look(setting, intensity), frame_.overcast <= 0.f ? 1.f : 1.f - std::exp(-step / 4.f));
        frame_.overcast = approach(frame_.overcast, covered ? 1.f : 0.f, step / 8.f);
        frame_.sunshine = approach(frame_.sunshine, setting == weather_kind_sunny ? 1.f : 0.f, step / 8.f);
        if (settle_) { // a new scene: everything at its target at once
            settle_ = false;
            frame_.kind = wanted;
            frame_.amount = wanted ? 1.f : 0.f;
            frame_.snow = wanted == 1 ? 0.6f + 0.4f * intensity : 0.f;
            wet_ = wanted >= 2 ? 0.7f + 0.3f * intensity : 0.f;
            frame_.overcast = covered ? 1.f : 0.f;
            frame_.sunshine = setting == weather_kind_sunny ? 1.f : 0.f;
            if (covered) blend_look(sky_look(setting, intensity), 1.f);
        }
        frame_.time = std::fmod(frame_.time + step, 1200.f); // the drops' clock (kept small for the shader's precision)
        splash(step, intensity);
        steps(step);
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
        f.splashes.reserve(drops_.size());
        for (const auto& d : drops_) f.splashes.push_back({d.position, d.velocity, d.age / d.life, d.size});
        return f;
    }
    std::size_t splash_count() const { return drops_.size(); }

    // The spray's numbers (WEATHER.md "Splashes"): drops a second off each wheel on the ground per m/s of the board's speed on fully wet
    // ground, at most this many alive.
    static constexpr float splash_rate = 30.f;
    static constexpr std::size_t splash_most = 2400;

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
    // The clouds of each covered sky (HOST display choices): snow's pale and bright, rain's grey, a storm's dark; cloudy's whiter the
    // lighter it is, scattered clouds with blue between at its lightest and one grey deck at its heaviest, the sun mostly out when light.
    struct Look {
        std::array<float, 3> cloud;
        float sun_loss, sky_lift, cover, broken;
    };
    static Look sky_look(int setting, float i) {
        const auto tint = [](std::array<float, 3> c, float scale) { for (auto& v : c) v *= scale; return c; };
        switch (setting) {
        case weather_kind_snow: return {tint({0.80f, 0.82f, 0.86f}, 1.f - 0.12f * i), 0.55f + 0.3f * i, 0.45f, 0.8f + 0.2f * i, 0.f};
        case weather_kind_storm: return {tint({0.38f, 0.40f, 0.45f}, 1.f - 0.25f * i), 0.95f, 0.25f, 0.8f + 0.2f * i, 0.f};
        case weather_kind_cloudy:
            return {tint({0.84f, 0.86f, 0.90f}, 1.f - 0.32f * i), 0.1f + 0.75f * i, 0.1f + 0.1f * i, 0.75f + 0.25f * i,
                    std::clamp(1.1f - 1.1f * i, 0.f, 1.f)};
        default: return {tint({0.58f, 0.60f, 0.64f}, 1.f - 0.25f * i), 0.75f + 0.2f * i, 0.25f, 0.8f + 0.2f * i, 0.f}; // rain
        }
    }
    void blend_look(const Look& to, float k) {
        const auto mix = [k](float& v, float t) { v += (t - v) * k; };
        for (std::size_t c = 0; c < 3; ++c) mix(frame_.cloud[c], to.cloud[c]);
        mix(frame_.sun_loss, to.sun_loss);
        mix(frame_.sky_lift, to.sky_lift);
        mix(frame_.cover, to.cover);
        mix(frame_.broken, to.broken);
    }
    float uniform() { return std::uniform_real_distribution<float>(0.f, 1.f)(rng_); }

    // The spray off the wheels on wet ground (not on snow): drops leave each wheel that is down, more and faster the faster the board
    // goes (none below 0.8 m/s), thrown up and out to the sides and lagging behind the board, falling under gravity until they reach
    // the ground they left (or their life, 0.3..0.65 s, ends).
    struct Drop {
        std::array<float, 3> position{}, velocity{};
        float age = 0.f, life = 0.5f, size = 0.01f, floor = 0.f;
    };
    void splash(float step, float intensity) {
        for (auto& d : drops_) {
            d.age += step;
            d.velocity[1] -= 9.81f * step;
            for (std::size_t c = 0; c < 3; ++c) d.position[c] += d.velocity[c] * step;
        }
        std::erase_if(drops_, [](const Drop& d) { return d.age >= d.life || d.position[1] < d.floor; });
        const auto& w = frame_.wheels;
        const float wet = frame_.kind == 1 ? 0.f : wet_;
        if (!w.valid || wet <= 0.05f || step <= 0.f) { spray_.fill(0.f); return; }
        const float vx = w.velocity[0], vz = w.velocity[2];
        const float speed = std::sqrt(vx * vx + vz * vz);
        if (speed < 0.8f) { spray_.fill(0.f); return; }
        const float ax = vx / speed, az = vz / speed; // along the board's travel; (az, -ax) across it
        const float rate = splash_rate * std::min(speed, 14.f) * wet * (0.7f + 0.3f * intensity);
        for (std::size_t i = 0; i < 4; ++i) {
            if (!w.down[i]) { spray_[i] = 0.f; continue; }
            spray_[i] += rate * step;
            while (spray_[i] >= 1.f) {
                spray_[i] -= 1.f;
                if (drops_.size() >= splash_most) continue;
                Drop d;
                const float side = uniform() * 2.f - 1.f;
                d.position = {w.position[i][0] + side * 0.02f * az, w.position[i][1] - 0.02f, w.position[i][2] - side * 0.02f * ax};
                d.floor = w.position[i][1] - 0.06f;
                const float carry = 0.25f + 0.35f * uniform(); // of the board's speed: the drops lag behind it
                const float lift = (0.45f + 0.12f * speed) * (0.4f + 0.8f * uniform());
                const float out = (0.2f + 0.08f * speed) * (uniform() * 2.f - 1.f);
                d.velocity = {vx * carry + out * az, lift, vz * carry - out * ax};
                d.life = 0.3f + 0.35f * uniform();
                d.size = 0.006f + 0.009f * uniform();
                drops_.push_back(d);
            }
        }
    }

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
    std::vector<Drop> drops_;
    std::array<float, 4> spray_{}; // each wheel's drops owed (fractions carried from frame to frame)

    // The feet's plants (user, 2026-12-05: "footsteps for snow"): the ground under the walker is followed as the lowest toe seen (down at
    // once, up at most 0.6 m/s: a step up); a foot is planted while its toe is within 3 cm of it. Each new plant (or a planted foot that
    // slid 30 cm) leaves a footprint: the sole's centre between the foot part and the toe, headed from the one to the other, and which
    // foot. The frame keeps the last 16. (Height only: the skater's walk and jog slide the stance foot a little, so its speed says nothing.)
    struct FootState {
        std::array<float, 3> print{};
        bool planted = false, printed = false;
    };
    void steps(float step) {
        const auto& f = frame_.feet;
        if (!f.walking || step <= 0.f) { foot_ = {}; ground_.reset(); return; }
        const float low = std::min(f.toe[0][1], f.toe[1][1]);
        ground_ = ground_ ? std::min(low, *ground_ + 0.6f * step) : low;
        for (std::size_t i = 0; i < 2; ++i) {
            auto& s = foot_[i];
            const auto& toe = f.toe[i];
            const bool planted = toe[1] - *ground_ < 0.03f;
            if (planted) {
                const float px = toe[0] - s.print[0], pz = toe[2] - s.print[2];
                if (!s.planted || !s.printed || px * px + pz * pz > 0.3f * 0.3f) {
                    float hx = toe[0] - f.heel[i][0], hz = toe[2] - f.heel[i][2];
                    const float len = std::sqrt(hx * hx + hz * hz);
                    if (len > 1e-3f) { hx /= len; hz /= len; } else { hx = 0.f; hz = 1.f; }
                    HostWeatherFootprint p;
                    p.centre = {0.5f * (toe[0] + f.heel[i][0]), 0.5f * (toe[2] + f.heel[i][2])};
                    p.heading = {hx, hz};
                    p.id = ++footprint_id_;
                    p.left = i == 0;
                    frame_.footprints.push_back(p);
                    if (frame_.footprints.size() > 16) frame_.footprints.erase(frame_.footprints.begin());
                    s.print = toe;
                    s.printed = true;
                }
            }
            s.planted = planted;
        }
    }
    std::array<FootState, 2> foot_{};
    std::optional<float> ground_; // the ground under the walker (the lowest toe, followed)
    std::uint32_t footprint_id_ = 0;
};

// ---- the wheels' tracks and the footprints in lying snow (the renderer: map binding 23, map.frag's snow). A square of `size` x `size`
// cells of `cell` metres (82 m) round the player, world-anchored and wrapped (cell (x, z) is texel (x mod size, z mod size)), so
// following the player moves no data: when they are more than a quarter of the square from the middle it re-centres and the cells that
// leave are cleared (they are the ones that come in). Two bytes a cell: R how deep the wheels cut the snow (0 untouched .. 255 to the
// ground): each wheel on the ground marks the line from where it was to where it is, 6 cm wide (the snow it pushes aside: wider than
// the wheel); a wheel off the ground, or one that jumped more than 1.5 m, starts a new line. G which footprint lies here (0 none, 1..255
// an entry of the renderer's print table: where, which way, which foot; map.frag draws the shoe print from its texture in the print's
// own frame), over the sole and one cell round it. The renderer uploads the changed rectangles (take_dirty).
class WeatherTracks {
public:
    static constexpr int size = 2048;
    static constexpr float cell = 0.04f;
    static constexpr int texel_bytes = 2;
    struct Rect { int x = 0, z = 0, w = 0, h = 0; }; // texels, inside the image

    WeatherTracks() : texels_(static_cast<std::size_t>(size) * size * texel_bytes, 0) {}

    bool placed() const { return placed_; }
    // The square's lower corner (world x / z, m); 1 / its size (m).
    float origin_x() const { return static_cast<float>(ox_) * cell; }
    float origin_z() const { return static_cast<float>(oz_) * cell; }
    static constexpr float inverse_span() { return 1.f / (static_cast<float>(size) * cell); }
    const std::uint8_t* data() const { return texels_.data(); } // RG rows of `size` texels
    // The wheels' cut at world (x, z): 0..255, 0 outside the square.
    std::uint8_t at(float x, float z) const {
        const int cx = cell_of(x), cz = cell_of(z);
        return inside(cx, cz) ? texels_[index(cx, cz)] : std::uint8_t{0};
    }
    // The footprint at world (x, z): its print-table id, 0 none.
    std::uint8_t print_at(float x, float z) const {
        const int cx = cell_of(x), cz = cell_of(z);
        return inside(cx, cz) ? texels_[index(cx, cz) + 1] : std::uint8_t{0};
    }

    // No tracks (the snow melted, a new scene).
    void clear() {
        std::fill(texels_.begin(), texels_.end(), std::uint8_t{0});
        placed_ = false;
        last_ = {};
        all_dirty_ = true;
    }

    // Keep the square round (x, z).
    void follow(float x, float z) {
        const int cx = cell_of(x), cz = cell_of(z);
        if (!placed_) {
            std::fill(texels_.begin(), texels_.end(), std::uint8_t{0});
            ox_ = cx - size / 2;
            oz_ = cz - size / 2;
            placed_ = true;
            all_dirty_ = true;
            return;
        }
        const int nx = std::abs(cx - (ox_ + size / 2)) > size / 4 ? cx - size / 2 : ox_;
        const int nz = std::abs(cz - (oz_ + size / 2)) > size / 4 ? cz - size / 2 : oz_;
        if (nx == ox_ && nz == oz_) return;
        if (std::abs(nx - ox_) >= size || std::abs(nz - oz_) >= size) {
            std::fill(texels_.begin(), texels_.end(), std::uint8_t{0});
            all_dirty_ = true;
        } else {
            // the cells that leave along x: their texel columns (all rows); then along z: texel rows (all columns)
            const auto columns = [&](int from, int to) { // cells [from, to)
                for (int c = from; c < to; ++c) {
                    const std::size_t t = static_cast<std::size_t>(wrap(c)) * texel_bytes;
                    for (int r = 0; r < size; ++r)
                        for (int b = 0; b < texel_bytes; ++b) texels_[static_cast<std::size_t>(r) * size * texel_bytes + t + b] = 0;
                }
                mark(from, oz_, to - from, size);
            };
            const auto rows = [&](int from, int to) {
                for (int c = from; c < to; ++c)
                    std::fill_n(texels_.begin() + static_cast<std::ptrdiff_t>(wrap(c)) * size * texel_bytes, size * texel_bytes, std::uint8_t{0});
                mark(ox_, from, size, to - from);
            };
            if (nx > ox_) columns(ox_, nx);
            else if (nx < ox_) columns(nx + size, ox_ + size);
            if (nz > oz_) rows(oz_, nz);
            else if (nz < oz_) rows(nz + size, oz_ + size);
        }
        ox_ = nx;
        oz_ = nz;
    }

    // Wheel `wheel` (0..3) is at `p` (world); down: on the ground (marks the line from its last place), else the line breaks.
    void wheel(std::size_t wheel, const std::array<float, 3>& p, bool down, float width = 0.06f) {
        if (wheel >= last_.size()) return;
        auto& last = last_[wheel];
        if (!down || !placed_) { last.reset(); return; }
        std::array<float, 2> from{p[0], p[2]};
        if (last) {
            const float dx = p[0] - (*last)[0], dz = p[2] - (*last)[1];
            if (dx * dx + dz * dz <= 1.5f * 1.5f) from = *last;
        }
        stamp(from, {p[0], p[2]}, 0.5f * width);
        last = std::array<float, 2>{p[0], p[2]};
    }

    // A footprint `id` (1..255): the cells within a sole `length` x `width` (m) round `centre` (world xz), its toe along `heading` (unit
    // xz), and one cell round it, take the id (the print itself is drawn from its texture).
    void footprint(std::array<float, 2> centre, std::array<float, 2> heading, std::uint8_t id, float length = 0.29f, float width = 0.11f) {
        if (!placed_ || id == 0) return;
        const float reach = 0.5f * length + 2.f * cell;
        const int x0 = std::max(cell_of(centre[0] - reach), ox_), x1 = std::min(cell_of(centre[0] + reach), ox_ + size - 1);
        const int z0 = std::max(cell_of(centre[1] - reach), oz_), z1 = std::min(cell_of(centre[1] + reach), oz_ + size - 1);
        if (x0 > x1 || z0 > z1) return;
        bool changed = false;
        for (int cz = z0; cz <= z1; ++cz)
            for (int cx = x0; cx <= x1; ++cx) {
                const float px = (static_cast<float>(cx) + 0.5f) * cell - centre[0], pz = (static_cast<float>(cz) + 0.5f) * cell - centre[1];
                const float along = px * heading[0] + pz * heading[1], across = -px * heading[1] + pz * heading[0];
                // inside the sole's box grown by a cell and a half (a cell's centre can lie outside a sole that covers part of it)
                if (std::abs(along) > 0.5f * length + 1.5f * cell || std::abs(across) > 0.5f * width + 1.5f * cell) continue;
                auto& texel = texels_[index(cx, cz) + 1];
                if (texel != id) { texel = id; changed = true; }
            }
        if (changed) mark(x0, z0, x1 - x0 + 1, z1 - z0 + 1);
    }
    // Footprint `id` is to be reused: its cells round `centre` let go of it.
    void forget_print(std::uint8_t id, std::array<float, 2> centre, float reach = 0.3f) {
        if (!placed_ || id == 0) return;
        const int x0 = std::max(cell_of(centre[0] - reach), ox_), x1 = std::min(cell_of(centre[0] + reach), ox_ + size - 1);
        const int z0 = std::max(cell_of(centre[1] - reach), oz_), z1 = std::min(cell_of(centre[1] + reach), oz_ + size - 1);
        bool changed = false;
        for (int cz = z0; cz <= z1; ++cz)
            for (int cx = x0; cx <= x1; ++cx) {
                auto& texel = texels_[index(cx, cz) + 1];
                if (texel == id) { texel = 0; changed = true; }
            }
        if (changed) mark(x0, z0, x1 - x0 + 1, z1 - z0 + 1);
    }

    // The rectangles changed since the last call (texels, inside the image); everything when a whole-square change happened.
    std::vector<Rect> take_dirty() {
        std::vector<Rect> out;
        if (all_dirty_) out.push_back({0, 0, size, size});
        else out = std::move(dirty_);
        dirty_.clear();
        all_dirty_ = false;
        return out;
    }

private:
    static int cell_of(float v) { return static_cast<int>(std::floor(v / cell)); }
    static int wrap(int c) { const int m = c % size; return m < 0 ? m + size : m; }
    bool inside(int cx, int cz) const { return placed_ && cx >= ox_ && cx < ox_ + size && cz >= oz_ && cz < oz_ + size; }
    std::size_t index(int cx, int cz) const {
        return (static_cast<std::size_t>(wrap(cz)) * size + static_cast<std::size_t>(wrap(cx))) * texel_bytes;
    }
    // cells [x, x + w) x [z, z + h) changed: their texel rectangles (split where they wrap)
    void mark(int x, int z, int w, int h) {
        if (all_dirty_ || w <= 0 || h <= 0) return;
        for (int xs = x; xs < x + w;) {
            const int tx = wrap(xs), wx = std::min(x + w - xs, size - tx);
            for (int zs = z; zs < z + h;) {
                const int tz = wrap(zs), wz = std::min(z + h - zs, size - tz);
                dirty_.push_back({tx, tz, wx, wz});
                zs += wz;
            }
            xs += wx;
        }
        if (dirty_.size() > 256) { dirty_.clear(); all_dirty_ = true; }
    }
    // A capsule of `radius` round the segment a..b (world xz), soft over one cell at its edge; kept at the larger value.
    void stamp(std::array<float, 2> a, std::array<float, 2> b, float radius) {
        const float reach = radius + cell;
        const int x0 = std::max(cell_of(std::min(a[0], b[0]) - reach), ox_), x1 = std::min(cell_of(std::max(a[0], b[0]) + reach), ox_ + size - 1);
        const int z0 = std::max(cell_of(std::min(a[1], b[1]) - reach), oz_), z1 = std::min(cell_of(std::max(a[1], b[1]) + reach), oz_ + size - 1);
        if (x0 > x1 || z0 > z1) return;
        const float ex = b[0] - a[0], ez = b[1] - a[1], len2 = ex * ex + ez * ez;
        bool changed = false;
        for (int cz = z0; cz <= z1; ++cz)
            for (int cx = x0; cx <= x1; ++cx) {
                const float px = (static_cast<float>(cx) + 0.5f) * cell - a[0], pz = (static_cast<float>(cz) + 0.5f) * cell - a[1];
                const float t = len2 > 0.f ? std::clamp((px * ex + pz * ez) / len2, 0.f, 1.f) : 0.f;
                const float dx = px - ex * t, dz = pz - ez * t;
                const float d = std::sqrt(dx * dx + dz * dz);
                const float v = std::clamp((radius + 0.5f * cell - d) / cell, 0.f, 1.f);
                if (v <= 0.f) continue;
                auto& texel = texels_[index(cx, cz)];
                const auto value = static_cast<std::uint8_t>(std::lround(v * 255.f));
                if (value > texel) { texel = value; changed = true; }
            }
        if (changed) mark(x0, z0, x1 - x0 + 1, z1 - z0 + 1);
    }

    std::vector<std::uint8_t> texels_;
    int ox_ = 0, oz_ = 0;
    bool placed_ = false, all_dirty_ = true;
    std::array<std::optional<std::array<float, 2>>, 4> last_{};
    std::vector<Rect> dirty_;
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
