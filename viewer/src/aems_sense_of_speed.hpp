#pragma once
// Sk8::Audio::SFXObj_SenseOfSpeed (local player only): the wind rattle and wind tone that build with speed.
//
// RECOVERED (TU3 IDB copy; research/SOUND_PROGRESS.md "Skating"):
//  * UpdateParams 824E7980: speed km/h = PlayerPhysics speed x 3.6. Rattle: below rattle_min the Csis class
//    SenseOfSpeed_rattle (ctor 824B0520) is released; at or above it, it is created with Speed = clamp((kmh - min) /
//    (max - min)) x 1000. Tone: on the LAST frame's speed, between tone_min / tone_max (bail_min / bail_max while
//    wiping out), class SenseOfSpeed_wind (ctor 824B0388). Above rocket_min an AudBoard "Rocket" grain layer runs
//    (not ported yet).
//  * ProcessUpdate 824E7CB0 each frame: rattle Volume = rattle_volume, Azimuth = MixMap raw output 0, Pitch =
//    pitch output 2 (0..8192), WetFX 0, DryFX = level output 1, Speed as above; tone Volume = tone_volume, Pitch =
//    output 3, WetFX 0, DryFX = output 4, Speed. SetMemberDataFast = this port's AEMS redeliver.
//  * Packet words (ctor + ProcessUpdate store offsets): 0 Volume, 1 Azimuth, 2 Pitch (4096), 3 Speed, 4 25000,
//    5 0, 6 WetFX, 7 DryFX, then rattle 8..10 = (aud_senseofspeed 0x8C9E1ABC, buffering2, whistle) and wind 8..12 =
//    (0xBA66CDCD, wind_min, wind_max, wind_low, buffering1); the two 0x... fields are absent from db.big and default to 0.
//  * Tuning: aud_senseofspeed `default`, fields matched by TU3's 32-bit GetData hash = the low half of the key.
//  * MixMap object: SFXObj_SenseOfSpeed = state 1 object 8 (0x40010080).
// HOST: rendered on its own stereo stream like the other AEMS classes (no shared bus / reverb send yet).
#include "aems_flip_audio.hpp"
#include "grain_audio_output.hpp"

#include "skate3/assets/attrib_vlt.hpp"
#include "skate3/assets/game_data.hpp"

namespace skate3::viewer::audio {

struct SenseOfSpeedTuning {
    float rattle_min{30}, rattle_max{80}, tone_min{15}, tone_max{55}, bail_min{1}, bail_max{10}, rocket_min{35}, rocket_max{60};
    std::int32_t rattle_volume{0x7FFF}, tone_volume{0x6978}, rattle_extra{0}, buffering2{0x7FFF}, whistle{0x59D8};
    std::int32_t wind_extra{0}, wind_min{0x7FFF}, wind_max{0x4268}, wind_low{0x4268}, buffering1{0x1A5E};
};

inline SenseOfSpeedTuning load_sense_of_speed_tuning(const std::filesystem::path& db_big) {
    SenseOfSpeedTuning t;
    const auto db = assets::load_attrib_database(db_big);
    const auto* c = db.find_collection("aud_senseofspeed", "default");
    if (!c) throw std::runtime_error("db.big has no aud_senseofspeed default");
    const auto field = [&](std::uint32_t low) -> const assets::AttribValue* {
        for (const auto& f : db.resolve_all(*c)) if (f.value && static_cast<std::uint32_t>(f.value->field) == low) return f.value;
        return nullptr;
    };
    const auto f32 = [&](std::uint32_t low, float& out) { if (const auto* v = field(low)) out = v->as_float(); };
    const auto i32 = [&](std::uint32_t low, std::int32_t& out) { if (const auto* v = field(low)) out = v->as_int32(); };
    i32(0xA924C135u, t.rattle_volume); i32(0xBD1B2D88u, t.tone_volume);
    f32(0xD22AD030u, t.rattle_min); f32(0xAC4A63FBu, t.rattle_max);
    f32(0x46B13210u, t.tone_min); f32(0x88C51169u, t.tone_max);
    f32(0x8128131Fu, t.bail_min); f32(0x227EDDACu, t.bail_max);
    f32(0xF73DDCEDu, t.rocket_min); f32(0x9919B051u, t.rocket_max);
    i32(0x8C9E1ABCu, t.rattle_extra); i32(0xA506E686u, t.buffering2); i32(0x232C2BF3u, t.whistle);
    i32(0xBA66CDCDu, t.wind_extra); i32(0x776F5EC9u, t.wind_min); i32(0xAE4C51D3u, t.wind_max);
    i32(0xD1BBCDB5u, t.wind_low); i32(0x34BC4170u, t.buffering1);
    return t;
}

// The SenseOfSpeed MixMap outputs the classes read (object 0x40010080).
struct SenseOfSpeedMix { std::int32_t azimuth{}, rattle_dry{}, rattle_pitch{4096}, tone_pitch{4096}, tone_dry{}; };

class AemsSenseOfSpeedAudio {
    std::vector<std::uint8_t> bank_;
    std::vector<AemsTrickPcm> samples_;
    AemsFlipVoiceMixer voices_;
    AemsFlipPatch rattle_, wind_;
    std::array<std::int32_t, 28> rattle_packet_{}, wind_packet_{};
    SenseOfSpeedTuning tuning_;
    std::unique_ptr<WinMmStereoBlockOutput> output_;
    mutable std::mutex mutex_;
    float base_gain_{}, user_gain_{1.f}, last_speed_{};
    bool reported_pcm_{};
    std::uint32_t blocks_{};
    std::uint64_t rattle_posts_{}, wind_posts_{};

