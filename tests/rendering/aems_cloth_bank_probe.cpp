#include <iostream>

#include "../../viewer/src/grain_audio_output.hpp"
#include "../../viewer/src/aems_flip_audio.hpp"

#include <cstdio>
#include <stdexcept>

using namespace skate3::viewer::audio;

int main(int argc, char** argv) {
    try {
        if (argc != 3) throw std::runtime_error("usage: aems_cloth_bank_probe audiofiles.big cloth-decoded-dir");
        skate3::assets::BigArchive archive(argv[1]);
        const auto* entry = archive.find("data/audio/Foley_Cloth.abk");
        if (!entry) throw std::runtime_error("missing owned Foley_Cloth bank");
        auto bank = archive.read(*entry);
        auto samples = load_aems_flip_samples(bank, argv[2], 0);
        auto globals = AemsFlipAudio::load_global_defaults(argv[1]);
        auto functions = std::make_shared<AemsFunctionBus>();
        AemsFlipVoiceMixer voices(samples, 1.f);
        const auto* emitter_entry = archive.find("data/audio/emitter_utility.abk");
        const auto* common_entry = archive.find("data/audio/Common.abk");
        if (!emitter_entry || !common_entry) throw std::runtime_error("missing retail AEMS utility bank");
        AemsFlipPatch emitter(archive.read(*emitter_entry), "c_emitter_utility", 0, 0, globals, functions);
        AemsFlipPatch common(archive.read(*common_entry), "Start_up_Play_ctl", 0, 0, globals, functions);
        AemsFlipPatch utility(bank, "c_foley_utility", 0, 0, globals, functions);
        AemsFlipPatch cloth(bank, "cloth_trick", 0, 0, globals, functions);
        std::array<std::int32_t, 28> utility_packet{};
        emitter.post(utility_packet);
        common.post(utility_packet);
        utility.post(utility_packet);
        emitter.walk(voices);
        common.walk(voices);
        utility.walk(voices);
        std::array<std::int32_t, 28> packet{};
        packet[0] = 32767;
        packet[1] = 32767;
        packet[2] = 4096;
        packet[4] = 25000;
        packet[8] = 1;
        packet[9] = 28;
        packet[10] = 0;
        packet[7] = 32767;
        cloth.post(packet);
        double energy = 0.;
        float peak = 0.f;
        std::size_t maximum_voices = 0;
        bool reported_voice = false;
        for (unsigned block = 0; block < 144; ++block) {
            if (block % 6 == 0) {
                emitter.walk(voices);
                common.walk(voices);
                utility.walk(voices);
                cloth.redeliver(packet);
                cloth.walk(voices);
            }
            std::array<float, kAemsFlipBlockSamples> out{};
            voices.render(out);
            maximum_voices = std::max(maximum_voices, voices.active_voice_count());
            if (!reported_voice && voices.active_voice_count() != 0) {
                reported_voice = true;
                for (const auto& voice : voices.debug_voice_gains())
                    std::printf("VOICE master=%g dry=%g fx=%g pitch=%g\n", voice[0], voice[1], voice[2], voice[3]);
            }
            for (float sample : out) {
                if (!std::isfinite(sample)) throw std::runtime_error("nonfinite cloth PCM");
                energy += std::abs(sample);
                peak = std::max(peak, std::abs(sample));
            }
        }
        std::printf("owned Foley_Cloth slots=%zu class=cloth_trick id=28 players=%zu op27=%zu op5=%zu op39=%zu utility_op39=%zu functions=%zu/%zu utility_functions=%zu/%zu globals=%zu/%zu utility_globals=%zu/%zu seeded_globals=%zu bus_messages=%zu voices=%zu max_voices=%zu energy=%g peak=%g\n",
                    samples.size(), cloth.player_node_count(), cloth.opcode_count(27), cloth.opcode_count(5), cloth.opcode_count(39),
                    utility.opcode_count(39),
                    cloth.function_state_count(), cloth.function_call_count(), utility.function_state_count(), utility.function_call_count(),
                    cloth.global_read_count(), cloth.global_write_count(), utility.global_read_count(), utility.global_write_count(), globals->size(), functions->messages.size(),
                    voices.active_voice_count(), maximum_voices, energy, peak);
        for (const auto& [key, value] : *globals) std::printf("GLOBAL %016llx=%d\n", static_cast<unsigned long long>(key), value);
        for (const auto& player : cloth.debug_players())
            std::printf("PLAYER control=%d selector=%d sample_groups=%d voice=%d slot=%d\n", player[0], player[1], player[2], player[3], player[4]);
        for (const auto& inputs : cloth.debug_player_inputs()) {
            std::printf("PLAYER_INPUTS");
            for (const auto& [property, value] : inputs) std::printf(" %d:%d", property, value);
            std::printf("\n");
        }
        for (const auto offset : {692u, 1072u, 1228u, 1240u}) {
            const auto words = cloth.debug_words(offset, offset == 1240u ? 5u : 4u);
            std::printf("BLOCK %u", offset);
            for (const auto value : words) std::printf(" %d", value);
            if (offset == 1240u) std::printf(" scale=%g", std::bit_cast<float>(words[1]));
            std::printf("\n");
        }
        for (const auto target : {696u, 700u, 704u, 708u}) {
            for (const auto& writer : cloth.debug_writers(target))
                std::printf("WRITER target=%u code=%d block=%d src=%d dst=%d src_value=%d\n", target,
                            writer[0], writer[1], writer[2], writer[3], writer[4]);
        }
        std::printf("CLASSDATA");
        for (auto value : cloth.debug_payload()) std::printf(" %d", value);
        std::printf("\n");
        if (!(energy > 0.f)) throw std::runtime_error("cloth_trick did not produce PCM");
        cloth.release();
        cloth.walk(voices);
        utility.release(); utility.walk(voices);
        common.release(); common.walk(voices);
        emitter.release(); emitter.walk(voices);
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
