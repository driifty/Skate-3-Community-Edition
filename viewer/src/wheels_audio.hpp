#pragma once
// Sk8::Audio::SFXObj_Wheels: the free-spinning wheel voices (in the air, in a manual, holding the board).
//
// RECOVERED (TU3 IDB copy; research/SOUND_PROGRESS.md "Skating"):
//  * ProcessUpdate 824CDC70 runs ProcessWheels for InAir (PlayerPhysics in-air flag +0x14C = the player record's
//    +0x184 bit 31), InManual and HoldingBoard (local, wipeout-seen + holding, or skitching), then UpdateSubmix.
//  * ProcessWheels 824CDD28: on the rising edge of a type's condition a voice starts on one of the two wheels.big
//    recordings (14.8 s spin-downs), alternating (mbPlayData1 +0x60 toggles each start; the constructor 824CD6F8 leaves
//    it 0, so the first start is the manual one), at mSampleLength x (1 - clamp(kmh / 50)) where mSampleLength is the
//    vault length word (aud_general `wheels` FD874514FD49261E / 8CC31309D10F1763 = 14 s) and 50 km/h = 4890392C91829954
//    (HoldingBoard caps the fraction at 0.26). StartWheelVoice 824CEAF0 builds SnP1 -> Rch0 -> Rsp0 -> Gai0 -> Sen0
//    (into the Wheels submix) and posts gain 0 / pitch 1; while the condition holds, UpdateWheelsVoice 824CEE00 posts
//    Wheels output 1 (5 while balancing a manual, 6 holding, 7 skitching) / 32767 to Gai0 (64-sample ramp) and output 2
//    / 4096 to Rsp0; a voice that reached its end is freed and not restarted until the condition drops and returns.
//    No fade-in: the recording itself spins down, and the start point moves with the speed.
//  * Wheels submix (CreateWheelsSubmix 824CE108): Sub0 -> PI20 -> HS20 -> Sen0 (FlangeSub A) -> Sen0 (env bus) -> Pn21
//    -> Sen0. UpdateSubmix 824CE488 each frame, x = min(time scale (controller +0xDC), 1), y = the wheel occlusion
//    (controller +0x2A8, sub_824B2088, BoardRollingAudio::wheel_occlusion): PI20 = x (4500 + (800 - 4500) y) Hz, gain
//    0.1, Q 20; HS20 = x 4000 Hz, gain 3 + (0.5 - 3) y (aud_general `wheels`: A8B931A1 800, AC1D35C4 4500, 6EF20A56
//    0.1, 73765924 20, 690900F2 4000, 418A5CF3 0.5, F58EFF7F 3); env send = Wheels level(3); pan = raw(0).
//    So wheels that face the listener sound bright (+9.5 dB shelf), wheels hidden under the deck dull (-6 dB).
//  * MixMap object: SFXObj_Wheels = state 1 object 2 (0x40010020); its output 1 also falls with PlayerPhysics input 3
//    (the same occlusion).
// HOST: TU3 seeks with the .sek table inside the compressed stream; the port starts the decoded PCM at the same time
// offset. The Pn21 pan (Wheels raw(0)) is folded to stereo with the AEMS mixer's equal-power law on its own stream;
// the FlangeSub A send (level(4)) is not modelled.
// HoldingBoard needs the skitch / board-hold state, which the port does not publish yet (never starts).
#include "aems_flip_audio.hpp"
#include "music_stream.hpp" // load_music_wav
#include "skate3/assets/game_data.hpp"

