#include "../../viewer/src/aems_flip_audio.hpp"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <thread>

int main(int argc, char** argv) {
    if (argc != 4) {
        std::cerr << "Usage: skate3_grind_audio_probe DB.BIG AUDIOFILES.BIG DECODED_GRINDS_DIR\n";
        return 2;
    }
    try {
        skate3::viewer::audio::AemsGrindAudio audio(argv[1], argv[2], argv[3], 0.002f);
        audio.set_user_gain(0.25f);
        skate3::viewer::audio::RailGrindMixUpdate mix;
        mix.grinding = true;
        mix.raw = 32768;
        mix.level = mix.level5 = mix.level6 = 24576;
        mix.pitch = 4096;
        mix.filter3 = mix.filter4 = 18000;
        for (int tick = 0; tick < 90; ++tick) {
            audio.update(true, 1, 4, 8.f, mix);
            std::this_thread::sleep_for(std::chrono::milliseconds(17));
        }
        audio.update(false, 1, 4, 0.f, mix);
        std::this_thread::sleep_for(std::chrono::milliseconds(180));
        if (audio.output_failed()) {
            std::cerr << "GRIND_AUDIO_PROBE device output failed\n";
            return 1;
        }
        std::cout << "GRIND_AUDIO_PROBE posts=" << audio.posts() << " releases=" << audio.releases()
                  << " device_failed=0\n";
    } catch (const std::exception& e) {
        std::cerr << "GRIND_AUDIO_PROBE error: " << e.what() << '\n';
        return 1;
    }
}
