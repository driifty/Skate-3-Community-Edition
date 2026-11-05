#include "../../viewer/src/collision_audio_output.hpp"

#include <array>
#include <chrono>
#include <iostream>
#include <thread>

int main(int argc, char** argv) {
    if (argc != 5) {
        std::cerr << "usage: skate3_collision_audio_probe <db.big> <audiofiles.big> <decoded-grains> <decoded-collision-banks>\n";
        return 2;
    }

    try {
        skate3::viewer::audio::BoardRollingAudio mixmap(argv[1], argv[3], 0.02f);
        skate3::viewer::audio::CollisionAudioOutput collision(argv[1], argv[2], argv[4]);
        skate3::viewer::audio::BoardAudioSpatialFrame spatial{};
        constexpr std::array<float, 3> position{0.f, 0.f, 0.f};
        constexpr std::array<bool, 4> contacts{true, true, true, true};
        // Audio surface tag 10 resolves to collision material 9 (metal), the retail
        // landing-flag material used by the reference Contacts test.
        constexpr std::array<std::uint32_t, 4> tags{10, 10, 10, 10};
        constexpr float dt = 1.f / 60.f;
        for (int frame = 0; frame < 50; ++frame)
            collision.update_landing(contacts, tags, true, false, false, false, {}, 0.f, false, dt, position, spatial, mixmap);
        collision.update_landing(contacts, tags, false, false, false, false, {}, 0.f, false, dt, position, spatial, mixmap);
        std::this_thread::sleep_for(std::chrono::milliseconds(250));

        std::cout << "COLLISION_AUDIO_PROBE impacts=" << collision.landing_impacts()
                  << " posts=" << collision.landing_posts()
                  << " takeoffs=" << collision.takeoff_posts()
                  << " voices=" << collision.voices_started()
                  << " nonzero=" << collision.nonzero_voices()
                  << " peak=" << collision.peak_sample() << '\n';
        return collision.landing_impacts() == 1 && collision.landing_posts() == 1 &&
               collision.voices_started() >= 3 && collision.nonzero_voices() > 0 ? 0 : 1;
    } catch (const std::exception& e) {
        std::cerr << "COLLISION_AUDIO_PROBE failed: " << e.what() << '\n';
        return 1;
    }
}
