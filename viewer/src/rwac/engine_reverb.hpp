// TU3's SFXObj_Reverb driving the audio engine's GlobalEffects: the `aud_reverb` preset of the skater's reverb
// region in two slots that cross-fade over one second, the Reverb MixMap inputs, and ProcessUpdate's flange dry /
// wet and global reverb volume. The preset reading (`VerbInit` / `VerbUpdate`, layout offsets), the slot
// transition (`SetupWPVerb` / `ProcTimeTrans`), `InitializeFlange` and `ProcessUpdate` are C++ ports of
// skate2-audio `reverb.rs` (Wispp's Skate 2 Rust port, GPL-3.0; license retained in
// docs/licenses/skate-audio-reference-GPL-3.0.txt); TU3 `VerbInit` 0x824de140 reads the same offsets. TU3 differs
// from Skate 2 in the default preset (reverb01, not the class's first collection) and the Reverb inputs
// (sub_824DF468: in0..in6 by the target preset's type word, not Skate 2's four categories), both kept from the
// port's earlier TU3 work (aems_env_bus.hpp). HOST: reverb zones (kind 5) are not ported; the key comes from the
// region layer at the skater.
#pragma once

#include "audio_engine.hpp"

#include <array>
#include <cstdint>

namespace skate3::viewer::audio::rwac {

class EngineReverb {
    static constexpr std::uint64_t AUD_REVERB = 0x204CAC1FD77088B8ull;
    static constexpr std::uint64_t AUD_FLANGE = 0x4CDD7CDC1A955D5Cull;
    static constexpr std::array<std::uint64_t, 2> FLANGES{0xDFDFFAD67CCBA322ull, 0xC6290FFCB9E84CD9ull};
    static constexpr std::array<std::uint32_t, 2> FLANGE_PATCHES{0x3000, 0x4000};
    static constexpr float LEFT = 270.f;
    static constexpr float RIGHT = 90.f;

    struct Slot {
        std::uint64_t reverb{};
        EnvRvrbRuntimeParms errp{};
        float current{}, length{1.f};
    };
    std::array<Slot, 2> slots_{};
    std::uint64_t active_key_{}, target_key_{};
    std::size_t active_index_{}, target_index_{};
    bool initialized_{}, transitioning_{};

    static float layout(const Vault& vault, std::uint64_t key, std::uint32_t offset) {
        return vault.layout_f32(Collection{AUD_REVERB, key}, offset / 4);
    }

    // `VerbInit`: slot n's collection into the preset parameters (filters panned 270 / 90 degrees, radius 1,
    // LFE 0.5) and its runtime pans and delays, then GlobalEffects::SetupReverb.
    void verb_init(AudioEngine& e, std::size_t n, float fxlevel) {
        const auto key = slots_[n].reverb;
        const auto f = [&](std::uint32_t o) { return layout(e.vault, key, o); };
        const auto filter = [&](std::uint32_t lpf, std::uint32_t hpf, std::uint32_t gain, float az) {
            FilterParms p; p.lpf_freq = f(lpf); p.hpf_freq = f(hpf); p.gain = f(gain); p.panazimuth = az; p.panradius = 1.f; p.lfe_level = 0.5f;
            return p;
        };
        const auto delay = [&](std::array<std::uint32_t, 7> o, float az) {
            DelayParms p;
            p.time = f(o[0]); p.fbgain = f(o[1]); p.time_lfodepth = f(o[3]); p.time_lfofreq = f(o[2]);
            p.lpf_freq = f(o[4]); p.hpf_freq = f(o[5]); p.gain = f(o[6]); p.panazimuth = az; p.panradius = 1.f; p.lfe_level = 0.5f;
            p.pan_lfodepth = f(0x5C); p.pan_lfofreq = f(0x58);
            return p;
        };
        EnvRvrbPresetParms tpp;
        tpp.inst = n; tpp.fxlevel = fxlevel; tpp.fxgain = f(0x54);
        tpp.notch_freq = f(0x50); tpp.notch_gain = f(0x4C); tpp.notch_q = f(0x40);
        tpp.notch_freq_lfodepth = f(0x48); tpp.notch_freq_lfofreq = f(0x44);
        tpp.send_reverb = f(0x34); tpp.send_delay = {f(0x3C), f(0x38)};
        tpp.predelay_time = f(0xC); tpp.predelay_fbgain = f(0x10);
        tpp.reverb_time = f(0x14); tpp.reverb_size = f(0x18); tpp.reverb_brightness = f(0x20); tpp.reverb_gain = f(0x1C);
        tpp.filter = {filter(0x24, 0x28, 0x2C, LEFT), filter(0, 4, 8, RIGHT)};
        tpp.delay = {delay({0xA8, 0xAC, 0x98, 0x9C, 0x94, 0xA0, 0xA4}, LEFT), delay({0x80, 0x84, 0x70, 0x74, 0x6C, 0x78, 0x7C}, RIGHT)};
        auto& errp = slots_[n].errp;
        errp.notch_freq = tpp.notch_freq;
        errp.left_gain = 1.f; errp.left_panazimuth = tpp.filter[0].panazimuth;
        errp.right_gain = 1.f; errp.right_panazimuth = tpp.filter[1].panazimuth;
        for (std::size_t side = 0; side < 2; ++side) { errp.delay_time[side] = tpp.delay[side].time; errp.delay_panazimuth[side] = tpp.delay[side].panazimuth; }
        e.global_effects.setup_reverb(e.core, tpp);
    }