namespace skate3::viewer::audio {

struct WheelsFrame {
    float speed{};                  // m/s
    bool in_air{}, in_manual{}, holding{}, skitching{};
    bool balancing{};               // PlayerPhysics +0x154 (manual balance): the gain comes from output 5
    float occlusion{};              // PlayerPhysics +0x2A8 (sub_824B2088)
    float time_scale{1.f};          // PlayerPhysics +0xDC
};
// level3: UpdateSubmix 824CE488 posts the Wheels submix env Sen0 (plugin 4) = GetVolumeFromMixer(3) / 32767.
// raw0: the Wheels azimuth word, posted to the submix Pn21 as raw0 x 0.005493248 degrees (UpdateSubmix).
struct WheelsMix { std::int32_t level1{}, level5{}, level6{}, level7{}, pitch2{4096}, level3{}, raw0{}; };

struct WheelsTuning {
    std::array<float, 2> lengths{14.f, 14.f}; // jump / manual recordings: the vault length words (s)
    float full_kmh{50.f};
    float notch_low{800.f}, notch_high{4500.f}, notch_gain{0.1f}, notch_q{20.f};
    float shelf_hz{4000.f}, shelf_hidden{0.5f}, shelf_visible{3.f};
};

inline WheelsTuning load_wheels_tuning(const std::filesystem::path& db_big) {
    WheelsTuning t;
    const auto db = assets::load_attrib_database(db_big);
    const auto* c = db.find_collection("aud_general", "wheels");
    if (!c) throw std::runtime_error("db.big has no aud_general wheels");
    const auto field = [&](std::uint32_t low) -> const assets::AttribValue* {
        for (const auto& f : db.resolve_all(*c)) if (f.value && static_cast<std::uint32_t>(f.value->field) == low) return f.value;
        return nullptr;
    };
    const auto f32 = [&](std::uint32_t low, float& out) { if (const auto* v = field(low)) out = v->as_float(); };
    const auto i32 = [&](std::uint32_t low, float& out) { if (const auto* v = field(low)) out = static_cast<float>(v->as_int32()); };
    f32(0xFD49261Eu, t.lengths[0]); f32(0xD10F1763u, t.lengths[1]); f32(0x91829954u, t.full_kmh);
    i32(0xA8B931A1u, t.notch_low); i32(0xAC1D35C4u, t.notch_high); f32(0x6EF20A56u, t.notch_gain); f32(0x73765924u, t.notch_q);
    i32(0x690900F2u, t.shelf_hz); f32(0x418A5CF3u, t.shelf_hidden); f32(0xF58EFF7Fu, t.shelf_visible);
    return t;
}

// HighShelfIir2 (Process 82B26740, coefficients Iir2::CalculateHighShelfFilterCoefficients 82B43D78): RBJ high shelf
// with slope 1, A = sqrt(linear gain); bypassed (state cleared) at gain 1 or w >= 3.138451, w floored at 0.003141593.
class WheelsHighShelf {
    float b0_{}, b1_{}, b2_{}, a1_{}, a2_{}, x1_{}, x2_{}, y1_{}, y2_{}, last_w_{-1.f}, last_gain_{-1.f};
    bool filtering_{};
public:
    float freq{4000.f}, gain{1.f};
    void process(env_detail::Mono& x) {
        float w = (freq / 48000.f) * env_detail::kTwoPi;
        if (!(w < 3.138451f) || gain == 1.f) { if (filtering_) x1_ = x2_ = y1_ = y2_ = 0.f; filtering_ = false; return; }
        filtering_ = true;
        if (w < 0.003141593f) w = 0.003141593f;
        if (w != last_w_ || gain != last_gain_) {
            const float s = static_cast<float>(std::sin(static_cast<double>(w))), c = static_cast<float>(std::cos(static_cast<double>(w)));
            const float a = std::sqrt(std::max(gain, 0.f)), k = (std::sqrt(a) * (s * 0.70710653f)) * 2.f;
            const float inv = 1.f / (k - ((a - 1.f) * c - (a + 1.f)));
            a1_ = (-(((a + 1.f) * c) - (a - 1.f)) * inv) * 2.f;
            a2_ = -(k - -(((a - 1.f) * c) - (a + 1.f))) * inv;
            b0_ = ((k + (a - 1.f) * c) + (a + 1.f)) * inv * a;
            b1_ = ((((a + 1.f) * c) + (a - 1.f)) * inv) * a * -2.f;
            b2_ = (-(k - (((a - 1.f) * c) + (a + 1.f))) * inv) * a;
            last_w_ = w; last_gain_ = gain;
        }
        for (auto& v : x) {
            const float y = b0_ * v + b1_ * x1_ + b2_ * x2_ + 1.e-18f - a1_ * y1_ - a2_ * y2_;
            x2_ = x1_; x1_ = v; y2_ = y1_; y1_ = y; v = y;
        }
    }
};

class WheelsAudio {
    struct Voice { std::shared_ptr<const MusicPcm> pcm; double pos{}; float gain{}, applied{}, pitch{1.f}; bool done{}; };
    std::array<std::shared_ptr<const MusicPcm>, 2> samples_;
    std::array<std::optional<Voice>, 3> voices_;
    std::array<bool, 3> playing_{};
    bool play_data1_{false}; // +0x60, left 0 by the constructor: the first start uses the manual recording
    WheelsTuning tuning_;
    float base_gain_{}, user_gain_{1.f};
    std::unique_ptr<WinMmStereoBlockOutput> output_;
    mutable std::mutex mutex_;
    std::uint64_t starts_{};
    float peak_{};
    env_detail::Peaking notch_;
    WheelsHighShelf shelf_;
    float env_level_{};
    std::shared_ptr<EnvSendQueue> env_queue_;
    std::uint32_t env_probe_{};
    float azimuth_degrees_{};
    std::array<float, 2> pan_applied_{};
    bool pan_primed_{};

