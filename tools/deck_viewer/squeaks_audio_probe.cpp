#include "../../viewer/src/aems_flip_audio.hpp"

#include <chrono>
#include <iostream>
#include <thread>

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "Usage: skate3_squeaks_audio_probe AUDIOFILES.BIG DECODED_SQUEAKS_DIR\n";
        return 2;
    }
    try {
        skate3::viewer::audio::AemsSqueaksAudio audio(argv[1], argv[2], 0.002f);
        audio.set_user_gain(0.25f);
        skate3::viewer::audio::AemsSqueakFrame frame;
        frame.speed = 8.f;
        frame.deck_tilt = 0.2f;
        frame.deck_spin = 1.5f;
        frame.wheel_count = 4;
        frame.feet_in_deck_box = {true, true};
        skate3::viewer::audio::SqueakMixUpdate mix;
        mix.level = 24576;
        mix.raw = 32767;
        mix.pitch = 4096;
        mix.filter11 = 25000;
        mix.filter12 = 0;
        for (int tick = 0; tick < 90; ++tick) {
            audio.update(frame, mix);
            std::this_thread::sleep_for(std::chrono::milliseconds(17));
        }
        frame.feet_in_deck_box = {false, true};
        audio.update(frame, mix);
        std::this_thread::sleep_for(std::chrono::milliseconds(180));
        if (audio.output_failed()) {
            std::cerr << "SQUEAKS_AUDIO_PROBE device output failed\n";
            return 1;
        }
        if (!audio.pcm_active()) {
            std::cerr << "SQUEAKS_AUDIO_PROBE produced no nonzero PCM\n";
            return 1;
        }
        std::cout << "SQUEAKS_AUDIO_PROBE posts=" << audio.posts() << " releases=" << audio.releases()
                  << " pcm_active=1 device_failed=0\n";
    } catch (const std::exception& e) {
        std::cerr << "SQUEAKS_AUDIO_PROBE error: " << e.what() << '\n';
        return 1;
    }
}
