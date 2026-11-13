// The MAIN-state mixer objects' frame on the game's MixMap, for the sounds on the audio engine: TU3's SFXObj_Jitter
// (object 14) and SFXObj_VU (object 10), which live in the engine (rwac/skate3_main_objects.hpp), stepped once per
// audio update and written to the MixMap as DMix inputs before its tick. TU3 runs UpdateParams in one of the two
// alternating update groups (AudioSystem::Update 0x82485190: a frame over 0.02 s runs both), so at 60 Hz the jitterers
// step 30 times a second, as BoardRollingAudio's SkateBoard port does.
#pragma once

#include "grain_audio_output.hpp"
#include "rwac/audio_engine.hpp"

#include <array>
#include <cstdint>

namespace skate3::viewer::audio {

class MainMixObjects {
    bool toggle_{};

public:
    // `music_vu`: the Music Master VuMeter's RMS averaged over channels 0..4 (MusicStream::vu), 0 with no music.
    void update(BoardRollingAudio& mixer, float dt, float music_vu) {
        if (!rwac::AudioEngine::enabled()) return;
        if (!(static_cast<double>(dt) > 0.02)) {
            toggle_ = !toggle_;
            if (!toggle_) return;
        } else {
            toggle_ = false;
        }
        std::array<std::int32_t, 16> jitter;
        jitter.fill(-1);
        std::array<std::int32_t, 2> vu{};
        {
            auto& e = rwac::AudioEngine::get();
            auto guard = e.lock();
            if (!e.jitter.init(e.vault)) return; // db.big not open yet
            e.jitter.update(e.rng, [&](std::int32_t index, std::int32_t value) {
                if (index >= 0 && static_cast<std::size_t>(index) < jitter.size()) jitter[static_cast<std::size_t>(index)] = value;
            });
            // HOST: the speech master's VU is 0 (no speech system in the port).
            e.vu.update(e.vault, music_vu, 0.f, [&](std::int32_t index, std::int32_t value) { vu[static_cast<std::size_t>(index)] = value; });
        }
        constexpr auto jitter_object = mixmap_keys::obj(0, 14), vu_object = mixmap_keys::obj(0, 10);
        for (std::size_t i = 0; i < jitter.size(); ++i)
            if (jitter[i] >= 0) mixer.mix_input(jitter_object, i, jitter[i]);
        mixer.mix_input(vu_object, 0, vu[0]);
        mixer.mix_input(vu_object, 1, vu[1]);
    }
};

} // namespace skate3::viewer::audio