    void render(std::array<float, kAemsFlipBlockSamples>& block) {
        std::lock_guard lock(mutex_);
        if (!env_queue_ && env_probe_++ % 64u == 0u)
            if (const auto env = SharedEnvBus::current()) env_queue_ = env->register_producer();
        env_detail::Mono sub{};
        bool any = false;
        for (auto& v : voices_) {
            if (!v || v->done) continue;
            any = true;
            const auto& lr = v->pcm->lr;
            const double step = v->pitch * static_cast<double>(v->pcm->rate) / 48000.0;
            const float from = v->applied, to = v->gain; // Gai0: 64-sample de-click ramp to the new gain
            for (std::size_t i = 0; i < kAemsFlipBlockFrames; ++i) {
                const auto at = static_cast<std::size_t>(v->pos);
                if (at + 1 >= v->pcm->frames()) { v->done = true; break; }
                const float t = static_cast<float>(v->pos - static_cast<double>(at));
                const float g = i < 64 ? from + (to - from) * (static_cast<float>(i) / 64.f) : to;
                sub[i] += (lr[at * 2] + (lr[at * 2 + 2] - lr[at * 2]) * t) * (1.f / 32768.f) * g;
                v->pos += step;
            }
            v->applied = to;
        }
        // Wheels submix: PI20 -> HS20, then the env Sen0, the (centred) panner and the dry Sen0.
        notch_.process(sub);
        shelf_.process(sub);
        env_detail::Mono send{};
        const float out_gain = base_gain_ * user_gain_;
        // Pn21 at the Wheels azimuth. HOST: folded to stereo with the AEMS voice mixer's equal-power law (centre = 0.707
        // per side, like the 5.1 centre fold), ramped over the first 64 samples like the panner's de-click.
        const float pan = std::clamp(std::sin(azimuth_degrees_ * 0.01745329251994329577f), -1.f, 1.f);
        const std::array<float, 2> to{std::sqrt(std::max(0.f, (1.f - pan) * 0.5f)), std::sqrt(std::max(0.f, (1.f + pan) * 0.5f))};
        const auto from = pan_primed_ ? pan_applied_ : to;
        for (std::size_t i = 0; i < sub.size(); ++i) {
            const float s = sub[i] * out_gain, r = i < 64 ? static_cast<float>(i) / 64.f : 1.f;
            block[i * 2] += s * (from[0] + (to[0] - from[0]) * r);
            block[i * 2 + 1] += s * (from[1] + (to[1] - from[1]) * r);
            send[i] = s * env_level_;
            peak_ = std::max(peak_, std::abs(s));
        }
        pan_applied_ = to; pan_primed_ = true;
        if (env_queue_) { if (!any) send.fill(0.f); env_queue_->push(send); }
    }
    void process(std::size_t type, bool play, float speed, std::int32_t level, std::int32_t pitch) {
        auto& playing = playing_[type];
        auto& voice = voices_[type];
        if (!playing) {
            if (!play) return;
            playing = true;
            float frac = std::clamp(speed * 3.6f / tuning_.full_kmh, 0.f, 1.f);
            if (type == 2 && frac > 0.26f) frac = 0.26f;
            const std::size_t which = play_data1_ ? 0 : 1;
            play_data1_ = !play_data1_;
            const auto& pcm = samples_[which];
            if (!pcm) return;
            const double seconds = static_cast<double>(tuning_.lengths[which]) * (1.0 - frac);
            voice = Voice{pcm, seconds * static_cast<double>(pcm->rate), 0.f, 0.f, 1.f, false};
            ++starts_;
            std::cout << "WHEELS start type " << type << " recording " << which << " kmh " << speed * 3.6f << " at " << seconds << " s\n";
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
    WheelsAudio(const std::filesystem::path& decoded, float gain, WheelsTuning tuning = {})
        : tuning_(tuning), base_gain_(std::clamp(gain, 0.f, 1.f)) {
        samples_[0] = load_music_wav(decoded / "Whls_spins_Jump_1.wav");
        samples_[1] = load_music_wav(decoded / "Whls_spins_Man_1.wav");
        if (!samples_[0] || !samples_[1]) throw std::runtime_error("decoded wheel-spin samples missing (tools/prepare_audio.py --only wheels)");
        notch_.gain = tuning_.notch_gain; notch_.q = tuning_.notch_q; notch_.freq = tuning_.notch_high;
        shelf_.freq = tuning_.shelf_hz; shelf_.gain = tuning_.shelf_visible;
        output_ = std::make_unique<WinMmStereoBlockOutput>([this](auto& block) { render(block); });
    }
    void set_user_gain(float gain) { std::lock_guard lock(mutex_); user_gain_ = std::clamp(std::isfinite(gain) ? gain : 0.f, 0.f, 1.f); }
    // Once per frame after the MixMap tick (ProcessUpdate: the three ProcessWheels, then UpdateSubmix).
    void update(const WheelsFrame& f, const WheelsMix& mix) {
        std::lock_guard lock(mutex_);
        // ProcessWheels 824CDD28: controller +0x154 (the manual balance, the same byte that triggers InManual) -> output 5,
        // +0x134 -> 6, +0x2F8 -> 7, else 1. (Not "performing a trick": an ollie's wheel spin uses output 1.)
        const auto level = f.balancing ? mix.level5 : f.holding ? mix.level6 : f.skitching ? mix.level7 : mix.level1;
        process(0, f.in_air, f.speed, level, mix.pitch2);
        process(1, f.in_manual, f.speed, level, mix.pitch2);
        process(2, f.holding || f.skitching, f.speed, level, mix.pitch2);
        // UpdateSubmix 824CE488 (only while a wheel voice exists; the EQ posts are the local player's).
        if (voices_[0] || voices_[1] || voices_[2]) {
            const float x = std::min(f.time_scale, 1.f), y = f.occlusion;
            notch_.freq = (x * tuning_.notch_low - x * tuning_.notch_high) * y + x * tuning_.notch_high;
            notch_.gain = tuning_.notch_gain; notch_.q = tuning_.notch_q;
            shelf_.freq = x * tuning_.shelf_hz;
            shelf_.gain = (tuning_.shelf_hidden - tuning_.shelf_visible) * y + tuning_.shelf_visible;
            env_level_ = static_cast<float>(std::clamp(mix.level3, 0, 32767)) / 32767.f;
            azimuth_degrees_ = static_cast<float>(mix.raw0) * 0.005493248f;
        }
    }
    std::uint64_t starts() const { return starts_; }
    float peak() const { std::lock_guard lock(mutex_); return peak_; }
    bool output_failed() const { return output_ && output_->failed(); }
};

} // namespace skate3::viewer::audio
