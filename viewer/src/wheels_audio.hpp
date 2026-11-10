#pragma once
// Sk8::Audio::SFXObj_Wheels: the free-spinning wheel voices (in the air, in a manual, holding the board).
//
// RECOVERED (TU3 IDB copy; research/SOUND_PROGRESS.md "Skating"):
//  * ProcessUpdate 824CDC70 runs ProcessWheels for InAir (PlayerPhysics in-air flag), InManual (performing a manual)
//    and HoldingBoard (local, wipeout-seen + holding, or skitching).
//  * ProcessWheels 824CDD28: on the rising edge of a type's condition a voice starts on one of the two wheels.big
//    samples, alternating (mbPlayData1 toggles each start), at sampleLength x (1 - clamp(kmh / 50)) (aud_general
//    `wheels` field low half 0x91829954 = 50 km/h; HoldingBoard caps the fraction at 0.26). While the condition holds the
//    voice follows Wheels MixMap output 1 (5 while performing a trick, 6 holding, 7 skitching) for volume and output 2
//    for pitch; a voice that reached its end is freed and not restarted until the condition drops and returns.
//  * MixMap object: SFXObj_Wheels = state 1 object 2 (0x40010020). Samples: Whls_spins_Jump_1 / Whls_spins_Man_1
//    (db.big aud_general `wheels`), decoded by tools/prepare_wheels_audio.py.
// HOST / PROVISIONAL: TU3 seeks with the .sek table inside the compressed stream; the port starts the decoded PCM at
// the same sample offset. The first start uses sample 0 (the initial mbPlayData1 is not recovered). Rendered dry on
// its own stereo stream (the Wheels submix voice and its output-4 level are not modelled). HoldingBoard needs the
// skitch / board-hold state, which the port does not publish yet (never starts).
#include "aems_flip_audio.hpp"
#include "music_stream.hpp" // load_music_wav

namespace skate3::viewer::audio {

struct WheelsFrame {
    float speed{};                  // m/s
    bool in_air{}, in_manual{}, holding{}, performing_trick{}, skitching{};
};
// level3: UpdateSubmix 824CE488 posts the Wheels submix env Sen0 (plugin 4) = GetVolumeFromMixer(3) / 32767.
struct WheelsMix { std::int32_t level1{}, level5{}, level6{}, level7{}, pitch2{4096}, level3{}; };

class WheelsAudio {
    struct Voice { std::shared_ptr<const MusicPcm> pcm; double pos{}; float gain{}, pitch{1.f}; bool done{}; };
    std::array<std::shared_ptr<const MusicPcm>, 2> samples_;
    std::array<std::optional<Voice>, 3> voices_;
    std::array<bool, 3> playing_{};
    bool play_data1_{true};
    float base_gain_{}, user_gain_{1.f};
    std::unique_ptr<WinMmStereoBlockOutput> output_;
    mutable std::mutex mutex_;
    std::uint64_t starts_{};
    float peak_{};
    // The Wheels submix (CreateWheelsSubmix 824CE108: Sub0 -> PI20 -> PI20 -> Sen0 FlangeSub A -> Sen0 env -> Pn21 -> Sen0)
    // feeds the environment bus at Wheels level 3 (UpdateSubmix 824CE488).
    float env_level_{};
    std::shared_ptr<EnvSendQueue> env_queue_;
    std::uint32_t env_probe_{};

    void render(std::array<float, kAemsFlipBlockSamples>& block) {
        std::lock_guard lock(mutex_);
        if (!env_queue_ && env_probe_++ % 64u == 0u)
            if (const auto env = SharedEnvBus::current()) env_queue_ = env->register_producer();
        env_detail::Mono send{};
        for (auto& v : voices_) {
            if (!v || v->done) continue;
            const auto& lr = v->pcm->lr;
            const double step = v->pitch * static_cast<double>(v->pcm->rate) / 48000.0;
            const float g = v->gain * base_gain_ * user_gain_;
            for (std::size_t i = 0; i < kAemsFlipBlockFrames; ++i) {
                const auto at = static_cast<std::size_t>(v->pos);
                if (at + 1 >= v->pcm->frames()) { v->done = true; break; }
                const float t = static_cast<float>(v->pos - static_cast<double>(at));
                const float s = (lr[at * 2] + (lr[at * 2 + 2] - lr[at * 2]) * t) * (1.f / 32768.f) * g;
                block[i * 2] += s; block[i * 2 + 1] += s;
                send[i] += s * env_level_;
                peak_ = std::max(peak_, std::abs(s));
                v->pos += step;
            }
        }
        if (env_queue_) env_queue_->push(send);
    }
    void process(std::size_t type, bool play, float speed, std::int32_t level, std::int32_t pitch) {
        auto& playing = playing_[type];
        auto& voice = voices_[type];
        if (!playing) {
            if (!play) return;
            playing = true;
            float frac = std::clamp(speed * 3.6f / 50.f, 0.f, 1.f);
            if (type == 2 && frac > 0.26f) frac = 0.26f;
            const auto& pcm = samples_[play_data1_ ? 0 : 1];
            play_data1_ = !play_data1_;
            if (!pcm) return;
            voice = Voice{pcm, static_cast<double>(pcm->frames()) * (1.0 - frac), 0.f, 1.f, false};
            ++starts_;
            std::cout << "WHEELS start type " << type << " kmh " << speed * 3.6f << " offset " << (1.0 - frac) << '\n';
            return;
        }
        if (play) {
            if (!voice) return;
            if (voice->done) { voice.reset(); return; } // FreeWheelVoice: no restart until the condition drops
            voice->gain = static_cast<float>(std::clamp(level, 0, 32767)) / 32767.f;
            voice->pitch = static_cast<float>(std::clamp(pitch, 0, 16384)) / 4096.f;
            return;
        }
        voice.reset();
        playing = false;
    }
public:
    WheelsAudio(const std::filesystem::path& decoded, float gain) : base_gain_(std::clamp(gain, 0.f, 1.f)) {
        samples_[0] = load_music_wav(decoded / "Whls_spins_Jump_1.wav");
        samples_[1] = load_music_wav(decoded / "Whls_spins_Man_1.wav");
        if (!samples_[0] || !samples_[1]) throw std::runtime_error("decoded wheel-spin samples missing (tools/prepare_audio.py --only wheels)");
        output_ = std::make_unique<WinMmStereoBlockOutput>([this](auto& block) { render(block); });
    }
    void set_user_gain(float gain) { std::lock_guard lock(mutex_); user_gain_ = std::clamp(std::isfinite(gain) ? gain : 0.f, 0.f, 1.f); }
    // Once per frame after the MixMap tick (ProcessUpdate).
    void update(const WheelsFrame& f, const WheelsMix& mix) {
        std::lock_guard lock(mutex_);
        env_level_ = static_cast<float>(std::clamp(mix.level3, 0, 32767)) / 32767.f;
        const auto level = f.performing_trick ? mix.level5 : f.holding ? mix.level6 : f.skitching ? mix.level7 : mix.level1;
        process(0, f.in_air, f.speed, level, mix.pitch2);
        process(1, f.in_manual, f.speed, level, mix.pitch2);
        process(2, f.holding || f.skitching, f.speed, level, mix.pitch2);
    }
    std::uint64_t starts() const { return starts_; }
    float peak() const { std::lock_guard lock(mutex_); return peak_; }
    bool output_failed() const { return output_ && output_->failed(); }
};

} // namespace skate3::viewer::audio
