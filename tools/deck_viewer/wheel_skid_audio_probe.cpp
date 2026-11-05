#include "../../viewer/src/aems_flip_audio.hpp"

#include <chrono>
#include <iostream>
#include <thread>

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "Usage: skate3_wheel_skid_audio_probe AUDIOFILES.BIG DECODED_WHEEL_SKID_DIR\n";
        return 2;
    }
    try {
        skate3::viewer::audio::AemsSkidAudio audio(argv[1], argv[2], 0.002f);
        audio.set_user_gain(0.25f);
        skate3::viewer::audio::AemsSkidFrame frame;
        frame.speed = 12.f;
        frame.slip = 0.75f;
        frame.surface = 2;
        frame.soft_wheels = true;
        skate3::viewer::audio::SkidMixUpdate mix;
        mix.level4 = 24576;
        mix.filter11 = 25000;
        mix.filter12 = 0;
        mix.level13 = mix.level20 = 22000;
        mix.raw = 32767;
        mix.pitch = 4096;
        for (int tick = 0; tick < 90; ++tick) {
            audio.update(frame, mix);
            std::this_thread::sleep_for(std::chrono::milliseconds(17));
        }
        frame.slip = 0.f;
        audio.update(frame, mix);
        std::this_thread::sleep_for(std::chrono::milliseconds(180));
        if (audio.output_failed()) {
            std::cerr << "WHEEL_SKID_AUDIO_PROBE device output failed\n";
            return 1;
        }
        if (!audio.pcm_active()) {
            std::cerr << "WHEEL_SKID_AUDIO_PROBE produced no nonzero PCM\n";
            return 1;
        }
        std::cout << "WHEEL_SKID_AUDIO_PROBE posts=" << audio.posts() << " releases=" << audio.releases()
                  << " pcm_active=1 device_failed=0\n";
    } catch (const std::exception& e) {
        std::cerr << "WHEEL_SKID_AUDIO_PROBE error: " << e.what() << '\n';
        return 1;
    }
}
