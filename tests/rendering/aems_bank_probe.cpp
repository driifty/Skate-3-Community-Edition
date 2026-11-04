#include "../../viewer/src/aems_flip_audio.hpp"
#include <cstdio>
#include <stdexcept>
using namespace skate3::viewer::audio;
int main(int argc,char** argv) {
try {
    if(argc!=3) throw std::runtime_error("usage: bank_probe audiofiles.big decoded-dir");
    skate3::assets::BigArchive archive(argv[1]);
    auto entry=archive.find("data/audio/Sk8_Air_Flip_Tricks.abk");
    if(!entry) throw std::runtime_error("missing owned flip bank");
    auto bank=archive.read(*entry); auto samples=load_aems_flip_samples(bank,argv[2]);
    AemsFlipVoiceMixer voices(samples,1.f); AemsFlipPatch patch(bank);
    const auto globals=AemsFlipAudio::load_global_defaults(argv[1]);
    std::printf("Class_Flips global_reads=%zu defaults=%zu\n",patch.global_read_count(),globals->size());
    for(const auto& [offset,key]:patch.debug_global_reads())
        std::printf("global offset=%u key=%llu resolved=%d\n",offset,static_cast<unsigned long long>(key),globals->contains(key));
    unsigned nonzero_cycles=0;
    for(unsigned cycle=0;cycle<100;++cycle) {
        std::array<std::int32_t,28> packet{};
        packet[0]=packet[1]=packet[20]=packet[22]=packet[26]=32767;
        packet[4]=4096; packet[5]=25000;
        packet[7]=packet[8]=packet[9]=1000; packet[10]=500;
        packet[11]=cycle%2==0?0:28;
        packet[17]=27646; packet[18]=14848; packet[19]=6656;
        packet[21]=10000; packet[24]=packet[25]=1; packet[27]=6;
        patch.post(packet);
        if(!patch.active()) throw std::runtime_error("repost refused");
        double energy=0.;
        for(unsigned block=0;block<96;++block) {
            patch.redeliver(packet);
            if(block%6==0) patch.walk(voices);
            std::array<float,kAemsFlipBlockSamples> out{}; voices.render(out);
            for(float x:out) { if(!std::isfinite(x)) throw std::runtime_error("nonfinite PCM"); energy+=std::abs(x); }
        }
        if(energy>0.) ++nonzero_cycles;
        patch.release(); patch.walk(voices);
        for(unsigned block=0;block<8;++block) {
            std::array<float,kAemsFlipBlockSamples> out{}; voices.render(out);
            if(block>0) for(float x:out) if(x!=0.f) throw std::runtime_error("released voice revived");
        }
        if(cycle<4) std::printf("cycle=%u trick=%d energy=%g\n",cycle,packet[11],energy);
    }
    std::printf("owned Class_Flips cycles=100 nonzero=%u slots=%zu\n",nonzero_cycles,samples.size());
    if(nonzero_cycles!=100) throw std::runtime_error("expected nonzero kickflip/ollie cycles");
    return 0;
} catch(const std::exception& e) {std::fprintf(stderr,"%s\n",e.what());return 1;}
}
