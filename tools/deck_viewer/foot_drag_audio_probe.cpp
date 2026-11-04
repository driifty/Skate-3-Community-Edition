#include "../../viewer/src/aems_flip_audio.hpp"

#include <chrono>
#include <iostream>
#include <thread>

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "Usage: skate3_foot_drag_audio_probe AUDIOFILES.BIG DECODED_FOOT_DRAG_DIR\n";
        return 2;
    }
    try {
        skate3::viewer::audio::AemsFootDragAudio audio(argv[1], argv[2], 0.002f);
        audio.set_user_gain(0.25f);
        skate3::viewer::audio::FootDragMixUpdate mix;
        mix.brake_level = mix.manual_level = mix.level18 = 24576;
        mix.filter16 = mix.filter17 = 18000;
        mix.pitch = 4096;
        for (std::int32_t surface = 0; surface <= 4; ++surface) {
            for (int tick = 0; tick < 30; ++tick) {
                audio.update(true, false, 8.f, surface, mix);
                std::this_thread::sleep_for(std::chrono::milliseconds(17));
            }
            const auto players = audio.debug_players();
            std::cout << "FOOT_DRAG_AUDIO_PROBE surface=" << surface << " runtime voices=" << audio.active_voice_count() << " players=";
            for (const auto& player : players)
                std::cout << " [selector=" << player[1] << " entries=" << player[2] << " voice=" << player[3]
                          << " slot=" << player[4] << ']';
            std::cout << '\n';
            audio.update(false, false, 0.f, surface, mix);
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(180));
        if (audio.output_failed()) {
            std::cerr << "FOOT_DRAG_AUDIO_PROBE device output failed\n";
            return 1;
        }
        if (!audio.pcm_active()) {
            std::cerr << "FOOT_DRAG_AUDIO_PROBE produced no nonzero PCM\n";
            return 1;
        }
        std::cout << "FOOT_DRAG_AUDIO_PROBE posts=" << audio.posts() << " releases=" << audio.releases()
                  << " pcm_active=1 device_failed=0\n";
    } catch (const std::exception& e) {
        std::cerr << "FOOT_DRAG_AUDIO_PROBE error: " << e.what() << '\n';
        return 1;
    }
}