    static std::int32_t fraction_word(float kmh, float lo, float hi) {
        const float x = hi > lo ? (kmh - lo) / (hi - lo) : 0.f;
        return std::clamp(static_cast<std::int32_t>(std::clamp(x, 0.f, 1.f) * 1000.f), 0, 1000);
    }
    void render(std::array<float, kAemsFlipBlockSamples>& block) {
        std::lock_guard lock(mutex_);
        voices_.render(block);
        if (++blocks_ % 6u == 0u) { rattle_.walk(voices_); wind_.walk(voices_); }
        if (!reported_pcm_) {
            float peak = 0.f;
            for (const float s : block) peak = std::max(peak, std::abs(s));
            if (peak > 0.f) { reported_pcm_ = true; std::cout << "AEMS_SENSE_OF_SPEED PCM active peak=" << peak << '\n'; }
        }
    }
public:
    AemsSenseOfSpeedAudio(const std::filesystem::path& audiofiles, const std::filesystem::path& decoded,
                          const std::filesystem::path& db_big, float gain)
        : bank_([&] {
              skate3::assets::BigArchive archive(audiofiles);
              const auto* entry = archive.find("data/audio/sense_of_speed.abk");
              if (!entry) throw std::runtime_error("audiofiles.big has no sense_of_speed.abk");
              return archive.read(*entry);
          }()), samples_(load_aems_flip_samples(bank_, decoded, 0)), voices_(samples_, gain),
          rattle_(bank_, "SenseOfSpeed_rattle", 0), wind_(bank_, "SenseOfSpeed_wind", 0),
          tuning_(load_sense_of_speed_tuning(db_big)), base_gain_(std::clamp(gain, 0.f, 1.f)) {
        output_ = std::make_unique<WinMmStereoBlockOutput>([this](auto& block) { render(block); });
        std::cout << "AEMS_SENSE_OF_SPEED tuning rattle " << tuning_.rattle_min << '-' << tuning_.rattle_max << " km/h vol " << tuning_.rattle_volume
                  << ", tone " << tuning_.tone_min << '-' << tuning_.tone_max << " (bail " << tuning_.bail_min << '-' << tuning_.bail_max
                  << ") vol " << tuning_.tone_volume << ", rocket " << tuning_.rocket_min << '-' << tuning_.rocket_max << '\n';
    }
    void set_user_gain(float gain) {
        std::lock_guard lock(mutex_);
        user_gain_ = std::clamp(std::isfinite(gain) ? gain : 0.f, 0.f, 1.f);
        voices_.set_user_gain(base_gain_ * user_gain_);
    }
    // Once per frame after the MixMap tick: `speed` m/s (PlayerPhysics mPlayerSpeed), `wiping_out` the bail flag.
    void update(float speed, bool wiping_out, const SenseOfSpeedMix& mix) {
        std::lock_guard lock(mutex_);
        const float kmh = (std::isfinite(speed) ? speed : 0.f) * 3.6f;
        const float last_kmh = last_speed_ * 3.6f;
        last_speed_ = std::isfinite(speed) ? speed : 0.f;
        // Rattle (UpdateParams on the current speed).
        if (kmh < tuning_.rattle_min) { if (rattle_.active()) rattle_.release(); }
        else if (!rattle_.active()) {
            rattle_packet_.fill(0);
            rattle_packet_[2] = 4096; rattle_packet_[3] = fraction_word(kmh, tuning_.rattle_min, tuning_.rattle_max); rattle_packet_[4] = 25000;
            rattle_packet_[8] = std::clamp(tuning_.rattle_extra, 0, 0x7FFF);
            rattle_packet_[9] = std::clamp(tuning_.buffering2, 0, 0x7FFF); rattle_packet_[10] = std::clamp(tuning_.whistle, 0, 0x7FFF);
            rattle_.post(rattle_packet_);
            if (rattle_.active()) { ++rattle_posts_; std::cout << "AEMS_SENSE_OF_SPEED rattle post kmh=" << kmh << '\n'; }
        }
        if (rattle_.active()) { // ProcessUpdate
            rattle_packet_[0] = std::clamp(tuning_.rattle_volume, 0, 0x7FFF);
            rattle_packet_[1] = std::clamp(mix.azimuth, 0, 0xFFFF);
            rattle_packet_[2] = std::clamp(mix.rattle_pitch, 0, 0x2000);
            rattle_packet_[6] = 0;
            rattle_packet_[7] = std::clamp(mix.rattle_dry, 0, 0x7FFF);
            rattle_packet_[3] = fraction_word(kmh, tuning_.rattle_min, tuning_.rattle_max);
            rattle_.redeliver(rattle_packet_);
        }
        // Tone / wind (UpdateParams on the last frame's speed; the bail range while wiping out).
        const float lo = wiping_out ? tuning_.bail_min : tuning_.tone_min, hi = wiping_out ? tuning_.bail_max : tuning_.tone_max;
        if (last_kmh < lo) { if (wind_.active()) wind_.release(); }
        else if (!wind_.active()) {
            wind_packet_.fill(0);
            wind_packet_[2] = 4096; wind_packet_[3] = fraction_word(last_kmh, lo, hi); wind_packet_[4] = 25000;
            wind_packet_[8] = tuning_.wind_extra; wind_packet_[9] = tuning_.wind_min; wind_packet_[10] = tuning_.wind_max;
            wind_packet_[11] = tuning_.wind_low; wind_packet_[12] = tuning_.buffering1;
            wind_.post(wind_packet_);
            if (wind_.active()) { ++wind_posts_; std::cout << "AEMS_SENSE_OF_SPEED wind post kmh=" << last_kmh << '\n'; }
        }
        if (wind_.active()) {
            wind_packet_[0] = std::clamp(tuning_.tone_volume, 0, 0x7FFF);
            wind_packet_[2] = std::clamp(mix.tone_pitch, 0, 0x2000);
            wind_packet_[6] = 0;
            wind_packet_[7] = std::clamp(mix.tone_dry, 0, 0x7FFF);
            wind_packet_[3] = fraction_word(last_kmh, lo, hi);
            wind_.redeliver(wind_packet_);
        }
    }
    bool output_failed() const { return output_ && output_->failed(); }
    bool pcm_active() const { std::lock_guard lock(mutex_); return reported_pcm_; }
    std::uint64_t rattle_posts() const { return rattle_posts_; }
    std::uint64_t wind_posts() const { return wind_posts_; }
};

} // namespace skate3::viewer::audio