    // `VerbUpdate`: the instance's level from its slot, gains, delays and notch from its collection.
    void verb_update(AudioEngine& e, EnvRvrbRuntimeParms& parms) {
        const auto& slot = slots_[parms.inst];
        const auto f = [&](std::uint32_t o) { return layout(e.vault, slot.reverb, o); };
        parms.fxlevel = slot.errp.fxlevel;
        parms.left_gain = f(0x2C); parms.right_gain = f(8);
        parms.delay_panazimuth[0] = LEFT; parms.delay_time[0] = f(0xA8);
        parms.delay_panazimuth[1] = RIGHT; parms.delay_time[1] = f(0x80);
        parms.notch_freq = f(0x50);
        e.global_effects.update_reverb(e.core, parms);
    }

    // `InitializeFlange`: the first aud_flange collection is patch 0x3000 (flange 0), the next 0x4000.
    static void initialize_flange(AudioEngine& e) {
        for (std::size_t i = 0; i < FLANGES.size(); ++i) {
            const auto f = [&](std::uint32_t o) { return e.vault.layout_f32(Collection{AUD_FLANGE, FLANGES[i]}, o / 4); };
            FlangePresetParms p;
            p.patch_id = FLANGE_PATCHES[i];
            p.delay_time = f(0x14); p.delay_feedback = f(0x20); p.notch_freq = f(0x10); p.notch_gain = f(0xC); p.notch_q = f(0);
            p.wet_depth = 0.f; p.dry_depth = 0.f;
            p.delay_lfo = LfoShape{1.f / f(0x18), f(0x1C), p.delay_time, p.delay_time};
            p.notch_lfo = LfoShape{1.f / f(4), f(8), p.notch_freq, p.notch_freq};
            e.global_effects.set_flange_parms(p);
        }
    }

public:
    // TU3's default preset (reverb01) when the skater is in no reverb region.
    static constexpr std::uint64_t kDefaultPreset = 0xA2782D75A971CC8Cull;

    bool has_preset(const AudioEngine& e, std::uint64_t key) const { return e.vault.has_collection(Collection{AUD_REVERB, key}); }

    // `InitSFX`: the default preset in both slots, instance 0 at full level and instance 1 silent; the flanges.
    // Caller holds the engine lock.
    void init(AudioEngine& e) {
        if (initialized_) return;
        initialized_ = true;
        active_key_ = target_key_ = kDefaultPreset;
        slots_[0].reverb = slots_[1].reverb = kDefaultPreset;
        active_index_ = target_index_ = 0;
        verb_init(e, 0, 1.f);
        verb_init(e, 1, 0.f);
        slots_[0].errp.fxlevel = 1.f;
        initialize_flange(e);
    }

