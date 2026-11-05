#include "../../viewer/src/grain_player.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>

namespace audio = skate3::viewer::audio;

int main(int argc, char** argv) {
    auto check = [](bool ok, const char* message) {
        if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
    };
    audio::GrainRng rng;
    check(rng.draw() == 0 && rng.draw() == 1 && rng.draw() == 7, "AEMS six-word generator seed sequence");
    if (argc > 1) {
        const auto retail = audio::PcmMono::load_pcm16_wav(argv[1]);
        check(retail->rate == 44100 && retail->samples.size() == 860080, "retail asphalt grain WAV metadata and PCM load");
        check(retail->samples.front() != 0.f || retail->samples.back() != 0.f, "retail grain WAV has decoded samples");
    }

    auto source = std::make_shared<audio::PcmMono>();
    source->rate = 48000;
    source->duration = 2.f;
    source->samples.assign(96000, 0.25f);

    audio::GrainPlayer player;
    player.set_trace(true);
    player.set_record({1.f, 1.f, 0.f});
    player.bind(source, {0.02f, 0.03f, 0.01f, 0.5f, 0.05f}, rng);
    check(player.voices() == 1 && player.starts() == 1, "bind starts one grain in slot zero");

    audio::GrainBus bus{};
    player.render(bus);
    for (const auto s : bus[0]) check(s == 0.f, "new SndPlayer voice begins with a silent block");
    bus = {};
    player.render(bus);
    check(bus[0][128] > 0.f, "resampler and attack fader produce the bound PCM");

    for (unsigned block = 0; block < 100; ++block) {
        player.tick(256.f / 48000.f, rng);
        bus = {};
        player.render(bus);
        check(player.voices() <= 2, "retail grain player never exceeds two voices");
        for (const auto s : bus[0]) check(std::isfinite(s), "grain render remains finite");
    }
    check(player.starts() >= 2, "grain scheduler starts a replacement recording window");
    const auto events = player.take_events();
    bool saw_start = false, saw_release = false;
    for (const auto& e : events) {
        saw_start |= e.kind == audio::GrainEvent::Kind::start;
        saw_release |= e.kind == audio::GrainEvent::Kind::release;
    }
    check(saw_start && saw_release, "scheduler trace contains start and release transitions");

    player.stop();
    check(player.voices() == 0, "stop releases both scheduler slots");
    std::puts("PASS: GrainPlayer RNG, bind, resample/fade, schedule and stop");
}
