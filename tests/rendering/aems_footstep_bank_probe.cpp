#include <iostream>

#include "../../viewer/src/grain_audio_output.hpp"
#include "../../viewer/src/player_footstep_audio.hpp"

#include <cstdio>
#include <stdexcept>

using namespace skate3::viewer::audio;

int main(int argc, char** argv) {
    try {
        if (argc != 3 && argc != 4) throw std::runtime_error("usage: aems_footstep_bank_probe audiofiles.big decoded-footstep-dir [db.big]");
        if (argc == 4) {
            PlayerFootstepStepCode code;
            if (code.update({true,false},{0,0},{0.f,0.f}) != 1 ||
                code.update({true,true},{0,0},{0.f,0.1f}) != 4)
                throw std::runtime_error("footstep retained-height step code mismatch");
            PlayerFootstepLandingBucket bucket;
            if (bucket.update(-3.f,false,false,-1) != 1)
                throw std::runtime_error("footstep landing bucket countdown mismatch");
            bucket.update(-1.f,true,false,-1);
            if (bucket.update(-3.f,false,false,-1) != 3 || bucket.update(-4.f,false,false,-1) != 4 ||
                bucket.update(-4.f,false,true,28) != 1)
                throw std::runtime_error("footstep four-frame landing bucket mismatch");
            auto tuning = load_player_footstep_tuning(argv[3]);
            if (tuning.walk.word(2.f) != 205 || tuning.vertical.word(0.25f) != 2 ||
                tuning.tail != std::array<std::int32_t,6>{32767,10000,15000,25000,32767,28000} || tuning.eq_chain != 2)
                throw std::runtime_error("owned footstep tuning differs from recovered retail values");
            const auto constructor = player_footstep_post_packet(tuning);
            if (constructor[24] != 12 || constructor[12] != 1 || constructor[8] != 0)
                throw std::runtime_error("footstep constructor packet mismatch");
            AemsPlayerFootstepAudio shoe(argv[3], argv[1], argv[2], 1.f, false);
            MixMapRuntime silent_mix(MixMapFile{});
            PlayerFootstepFrame frame;
            frame.foot_down = {true, false}; frame.foot_material = {2, 143};
            frame.com_speed = 2.25f; frame.foot_xz_speed = {2.f, 0.f}; frame.footstep_strength = 2.7f;
            frame.foot_vertical_speed = {0.25f,3.f}; frame.landing_bucket = 2; frame.step_code = 4;
            shoe.update(frame, silent_mix);
            const auto a = shoe.debug_packet(0), b = shoe.debug_packet(1);
            if (shoe.posts() != 2 || a[8] != 1 || b[8] != 0 || a[9] != 2 || b[9] != 0 ||
                a[13] != 2 || a[14] != 227 || a[17] != 4 || a[24] != 12 ||
                a[16] != std::clamp(tuning.surfaces[2],1,7) || b[16] != std::clamp(tuning.surfaces[3],1,7))
                throw std::runtime_error("live footstep owner packet mismatch");
            const auto mxb=std::filesystem::path(argv[1]).parent_path()/"MixMapSK8.mxb";
            std::ifstream mf(mxb,std::ios::binary);
            if(!mf)throw std::runtime_error("missing adjacent owned MixMapSK8.mxb");
            std::vector<std::uint8_t> mb((std::istreambuf_iterator<char>(mf)),{});
            auto live_mix=MixMapRuntime::from_bytes(mb);
            for(std::size_t i=1;i<=4;++i)live_mix.set_input(mixmap_keys::master,i,32767);
            for(auto i:{1u,2u,5u})live_mix.set_input(mixmap_keys::obj(0,1),i,32767);
            live_mix.set_input(mixmap_keys::obj(0,5),5,32767);
            live_mix.set_input(kPlayerFootstepMixKey,0,32767);
            live_mix.set_input(mixmap_keys::ctl(1,1),15,1);
            live_mix.set_input(mixmap_keys::ctl(1,2),15,1);
            for(int tick=0;tick<60;++tick)live_mix.tick(1.f/60.f);
            frame.foot_down={false,false};shoe.update(frame,live_mix);
            frame.foot_down={true,false};frame.step_code=1;frame.landing_bucket=1;
            shoe.update(frame,live_mix);
            double shoe_energy=0.;
            for(int n=0;n<120;++n){std::array<float,kAemsFlipBlockSamples> out{};shoe.render(out);for(float x:out){if(!std::isfinite(x))throw std::runtime_error("nonfinite integrated shoe PCM");shoe_energy+=std::abs(x);}}
            std::printf("shoe_integrated starts=%llu level7=%d pitch=%d peak=%g energy=%g\n",static_cast<unsigned long long>(shoe.splice_starts()),live_mix.level(kPlayerFootstepMixKey,7),live_mix.pitch_4096(kPlayerFootstepMixKey,1),shoe.pcm_peak(),shoe_energy);
            if(!(shoe_energy>0.)||shoe.splice_starts()==0)throw std::runtime_error("no real foot-strike Splice PCM");
            std::printf("owned_tuning=verified shoe_posts=%llu surfaceA=%d surfaceB=%d walk227=%d\n",
                        static_cast<unsigned long long>(shoe.posts()),a[16],b[16],a[14]);
        }
        skate3::assets::BigArchive archive(argv[1]);
        const auto* entry = archive.find("data/audio/fstep_skateshoe1_sm.abk");
        if (!entry) throw std::runtime_error("missing owned fstep_skateshoe1_sm bank");
        auto bank = archive.read(*entry);
        auto samples = load_aems_flip_samples(bank, argv[2], 0);
        auto globals = AemsFlipAudio::load_global_defaults(argv[1]);
        auto functions = std::make_shared<AemsFunctionBus>();
        AemsFlipVoiceMixer voices(samples, 1.f);

        const auto* emitter_entry = archive.find("data/audio/emitter_utility.abk");
        const auto* common_entry = archive.find("data/audio/Common.abk");
        const auto* cloth_entry = archive.find("data/audio/Foley_Cloth.abk");
        if (!emitter_entry || !common_entry || !cloth_entry) throw std::runtime_error("missing retail AEMS utility bank");
        auto emitter_bank = archive.read(*emitter_entry);
        auto common_bank = archive.read(*common_entry);
        auto cloth_bank = archive.read(*cloth_entry);
        AemsFlipPatch emitter(std::move(emitter_bank), "c_emitter_utility", 0, 0, globals, functions);
        AemsFlipPatch common(std::move(common_bank), "Start_up_Play_ctl", 0, 0, globals, functions);
        AemsFlipPatch utility(std::move(cloth_bank), "c_foley_utility", 0, 0, globals, functions);
        AemsFlipPatch footstep(bank, "playercharacter_footstep", 0, 0, globals, functions);

        std::array<std::int32_t, 28> utility_packet{};
        emitter.post(utility_packet);
        common.post(utility_packet);
        utility.post(utility_packet);
        std::array<std::int32_t, 28> packet{};
        packet[2] = 4096;
        packet[4] = 25000;
        packet[7] = 32767;
        packet[12] = packet[13] = packet[16] = packet[17] = 1;
        packet[24] = 12;
        footstep.post(packet);
        if (!footstep.active()) throw std::runtime_error("playercharacter_footstep class did not post");

        std::array<double, 8> energy_by_surface{};
        double energy = 0.;
        float peak = 0.f;
        std::size_t maximum_voices = 0;
        for (unsigned block = 0; block < 1008; ++block) {
            if (block % 24u == 0u || block % 24u == 12u) {
                const auto surface = static_cast<std::int32_t>(1u + (block / 24u) % 7u);
                packet.fill(0);
                packet[0] = 32767;
                packet[1] = 0;
                packet[2] = 4096;
                packet[4] = packet[5] = 25000;
                packet[6] = packet[7] = 32767;
                packet[8] = block % 24u == 0u ? 1 : 0;
                packet[12] = 1;
                packet[13] = 1;
                packet[15] = 1;
                packet[16] = surface;
                packet[17] = 1;
                packet[18] = 32767;
                packet[19] = 10000;
                packet[20] = 15000;
                packet[21] = 25000;
                packet[22] = 32767;
                packet[23] = 28000;
                packet[24] = 12;
                footstep.redeliver(packet);
            }
            if (block % 6u == 0u) {
                emitter.walk(voices);
                common.walk(voices);
                utility.walk(voices);
                footstep.walk(voices);
            }
            std::array<float, kAemsFlipBlockSamples> out{};
            voices.render(out);
            maximum_voices = std::max(maximum_voices, voices.active_voice_count());
            for (float sample : out) {
                if (!std::isfinite(sample)) throw std::runtime_error("nonfinite footstep PCM");
                const float magnitude = std::abs(sample);
                energy += magnitude;
                peak = std::max(peak, magnitude);
                const auto surface = static_cast<std::size_t>(1u + ((block / 24u) % 7u));
                energy_by_surface[surface] += magnitude;
            }
        }
        std::printf("bank=fstep_skateshoe1_sm slots=%zu class=playercharacter_footstep payload=%zu players=%zu seeded_globals=%zu function_messages=%zu max_voices=%zu energy=%g peak=%g\n",
                    samples.size(), footstep.debug_payload().size(), footstep.player_node_count(), globals->size(),
                    functions->messages.size(), maximum_voices, energy, peak);
        for (std::size_t surface = 1; surface <= 7; ++surface)
            std::printf("surface=%zu energy=%g\n", surface, energy_by_surface[surface]);
        if (!(energy > 0.f) || maximum_voices == 0)
            throw std::runtime_error("playercharacter_footstep did not produce PCM");
        footstep.release(); footstep.walk(voices);
        utility.release(); utility.walk(voices);
        common.release(); common.walk(voices);
        emitter.release(); emitter.walk(voices);
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}