    // A new region key starts a one-second time transition (`SetupWPVerb` into the other slot at level 0), unless
    // one is running or the key is already active. Unknown keys fall back to the default. Caller holds the lock.
    void request(AudioEngine& e, std::uint64_t key) {
        init(e);
        if (!has_preset(e, key)) key = kDefaultPreset;
        if (transitioning_ || key == active_key_) return;
        target_key_ = key;
        target_index_ = (active_index_ + 1) & 1;
        slots_[target_index_].reverb = key;
        verb_init(e, target_index_, 0.f);
        slots_[target_index_].current = 0.f;
        slots_[target_index_].length = 1.f;
        slots_[target_index_].errp.inst = target_index_;
        transitioning_ = true;
    }

    // `ProcTimeTrans` while a transition runs: the target fades in linearly and the active slot out; at full level
    // the target becomes active. Caller holds the lock.
    void frame(AudioEngine& e, float dt) {
        if (!initialized_ || !transitioning_) return;
        const auto target = target_index_, active = active_index_;
        auto& slot = slots_[target];
        slot.current += dt;
        slot.errp.fxlevel = slot.current / slot.length;
        const float level = slot.errp.fxlevel;
        if (!(level < 1.f)) { slots_[target].errp.fxlevel = 1.f; slots_[active].errp.fxlevel = 0.f; }
        else slots_[active].errp.fxlevel = 1.f - level;
        EnvRvrbRuntimeParms parms{};
        parms.inst = target; parms.left_panazimuth = LEFT; parms.right_panazimuth = RIGHT;
        verb_update(e, parms);
        parms.inst = active;
        verb_update(e, parms);
        if (!(slots_[target].errp.fxlevel < 1.f)) {
            active_index_ = target;
            active_key_ = target_key_;
            transitioning_ = false;
        }
    }

    // TU3 sub_824DF468: Reverb in0..in6 for the target preset's type word (+0x30).
    std::array<std::int32_t, 7> reverb_inputs(const AudioEngine& e) const {
        std::array<std::int32_t, 7> v{};
        if (!initialized_) return v;
        const auto key = transitioning_ ? target_key_ : active_key_;
        const int n = static_cast<int>(e.vault.layout_word(Collection{AUD_REVERB, key}, 12));
        int input = -1;
        if (n >= 1 && n <= 5) input = 4; else if (n >= 6 && n <= 8) input = 0;
        else if (n == 9 || n == 13 || n == 14 || n == 17 || n == 18) input = 1; else if (n == 10) input = 2; else if (n == 21) input = 3;
        else if (n == 11 || n == 12 || n == 15 || n == 16 || n == 22) input = 5; else if (n == 19 || n == 20 || n == 23 || n == 24) input = 6;
        if (input >= 0) v[static_cast<std::size_t>(input)] = 32767;
        return v;
    }

    // `ProcessUpdate`: Reverb outputs 0-3 are flange 0's dry and wet and flange 1's, output 4 the global reverb
    // volume; then the sends of the target and active instances. `out` = Reverb MixMap levels 0..4.
    void process_update(AudioEngine& e, const std::array<std::int32_t, 5>& out) {
        if (!initialized_) return;
        const auto q = [](std::int32_t v) { return static_cast<float>(v) * std::bit_cast<float>(0x38000100u); };
        e.global_effects.set_flange_dry(0x2000, q(out[0]));
        e.global_effects.set_flange_wet(0x2000, q(out[1]));
        e.global_effects.set_flange_dry(0x4000, q(out[2]));
        e.global_effects.set_flange_wet(0x4000, q(out[3]));
        e.global_effects.update_flange(e.core);
        e.global_effects.set_global_reverb_volume(q(out[4]));
        e.global_effects.update_gain(e.core, target_index_);
        if (target_index_ != active_index_) e.global_effects.update_gain(e.core, active_index_);
    }
};

} // namespace skate3::viewer::audio::rwac
