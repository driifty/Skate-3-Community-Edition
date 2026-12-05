// SPDX-License-Identifier: GPL-3.0-only
// ==== weather ==== render/weather.hpp (research/modding/WEATHER.md): the weather system's ramps, its lightning and the thunder's delay,
// with no window, GPU or game files. ctest weather_system.
#include "skate3/render/weather.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); ++failures; }
}
using skate3::render::HostLighting;
using skate3::render::WeatherSystem;
HostLighting::Weather weather(int kind, float intensity = 0.5f) { return {kind, intensity}; }
constexpr double step = 1.0 / 60.0;
const std::array<float, 3> camera{100.f, 5.f, -40.f};
} // namespace

int main() {
    { // a new scene starts at the setting's full amount; snow lies at once, nothing is wet
        WeatherSystem w(7);
        w.update(step, weather(1, 1.f), camera);
        const auto f = w.frame();
        check(f.kind == 1 && f.amount == 1.f && f.snow == 1.f && f.wet == 0.f, "scene start: full snow at once");
    }
    { // a change in the game ramps: rain comes in over 8 s, the ground soaks in ~20 s; then Clear: the rain stops over 8 s and the ground dries
        WeatherSystem w(7);
        w.update(step, weather(0), camera);
        check(w.frame().amount == 0.f, "clear: nothing falls");
        for (int i = 0; i < 4 * 60; ++i) w.update(step, weather(2, 1.f), camera);
        check(w.frame().kind == 2 && w.frame().amount > 0.45f && w.frame().amount < 0.55f, "rain half in after 4 s");
        for (int i = 0; i < 30 * 60; ++i) w.update(step, weather(2, 1.f), camera);
        check(w.frame().amount == 1.f && w.frame().wet == 1.f, "rain in and the ground soaked after 34 s");
        for (int i = 0; i < 9 * 60; ++i) w.update(step, weather(0), camera);
        check(w.frame().amount == 0.f && w.frame().wet > 0.5f, "clear: the rain stopped in 8 s, the ground still wet");
        for (int i = 0; i < 120 * 60; ++i) w.update(step, weather(0), camera);
        check(w.frame().wet == 0.f, "the ground dry after two minutes");
    }
    { // snow -> rain: the snow stops before the rain starts
        WeatherSystem w(7);
        w.update(step, weather(1), camera);
        for (int i = 0; i < 4 * 60; ++i) w.update(step, weather(2), camera);
        check(w.frame().kind == 1 && w.frame().amount < 0.6f, "snow fading out first");
        for (int i = 0; i < 10 * 60; ++i) w.update(step, weather(2), camera);
        check(w.frame().kind == 2, "then rain");
    }
    { // only a thunderstorm makes lightning
        for (const int kind : {0, 1, 2}) {
            WeatherSystem w(11);
            int thunder = 0, bolts = 0;
            for (int i = 0; i < 10 * 60 * 60; ++i) {
                thunder += static_cast<int>(w.update(step, weather(kind, 1.f), camera).size());
                bolts += w.frame().bolt || w.frame().flash > 0.f;
            }
            check(thunder == 0 && bolts == 0, "no lightning without a thunderstorm");
        }
    }
    { // a forced strike: its thunder comes distance / 343 m/s after the flash
        for (const float distance : {300.f, 1715.f, 4000.f}) {
            WeatherSystem w(3);
            w.update(step, weather(2), camera);
            w.force_strike(distance, 0.4f);
            double t = 0.0, flash_at = -1.0, thunder_at = -1.0;
            float thunder_distance = 0.f;
            for (int i = 0; i < 20 * 60 && thunder_at < 0.0; ++i) {
                const auto due = w.update(step, weather(2), camera);
                t += step;
                if (flash_at < 0.0 && w.frame().flash > 0.f) flash_at = t;
                if (!due.empty()) { thunder_at = t; thunder_distance = due.front().distance; }
            }
            const double expected = distance / skate3::render::weather_speed_of_sound;
            char what[96];
            std::snprintf(what, sizeof what, "thunder of a %.0f m strike %.2f s after its flash", distance, expected);
            check(flash_at > 0.0 && thunder_at > 0.0 && std::abs((thunder_at - flash_at) - expected) <= 2.5 * step && thunder_distance == distance, what);
        }
    }
    { // a thunderstorm: strikes at random, each thunder after its own flash, nearer = louder; one seed, one storm
        const auto run = [](std::uint32_t seed) {
            WeatherSystem w(seed);
            std::vector<float> heard;
            for (int i = 0; i < 5 * 60 * 60; ++i)
                for (const auto& t : w.update(step, weather(3, 1.f), camera)) {
                    heard.push_back(t.distance);
                    check(t.distance >= 250.f && t.distance <= 6000.f, "strikes within 0.25 .. 6 km");
                    check(t.loudness > 0.f && t.loudness <= 1.f, "thunder loudness 0..1");
                }
            return heard;
        };
        const auto a = run(5), b = run(5);
        check(a.size() >= 15 && a.size() <= 80, "a heavy storm: about one strike every 7 s");
        check(a == b, "one seed gives one storm");
    }
    { // the bolt: one seed one shape, from the cloud base down to its foot
        const std::array<float, 3> foot{1000.f, -20.f, 300.f};
        const auto a = skate3::render::weather_bolt(42, foot, 800.f), b = skate3::render::weather_bolt(42, foot, 800.f);
        check(!a.empty() && a.size() == b.size(), "bolt: same seed, same segments");
        bool reaches = false;
        float top = -1e9f;
        for (const auto& s : a) {
            if (s.b == foot) reaches = true;
            top = std::max(top, std::max(s.a[1], s.b[1]));
        }
        check(reaches, "bolt: the main channel ends at its foot");
        check(top > foot[1] + 600.f, "bolt: it starts up at the cloud base");
    }
    std::printf(failures ? "weather tests: %d failed\n" : "weather tests: all passed\n", failures);
    return failures ? 1 : 0;
}
